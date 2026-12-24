#include "util/gif.hpp"

#include <array>
#include <cstdint>
#include <vector>

#include "util/deflate.hpp"
#include "util/guard.hpp"

namespace sharpexcel::detail {

namespace {

constexpr std::size_t kMaxPixels = std::size_t{1} << 26;

/// Reads bytes; past the end it returns zeros and remembers that the data was too short.
class Bytes {
public:
    explicit Bytes(std::string_view data) : data_(data) {}
    unsigned u8() {
        if (at_ >= data_.size()) {
            ended_ = true;
            return 0;
        }
        return static_cast<unsigned char>(data_[at_++]);
    }
    unsigned u16() {
        const unsigned low = u8();
        return low | u8() << 8;
    }
    std::string_view take(std::size_t count) {
        if (count > data_.size() - at_) {
            ended_ = true;
            count = data_.size() - at_;
        }
        at_ += count;
        return data_.substr(at_ - count, count);
    }
    bool ended() const noexcept { return ended_; }

private:
    std::string_view data_;
    std::size_t at_ = 0;
    bool ended_ = false;
};

/// The blocks of at most 255 bytes that extensions and pictures consist of.
std::string blocks(Bytes& in) {
    std::string out;
    while (const unsigned size = in.u8()) out += in.take(size);
    return out;
}

/// LZW with codes of growing length. Missing pixels stay 0, as in browsers; false if the data is damaged.
bool decompress(std::string_view data, unsigned minimum, std::vector<std::uint8_t>& pixels) {
    if (minimum < 1 || minimum > 8) return false;
    const unsigned clear = 1u << minimum, end = clear + 1;
    std::array<std::uint16_t, 4096> prefix{};
    std::array<std::uint8_t, 4096> suffix{};
    std::array<std::uint8_t, 4096> stack{};
    for (unsigned i = 0; i < clear; ++i) suffix[i] = static_cast<std::uint8_t>(i);
    unsigned next = end + 1, width = minimum + 1, bits = 0, count = 0;
    int previous = -1;
    std::uint8_t first = 0;
    std::size_t out = 0;
    Poll poll;
    for (const char c : data) {
        bits |= static_cast<unsigned>(static_cast<unsigned char>(c)) << count;
        count += 8;
        while (count >= width) {
            unsigned code = bits & ((1u << width) - 1);
            bits >>= width;
            count -= width;
            if (code == end) return true;
            if (code == clear) {
                next = end + 1;
                width = minimum + 1;
                previous = -1;
                continue;
            }
            if (code > next || (code == next && previous < 0)) return false;
            const unsigned received = code;
            std::size_t depth = 0;
            if (code == next) {  // the entry that is being defined: the previous one and its first pixel
                stack[depth++] = first;
                code = static_cast<unsigned>(previous);
            }
            for (; code > end; code = prefix[code]) stack[depth++] = suffix[code];
            first = suffix[code];
            stack[depth++] = first;
            while (depth > 0 && out < pixels.size()) pixels[out++] = stack[--depth];
            if (out == pixels.size()) return true;
            if (previous >= 0 && next < 4096) {
                prefix[next] = static_cast<std::uint16_t>(previous);
                suffix[next] = first;
                if (++next == 1u << width && width < 12) ++width;
            }
            previous = static_cast<int>(received);
            poll(8);
        }
    }
    return true;
}

void bigEndian(std::string& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) out += static_cast<char>(v >> shift & 0xFF);
}

void chunk(std::string& png, std::string_view type, std::string_view data) {
    bigEndian(png, static_cast<std::uint32_t>(data.size()));
    std::string body(type);
    body += data;
    png += body;
    bigEndian(png, zip::crc32(body));
}

std::uint32_t adler32(std::string_view data) noexcept {
    std::uint32_t a = 1, b = 0;
    for (const char c : data) {
        a = (a + static_cast<unsigned char>(c)) % 65521;
        b = (b + a) % 65521;
    }
    return b << 16 | a;
}

}  // namespace

std::string gifToPng(std::string_view gif) {
    if (gif.substr(0, 4) != "GIF8") return "";
    Bytes in(gif);
    in.take(6);
    const unsigned width = in.u16(), height = in.u16(), flags = in.u8(), background = in.u8();
    in.u8();
    if (width == 0 || height == 0 || std::size_t{width} * height > kMaxPixels) return "";
    std::string palette;
    if (flags & 0x80) palette = in.take(std::size_t{6} << (flags & 7));

    int transparent = -1;
    for (unsigned block = in.u8(); block != 0x2C; block = in.u8()) {
        if (block != 0x21) return "";  // the end, before there was any picture
        const bool control = in.u8() == 0xF9;
        const std::string extension = blocks(in);
        if (control && extension.size() >= 4)
            transparent = extension[0] & 1 ? static_cast<unsigned char>(extension[3]) : -1;
    }
    const unsigned left = in.u16(), top = in.u16(), columns = in.u16(), rows = in.u16(), local = in.u8();
    if (local & 0x80) palette = in.take(std::size_t{6} << (local & 7));
    const unsigned minimum = in.u8();
    if (in.ended() || palette.empty() || columns == 0 || rows == 0 || std::size_t{columns} * rows > kMaxPixels)
        return "";
    std::vector<std::uint8_t> pixels(std::size_t{columns} * rows);
    if (!decompress(blocks(in), minimum, pixels)) return "";

    // Each row starts with the number of the filter, which is 0. The frame may be smaller than the picture.
    const std::size_t line = std::size_t{width} + 1;
    std::string raw(line * height, static_cast<char>(transparent >= 0 ? transparent : static_cast<int>(background)));
    for (std::size_t y = 0; y < height; ++y) raw[y * line] = 0;
    std::size_t from = 0;
    const auto copyRows = [&](unsigned start, unsigned step) {
        for (unsigned y = start; y < rows; y += step, from += columns) {
            for (unsigned x = 0; top + y < height && x < columns && left + x < width; ++x)
                raw[(top + y) * line + 1 + left + x] = static_cast<char>(pixels[from + x]);
        }
    };
    if (local & 0x40) {  // interlaced
        copyRows(0, 8);
        copyRows(4, 8);
        copyRows(2, 4);
        copyRows(1, 2);
    } else {
        copyRows(0, 1);
    }
    palette.resize(256 * 3);  // a pixel may point past a short palette

    std::string png = "\x89PNG\r\n\x1A\n", header;
    bigEndian(header, width);
    bigEndian(header, height);
    header += std::string_view("\x08\x03\0\0\0", 5);
    chunk(png, "IHDR", header);
    chunk(png, "PLTE", palette);
    if (transparent >= 0) {
        std::string alpha(static_cast<std::size_t>(transparent) + 1, '\xFF');
        alpha.back() = 0;
        chunk(png, "tRNS", alpha);
    }
    std::string compressed = "\x78\x9C";
    zip::Deflater deflater(compressed);
    deflater.write(raw);
    deflater.finish();
    bigEndian(compressed, adler32(raw));
    chunk(png, "IDAT", compressed);
    chunk(png, "IEND", "");
    return png;
}

}  // namespace sharpexcel::detail
