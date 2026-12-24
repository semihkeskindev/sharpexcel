#include "util/ole.hpp"

#include <algorithm>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::ole {

namespace {

constexpr char kMagic[] = "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1";
constexpr std::uint32_t kEndOfChain = 0xFFFFFFFE;
constexpr std::uint32_t kFree = 0xFFFFFFFF;
constexpr std::uint32_t kFatSector = 0xFFFFFFFD;
constexpr std::uint32_t kDifatSector = 0xFFFFFFFC;
constexpr std::uint32_t kNoEntry = 0xFFFFFFFF;

std::uint32_t read32(std::string_view s, std::size_t at) {
    if (at + 4 > s.size()) throw ReaderException("Truncated OLE file");
    std::uint32_t v = 0;
    for (int i = 3; i >= 0; --i) v = v << 8 | static_cast<unsigned char>(s[at + static_cast<std::size_t>(i)]);
    return v;
}
std::uint16_t read16(std::string_view s, std::size_t at) {
    if (at + 2 > s.size()) throw ReaderException("Truncated OLE file");
    return static_cast<std::uint16_t>(static_cast<unsigned char>(s[at]) | static_cast<unsigned char>(s[at + 1]) << 8);
}
void put32(std::string& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out += static_cast<char>(v >> (8 * i) & 0xFF);
}
void put16(std::string& out, std::uint16_t v) {
    out += static_cast<char>(v & 0xFF);
    out += static_cast<char>(v >> 8);
}

}  // namespace

bool looksLikeOle(std::string_view data) noexcept { return data.size() >= 512 && data.compare(0, 8, kMagic, 8) == 0; }

std::string_view Reader::sector(std::uint32_t index) const {
    const std::uint64_t at = (static_cast<std::uint64_t>(index) + 1) * sectorSize_;
    if (at >= data_.size()) throw ReaderException("Corrupt OLE file: sector out of range");
    return data_.substr(static_cast<std::size_t>(at), sectorSize_);  // the last sector may be short
}

std::uint32_t Reader::next(std::uint32_t index) const {
    if (index >= fat_.size()) throw ReaderException("Corrupt OLE file: broken sector chain");
    return fat_[index];
}

std::string Reader::chain(std::uint32_t start, std::uint64_t size) const {
    std::string out;
    std::size_t steps = 0;
    // If the chain is longer than the number of sectors in the file, it is passing through the same sectors
    // again.
    const std::size_t longest = data_.size() / sectorSize_ + 1;
    for (std::uint32_t s = start; s != kEndOfChain && s != kFree && out.size() < size; s = next(s)) {
        if (++steps > longest) throw ReaderException("Corrupt OLE file: cyclic sector chain");
        out += sector(s);
    }
    if (out.size() > size) out.resize(static_cast<std::size_t>(size));
    return out;
}

std::string Reader::miniChain(std::uint32_t start, std::uint64_t size) const {
    std::string out;
    std::size_t steps = 0;
    for (std::uint32_t s = start; s != kEndOfChain && s != kFree && out.size() < size;) {
        if (++steps > miniStream_.size() / 64 + 1 || s >= miniFat_.size())
            throw ReaderException("Corrupt OLE file: broken mini chain");
        const std::size_t at = static_cast<std::size_t>(s) * 64;
        if (at >= miniStream_.size()) break;
        out += miniStream_.substr(at, 64);
        s = miniFat_[s];
    }
    if (out.size() > size) out.resize(static_cast<std::size_t>(size));
    return out;
}

