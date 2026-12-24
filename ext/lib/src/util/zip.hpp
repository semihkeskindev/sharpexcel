// OOXML ve ODF paketleri için ZIP okuma/yazma.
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
    /// data ve budget, okuyucu yaşadığı sürece geçerli kalmalıdır. Açılan her girdi bütçeden
    /// düşülür; aynı girdiyi yüzlerce kez gösteren bir arşiv de sınırsız iş çıkaramaz.
    explicit ZipReader(std::string_view data, detail::Budget* budget = nullptr);

    static bool looksLikeZip(std::string_view data) noexcept;

    bool contains(std::string_view name) const;
    /// Girdiyi açar ve CRC'sini doğrular. Girdi yoksa istisna fırlatır.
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
    std::unordered_map<std::string, Entry, detail::TextHash> entries_;  ///< anahtar: küçük harfli ad
    std::vector<std::string> names_;
};

class ZipWriter {
public:
    /// Tek seferde yaz. compress = false: PNG/JPEG gibi zaten sıkışık veriler için.
    void add(std::string name, std::string_view data, bool compress = true);

    /// Akış halinde yaz: begin → write... → end
    void begin(std::string name);
    void write(std::string_view data);
    void end();

    /// Merkezi dizini ekler ve arşivin tamamını döndürür.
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
