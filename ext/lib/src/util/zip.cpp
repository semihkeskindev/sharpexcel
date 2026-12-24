#include "util/zip.hpp"

#include <algorithm>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::zip {

namespace {

constexpr std::uint32_t kLocalHeader = 0x04034B50;
constexpr std::uint32_t kCentralHeader = 0x02014B50;
constexpr std::uint32_t kEndOfDirectory = 0x06054B50;
constexpr std::uint32_t kZip64Locator = 0x07064B50;
constexpr std::uint32_t kZip64End = 0x06064B50;
constexpr std::uint16_t kUtf8Names = 0x0800;
constexpr std::uint16_t kDosDate = 0x0021;  // 1980-01-01: the same input should always produce the same file

std::uint64_t readInteger(std::string_view data, std::uint64_t at, int bytes) {
    if (at > data.size() || data.size() - at < static_cast<std::size_t>(bytes))
        throw ReaderException("Truncated ZIP archive");
    std::uint64_t value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = value << 8 | static_cast<unsigned char>(data[static_cast<std::size_t>(at) + static_cast<std::size_t>(i)]);
    return value;
}

void put(std::string& out, std::uint64_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out += static_cast<char>(value >> (8 * i) & 0xFF);
}

std::string normalizeName(std::string_view name) {
    std::string key = text::replaceAll(std::string(name), "\\", "/");
    if (!key.empty() && key.front() == '/') key.erase(0, 1);
    for (char& c : key) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    return key;
}

}  // namespace

bool ZipReader::looksLikeZip(std::string_view data) noexcept {
    return data.size() >= 22 && data.compare(0, 4, "PK\x03\x04") == 0;
}

ZipReader::ZipReader(std::string_view data, detail::Budget* budget) : data_(data), budget_(budget) {
    if (data.size() < 22) throw ReaderException("Not a ZIP archive");
    // The end of central directory record is within the last 64 KB of the file (a comment may follow it).
    std::size_t at = data.size() - 22;
    const std::size_t lowest = at > 65535 ? at - 65535 : 0;
    while (readInteger(data, at, 4) != kEndOfDirectory) {
        if (at == lowest) throw ReaderException("Not a ZIP archive");
        --at;
    }
    std::uint64_t count = readInteger(data, at + 10, 2);
    std::uint64_t directory = readInteger(data, at + 16, 4);
    if (at >= 20 && readInteger(data, at - 20, 4) == kZip64Locator) {
        const std::uint64_t end = readInteger(data, at - 12, 8);
        if (readInteger(data, end, 4) == kZip64End) {
            count = readInteger(data, end + 32, 8);
            directory = readInteger(data, end + 48, 8);
        }
    }

    std::uint64_t p = directory;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (readInteger(data, p, 4) != kCentralHeader) throw ReaderException("Corrupt ZIP directory");
        Entry entry;
        entry.flags = static_cast<std::uint16_t>(readInteger(data, p + 8, 2));
        entry.method = static_cast<std::uint16_t>(readInteger(data, p + 10, 2));
        entry.crc = static_cast<std::uint32_t>(readInteger(data, p + 16, 4));
        entry.compressedSize = readInteger(data, p + 20, 4);
        entry.size = readInteger(data, p + 24, 4);
        entry.offset = readInteger(data, p + 42, 4);
        const std::uint64_t nameLength = readInteger(data, p + 28, 2);
        const std::uint64_t extraLength = readInteger(data, p + 30, 2);
        const std::uint64_t commentLength = readInteger(data, p + 32, 2);
        readInteger(data, p + 46 + nameLength + extraLength, 0);  // bounds check
        std::string name(data.substr(static_cast<std::size_t>(p) + 46, static_cast<std::size_t>(nameLength)));

        // The ZIP64 extra field only carries the real values of the fields written as 0xFFFFFFFF.
        std::uint64_t extra = p + 46 + nameLength;
        const std::uint64_t extraEnd = extra + extraLength;
        while (extra + 4 <= extraEnd) {
            const std::uint64_t id = readInteger(data, extra, 2);
            const std::uint64_t length = readInteger(data, extra + 2, 2);
            if (id == 1) {
                std::uint64_t field = extra + 4;
                for (std::uint64_t* value : {&entry.size, &entry.compressedSize, &entry.offset}) {
                    if (*value == 0xFFFFFFFF && field + 8 <= extra + 4 + length) {
                        *value = readInteger(data, field, 8);
                        field += 8;
                    }
                }
            }
            extra += 4 + length;
        }
        p += 46 + nameLength + extraLength + commentLength;
        entries_.emplace(normalizeName(name), entry);
        names_.push_back(std::move(name));
    }
}

const ZipReader::Entry* ZipReader::find(std::string_view name) const {
    const auto it = entries_.find(normalizeName(name));
    return it == entries_.end() ? nullptr : &it->second;
}

bool ZipReader::contains(std::string_view name) const { return find(name) != nullptr; }

