// OLE2 compound file (Compound File Binary): the outer container of xls files.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sharpexcel::ole {

bool looksLikeOle(std::string_view data) noexcept;

class Reader {
public:
    /// data must stay valid for as long as the reader lives.
    explicit Reader(std::string_view data);

    /// Looks only at the streams in the root directory; those inside embedded objects do not get mixed in.
    bool contains(std::string_view name) const;
    std::string read(std::string_view name) const;

private:
    struct Entry {
        std::string name;
        std::uint8_t type = 0;
        std::uint32_t left = 0, right = 0, child = 0;
        std::uint32_t start = 0;
        std::uint64_t size = 0;
    };
    std::uint32_t next(std::uint32_t sector) const;
    std::string_view sector(std::uint32_t index) const;
    std::string chain(std::uint32_t start, std::uint64_t size) const;
    std::string miniChain(std::uint32_t start, std::uint64_t size) const;
    const Entry* find(std::string_view name) const;

    std::string_view data_;
    std::size_t sectorSize_ = 512;
    std::uint32_t miniCutoff_ = 4096;
    std::vector<std::uint32_t> fat_;
    std::vector<std::uint32_t> miniFat_;
    std::string miniStream_;
    std::vector<Entry> entries_;
};

/// Creates a new container with the given streams in its root directory. Streams shorter than 4096 bytes are
/// padded with zeros.
std::string write(std::vector<std::pair<std::string, std::string>> streams);

}  // namespace sharpexcel::ole