Reader::Reader(std::string_view data) : data_(data) {
    if (!looksLikeOle(data)) throw ReaderException("Not an OLE compound file");
    const int shift = read16(data, 30);
    if (shift != 9 && shift != 12) throw ReaderException("Corrupt OLE file: bad sector size");
    sectorSize_ = std::size_t{1} << shift;
    miniCutoff_ = read32(data, 56);
    const std::size_t maxSectors = data.size() / sectorSize_ + 1;

    // List of FAT sectors: the first 109 are in the header, the rest in the DIFAT chain.
    std::vector<std::uint32_t> fatSectors;
    for (std::size_t i = 0; i < 109; ++i) {
        const std::uint32_t s = read32(data, 76 + 4 * i);
        if (s < kDifatSector) fatSectors.push_back(s);
    }
    std::uint32_t difat = read32(data, 68);
    for (std::size_t guard = 0; difat < kDifatSector; ++guard) {
        if (guard > maxSectors) throw ReaderException("Corrupt OLE file: cyclic DIFAT");
        const std::string_view block = sector(difat);
        for (std::size_t i = 0; i + 1 < sectorSize_ / 4; ++i) {
            const std::uint32_t s = read32(block, 4 * i);
            if (s < kDifatSector) fatSectors.push_back(s);
        }
        difat = read32(block, sectorSize_ - 4);
    }
    if (fatSectors.size() > maxSectors) throw ReaderException("Corrupt OLE file: too many FAT sectors");
    for (std::uint32_t s : fatSectors) {
        const std::string_view block = sector(s);
        for (std::size_t i = 0; i + 4 <= block.size(); i += 4) fat_.push_back(read32(block, i));
    }

    const std::string directory = chain(read32(data, 48), data.size());
    for (std::size_t at = 0; at + 128 <= directory.size(); at += 128) {
        const std::string_view raw = std::string_view(directory).substr(at, 128);
        Entry entry;
        const std::size_t length = std::min<std::size_t>(read16(raw, 64), 64);
        entry.name = text::decode(raw.substr(0, length >= 2 ? length - 2 : 0), 1200);
        entry.type = static_cast<std::uint8_t>(raw[66]);
        entry.left = read32(raw, 68);
        entry.right = read32(raw, 72);
        entry.child = read32(raw, 76);
        entry.start = read32(raw, 116);
        entry.size = read32(raw, 120);
        entries_.push_back(std::move(entry));
    }
    if (entries_.empty()) throw ReaderException("Corrupt OLE file: empty directory");
    if (const std::uint32_t start = read32(data, 60); start < kDifatSector) {
        const std::string table = chain(start, data.size());
        for (std::size_t i = 0; i + 4 <= table.size(); i += 4) miniFat_.push_back(read32(table, i));
        miniStream_ = chain(entries_[0].start, entries_[0].size);
    }
}

const Reader::Entry* Reader::find(std::string_view name) const {
    std::vector<std::uint32_t> pending{entries_[0].child};
    std::vector<bool> seen(entries_.size());
    while (!pending.empty()) {
        const std::uint32_t i = pending.back();
        pending.pop_back();
        if (i >= entries_.size() || seen[i]) continue;
        seen[i] = true;
        if (entries_[i].type == 2 && text::iequals(entries_[i].name, name)) return &entries_[i];
        pending.push_back(entries_[i].left);
        pending.push_back(entries_[i].right);
    }
    return nullptr;
}

bool Reader::contains(std::string_view name) const { return find(name) != nullptr; }

std::string Reader::read(std::string_view name) const {
    const Entry* entry = find(name);
    if (!entry) throw ReaderException("Missing stream in OLE file: " + std::string(name));
    return entry->size < miniCutoff_ ? miniChain(entry->start, entry->size) : chain(entry->start, entry->size);
}

// --- Writing -----------------------------------------------------------------------------