std::string ZipReader::read(std::string_view name) const {
    const Entry* entry = find(name);
    if (!entry) throw ReaderException("Missing part in archive: " + std::string(name));
    if (entry->flags & 1) throw ReaderException("Encrypted ZIP entries are not supported");
    if (readInteger(data_, entry->offset, 4) != kLocalHeader)
        throw ReaderException("Corrupt ZIP entry: " + std::string(name));
    // The length of the extra field in the local header may differ from the one in the central directory.
    const std::uint64_t start = entry->offset + 30 + readInteger(data_, entry->offset + 26, 2) +
                                readInteger(data_, entry->offset + 28, 2);
    if (start > data_.size() || entry->compressedSize > data_.size() - start)
        throw ReaderException("Truncated ZIP entry: " + std::string(name));
    const std::string_view raw = data_.substr(static_cast<std::size_t>(start),
                                              static_cast<std::size_t>(entry->compressedSize));
    // Zip bomb: XML compresses 10-30 times in real spreadsheets and stays below 100 even in very repetitive
    // ones.
    if (budget_) budget_->spend(std::max(entry->size, entry->compressedSize));
    std::string out;
    if (entry->method == 0) {
        out = std::string(raw);
    } else if (entry->method == 8) {
        if (entry->size > (64u << 20) && entry->size / 200 > entry->compressedSize)
            throw ReaderException("Refusing to inflate '" + std::string(name) + "': suspicious compression ratio");
        out = inflate(raw, static_cast<std::size_t>(entry->size));
    } else {
        throw ReaderException("Unsupported ZIP compression method in " + std::string(name));
    }
    if (crc32(out) != entry->crc) throw ReaderException("CRC mismatch in " + std::string(name));
    return out;
}

void ZipWriter::writeLocal(const Entry& entry, std::string_view compressed) {
    if (entry.size > 0xFFFFFFFEu || out_.size() > 0xFFFFFFFEu)
        throw WriterException("Archive exceeds the 4 GB ZIP limit");
    put(out_, kLocalHeader, 4);
    put(out_, 20, 2);
    put(out_, kUtf8Names, 2);
    put(out_, entry.method, 2);
    put(out_, 0, 2);
    put(out_, kDosDate, 2);
    put(out_, entry.crc, 4);
    put(out_, entry.compressedSize, 4);
    put(out_, entry.size, 4);
    put(out_, entry.name.size(), 2);
    put(out_, 0, 2);
    out_ += entry.name;
    out_ += compressed;
}

void ZipWriter::add(std::string name, std::string_view data, bool compress) {
    if (compress) {
        begin(std::move(name));
        write(data);
        end();
        return;
    }
    Entry entry;
    entry.name = std::move(name);
    entry.crc = crc32(data);
    entry.size = entry.compressedSize = data.size();
    entry.offset = out_.size();
    entry.method = 0;
    writeLocal(entry, data);
    entries_.push_back(std::move(entry));
}

void ZipWriter::begin(std::string name) {
    current_ = Entry();
    current_.name = std::move(name);
    compressed_.clear();
    deflater_ = std::make_unique<Deflater>(compressed_);
}

void ZipWriter::write(std::string_view data) {
    current_.crc = crc32(data, current_.crc);
    current_.size += data.size();
    deflater_->write(data);
}

void ZipWriter::end() {
    deflater_->finish();
    deflater_.reset();
    current_.compressedSize = compressed_.size();
    current_.offset = out_.size();
    writeLocal(current_, compressed_);
    entries_.push_back(std::move(current_));
    std::string().swap(compressed_);
}

std::string ZipWriter::finish() {
    const std::uint64_t directory = out_.size();
    for (const Entry& entry : entries_) {
        put(out_, kCentralHeader, 4);
        put(out_, 20, 2);
        put(out_, 20, 2);
        put(out_, kUtf8Names, 2);
        put(out_, entry.method, 2);
        put(out_, 0, 2);
        put(out_, kDosDate, 2);
        put(out_, entry.crc, 4);
        put(out_, entry.compressedSize, 4);
        put(out_, entry.size, 4);
        put(out_, entry.name.size(), 2);
        put(out_, 0, 8);  // lengths of extra field and comment, disk, internal attributes
        put(out_, 0, 4);  // external attributes
        put(out_, entry.offset, 4);
        out_ += entry.name;
    }
    const std::uint64_t size = out_.size() - directory;
    if (entries_.size() > 0xFFFF || out_.size() > 0xFFFFFFFEu) throw WriterException("Archive exceeds the ZIP limits (65535 parts, 4 GB)");
    put(out_, kEndOfDirectory, 4);
    put(out_, 0, 4);
    put(out_, entries_.size(), 2);
    put(out_, entries_.size(), 2);
    put(out_, size, 4);
    put(out_, directory, 4);
    put(out_, 0, 2);
    entries_.clear();
    return std::move(out_);
}

}  // namespace sharpexcel::zip
