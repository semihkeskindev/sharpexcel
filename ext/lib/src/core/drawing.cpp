#include "sharpexcel/drawing.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <iterator>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

unsigned byteAt(const std::string& s, std::size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0; }
int bigEndian(const std::string& s, std::size_t i, int bytes) {
    unsigned v = 0;
    for (int k = 0; k < bytes; ++k) v = v << 8 | byteAt(s, i + static_cast<std::size_t>(k));
    return static_cast<int>(v & 0x7FFFFFFF);
}
int littleEndian(const std::string& s, std::size_t i, int bytes) {
    unsigned v = 0;
    for (int k = bytes - 1; k >= 0; --k) v = v << 8 | byteAt(s, i + static_cast<std::size_t>(k));
    return static_cast<int>(v);
}

/// The size of a JPEG is in the first SOF (start of frame) segment.
bool jpegSize(const std::string& s, int& width, int& height) {
    std::size_t i = 2;
    while (i + 9 < s.size()) {
        if (byteAt(s, i) != 0xFF) return false;
        const unsigned marker = byteAt(s, i + 1);
        if (marker == 0xFF) {
            ++i;
            continue;
        }
        if (marker == 0xD8 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            i += 2;
            continue;
        }
        const bool frame = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
        if (frame) {
            height = bigEndian(s, i + 5, 2);
            width = bigEndian(s, i + 7, 2);
            return true;
        }
        i += 2 + static_cast<std::size_t>(bigEndian(s, i + 2, 2));
    }
    return false;
}

}  // namespace

Drawing Drawing::fromMemory(std::string bytes) {
    Drawing d;
    bool ok = false;
    if (bytes.compare(0, 8, "\x89PNG\r\n\x1A\n") == 0) {
        d.extension = "png";
        d.width = bigEndian(bytes, 16, 4);
        d.height = bigEndian(bytes, 20, 4);
        ok = true;
    } else if (bytes.compare(0, 3, "\xFF\xD8\xFF") == 0) {
        d.extension = "jpeg";
        ok = jpegSize(bytes, d.width, d.height);
    } else if (bytes.compare(0, 4, "GIF8") == 0) {
        d.extension = "gif";
        d.width = littleEndian(bytes, 6, 2);
        d.height = littleEndian(bytes, 8, 2);
        ok = true;
    } else if (bytes.compare(0, 2, "BM") == 0) {
        d.extension = "bmp";
        d.width = std::abs(std::max(littleEndian(bytes, 18, 4), -INT_MAX));
        d.height = std::abs(std::max(littleEndian(bytes, 22, 4), -INT_MAX));  // negative: the rows start at the top
        ok = true;
    }
    if (!ok || d.width <= 0 || d.height <= 0)
        throw Exception("Unsupported or corrupt image (expected PNG, JPEG, GIF or BMP)");
    d.data = std::move(bytes);
    return d;
}

Drawing Drawing::fromFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw Exception("Cannot open image: " + text::pathText(path));
    Drawing d = fromMemory(std::string(std::istreambuf_iterator<char>(in), {}));
    d.name = text::pathText(path.stem());
    return d;
}

Drawing& Drawing::setWidth(int pixels) {
    if (width > 0) height = static_cast<int>(std::lround(static_cast<double>(height) * pixels / width));
    width = pixels;
    return *this;
}

Drawing& Drawing::setHeight(int pixels) {
    if (height > 0) width = static_cast<int>(std::lround(static_cast<double>(width) * pixels / height));
    height = pixels;
    return *this;
}

}  // namespace sharpexcel
