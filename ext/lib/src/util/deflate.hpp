// DEFLATE (RFC 1951) sıkıştırma ve açma; dış bağımlılık yok.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sharpexcel::zip {

std::uint32_t crc32(std::string_view data, std::uint32_t crc = 0) noexcept;

/// Ham deflate akışını açar. Çıktı tam olarak expectedSize bayt olmalıdır;
/// bozuk ya da eksik veride istisna fırlatır.
std::string inflate(std::string_view input, std::size_t expectedSize);

/// Parça parça beslenen sıkıştırıcı. Çıktı, kurucuda verilen metne eklenir.
class Deflater {
public:
    explicit Deflater(std::string& out);
    void write(std::string_view data);
    void finish();

private:
    struct Match {
        int length = 0;
        int distance = 0;
    };

    void compressBlock(bool last);
    void insert(std::size_t position) noexcept;
    Match findMatch(std::size_t position, std::size_t end, int atLeast) const noexcept;
    void emitLiteral(std::uint8_t byte);
    void emitMatch(Match match);
    void flushTokens(std::string_view raw, bool last);
    void putBits(std::uint32_t bits, int count);
    void alignToByte();

    std::string& out_;
    std::uint64_t bitBuffer_ = 0;
    int bitCount_ = 0;

    std::vector<std::uint8_t> buffer_;  ///< önceki 32 KB + henüz sıkıştırılmamış veri
    std::size_t history_ = 0;           ///< buffer_ başındaki, daha önce işlenmiş bayt sayısı
    std::uint32_t base_ = 1;            ///< buffer_[0]'ın akış içindeki konumu (0 = "yok")
    std::vector<std::uint32_t> head_;
    std::vector<std::uint32_t> previous_;

    std::vector<std::uint32_t> tokens_;
    std::array<std::uint32_t, 286> literalFrequency_{};
    std::array<std::uint32_t, 30> distanceFrequency_{};
};

}  // namespace sharpexcel::zip
