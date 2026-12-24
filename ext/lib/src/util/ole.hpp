// OLE2 bileşik dosya (Compound File Binary): xls dosyalarının dış kabı.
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
    /// data, okuyucu yaşadığı sürece geçerli kalmalıdır.
    explicit Reader(std::string_view data);

    /// Yalnızca kök dizindeki akışlara bakar; gömülü nesnelerin içindekiler karışmaz.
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

/// Kök dizine verilen akışları koyan yeni bir kap üretir. 4096 bayttan kısa akışlar sıfırla doldurulur.
std::string write(std::vector<std::pair<std::string, std::string>> streams);

}  // namespace sharpexcel::ole