std::string write(std::vector<std::pair<std::string, std::string>> streams) {
    constexpr std::size_t kSector = 512;
    // Names in the directory tree are ordered by length first, then alphabetically.
    std::sort(streams.begin(), streams.end(), [](const auto& a, const auto& b) {
        if (a.first.size() != b.first.size()) return a.first.size() < b.first.size();
        return text::asciiUpper(a.first) < text::asciiUpper(b.first);
    });

    std::vector<std::uint32_t> fat;
    std::string body;
    const auto allocate = [&](const std::string& data) {
        const auto start = static_cast<std::uint32_t>(fat.size());
        const std::size_t count = (data.size() + kSector - 1) / kSector;
        for (std::size_t i = 0; i < count; ++i)
            fat.push_back(i + 1 == count ? kEndOfChain : static_cast<std::uint32_t>(fat.size() + 1));
        body += data;
        body.append(count * kSector - data.size(), '\0');
        return start;
    };

    std::string directory;
    const auto entry = [&](const std::string& name, char type, std::uint32_t left, std::uint32_t right,
                           std::uint32_t child, std::uint32_t start, std::uint32_t size) {
        std::string wide = text::encode(name, 1200);
        const auto length = static_cast<std::uint16_t>(name.empty() ? 0 : wide.size() + 2);
        wide.resize(64, '\0');
        directory += wide;
        put16(directory, length);
        directory += type;
        directory += '\x01';  // black node
        put32(directory, left);
        put32(directory, right);
        put32(directory, child);
        if (type == '\x05') directory.append("\x20\x08\x02\x00\x00\x00\x00\x00\xC0\x00\x00\x00\x00\x00\x00\x46", 16);
        else directory.append(16, '\0');
        directory.append(4 + 8 + 8, '\0');
        put32(directory, start);
        put32(directory, size);
        put32(directory, 0);
    };

    struct Node {
        std::uint32_t start, size, left = kNoEntry, right = kNoEntry;
    };
    std::vector<Node> nodes;
    for (auto& [name, data] : streams) {
        // Streams shorter than 4096 bytes go to a separate "mini" area; padding avoids that.
        if (data.size() < 4096) data.resize(4096, '\0');
        const std::uint32_t start = allocate(data);
        nodes.push_back({start, static_cast<std::uint32_t>(data.size())});
    }
    const std::size_t middle = nodes.size() / 2;
    for (std::size_t i = 0; i < middle; ++i) {
        // Those left of the middle: the largest is the child of the root, the rest form a chain to the left.
        if (i + 1 == middle) nodes[middle].left = static_cast<std::uint32_t>(i) + 1;
        else nodes[i + 1].left = static_cast<std::uint32_t>(i) + 1;
    }
    for (std::size_t i = middle + 1; i < nodes.size(); ++i) nodes[i - 1].right = static_cast<std::uint32_t>(i) + 1;

    entry("Root Entry", '\x05', kNoEntry, kNoEntry, static_cast<std::uint32_t>(middle) + 1, kEndOfChain, 0);
    for (std::size_t i = 0; i < nodes.size(); ++i)
        entry(streams[i].first, '\x02', nodes[i].left, nodes[i].right, kNoEntry, nodes[i].start, nodes[i].size);
    while (directory.size() % kSector != 0) entry("", '\0', kNoEntry, kNoEntry, kNoEntry, 0, 0);
    const std::uint32_t directoryStart = allocate(directory);

    // The FAT has to cover its own sectors and the DIFAT sectors as well.
    const std::size_t used = fat.size();
    std::size_t fatCount = 0, difatCount = 0;
    while (true) {
        const std::size_t total = used + fatCount + difatCount;
        const std::size_t needed = (total + 127) / 128;
        const std::size_t difatNeeded = needed > 109 ? (needed - 109 + 126) / 127 : 0;
        if (needed == fatCount && difatNeeded == difatCount) break;
        fatCount = needed;
        difatCount = difatNeeded;
    }
    const auto fatStart = static_cast<std::uint32_t>(used);
    const auto difatStart = static_cast<std::uint32_t>(used + fatCount);
    fat.insert(fat.end(), fatCount, kFatSector);
    fat.insert(fat.end(), difatCount, kDifatSector);
    fat.resize(fatCount * 128, kFree);
    for (std::uint32_t v : fat) put32(body, v);
    for (std::size_t block = 0; block < difatCount; ++block) {
        for (std::size_t i = 0; i < 127; ++i) {
            const std::size_t index = 109 + block * 127 + i;
            put32(body, index < fatCount ? fatStart + static_cast<std::uint32_t>(index) : kFree);
        }
        put32(body, block + 1 < difatCount ? difatStart + static_cast<std::uint32_t>(block) + 1 : kEndOfChain);
    }

    std::string header(kMagic, 8);
    header.append(16, '\0');
    put16(header, 0x003E);
    put16(header, 0x0003);
    put16(header, 0xFFFE);
    put16(header, 9);
    put16(header, 6);
    header.append(10, '\0');
    put32(header, static_cast<std::uint32_t>(fatCount));
    put32(header, directoryStart);
    put32(header, 0);
    put32(header, 4096);
    put32(header, kEndOfChain);
    put32(header, 0);
    put32(header, difatCount > 0 ? difatStart : kEndOfChain);
    put32(header, static_cast<std::uint32_t>(difatCount));
    for (std::size_t i = 0; i < 109; ++i)
        put32(header, i < fatCount ? fatStart + static_cast<std::uint32_t>(i) : kFree);
    return header + body;
}

}  // namespace sharpexcel::ole
