// Reading and writing ZIP for OOXML and ODF packages.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "util/deflate.hpp"
#include "util/guard.hpp"

namespace sharpexcel::zip {

class ZipReader {
public:
    /// data and budget must stay valid for as long as the reader lives. Every expanded entry is deducted from
    /// the budget, so an archive that lists the same entry hundreds of times cannot create unlimited work
    /// either.
    explicit ZipReader(std::string_view data, detail::Budget* budget = nullptr);

    static bool looksLikeZip(std::string_view data) noexcept;

    bool contains(std::string_view name) const;
    /// Expands an entry and verifies its CRC. Throws if there is no such entry.
    std::string read(std::string_view name) const;
    const std::vector<std::string>& names() const noexcept { return names_; }

private:
    struct Entry {
        std::uint64_t offset = 0;
        std::uint64_t compressedSize = 0;
        std::uint64_t size = 0;
        std::uint32_t crc = 0;
        std::uint16_t method = 0;
        std::uint16_t flags = 0;
    };
    const Entry* find(std::string_view name) const;

    std::string_view data_;
    detail::Budget* budget_;
    std::unordered_map<std::string, Entry, detail::TextHash> entries_;  ///< key: lowercase name
    std::vector<std::string> names_;
};

class ZipWriter {
public:
    /// Writes in one go. compress = false: for data that is compressed already, such as PNG/JPEG.
    void add(std::string name, std::string_view data, bool compress = true);

    /// Writes as a stream: begin → write... → end
    void begin(std::string name);
    void write(std::string_view data);
    void end();

    /// Appends the central directory and returns the whole archive.
    std::string finish();

private:
    struct Entry {
        std::string name;
        std::uint32_t crc = 0;
        std::uint64_t compressedSize = 0;
        std::uint64_t size = 0;
        std::uint64_t offset = 0;
        std::uint16_t method = 8;
    };
    void writeLocal(const Entry& entry, std::string_view compressed);

    std::string out_;
    std::vector<Entry> entries_;
    Entry current_;
    std::string compressed_;
    std::unique_ptr<Deflater> deflater_;
};

}  // namespace sharpexcel::zip
