// DEFLATE (RFC 1951) compression and decompression without external dependencies.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sharpexcel::zip {

std::uint32_t crc32(std::string_view data, std::uint32_t crc = 0) noexcept;

/// Expands a raw deflate stream. The output has to be exactly expectedSize bytes; throws if the data is damaged
/// or incomplete.
std::string inflate(std::string_view input, std::size_t expectedSize);

/// Compressor fed piece by piece. The output is appended to the string given in the constructor.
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

    std::vector<std::uint8_t> buffer_;  ///< the previous 32 KB + data not compressed yet
    std::size_t history_ = 0;           ///< number of bytes at the start of buffer_ that have been processed already
    std::uint32_t base_ = 1;            ///< position of buffer_[0] in the stream (0 = "none")
    std::vector<std::uint32_t> head_;
    std::vector<std::uint32_t> previous_;

    std::vector<std::uint32_t> tokens_;
    std::array<std::uint32_t, 286> literalFrequency_{};
    std::array<std::uint32_t, 30> distanceFrequency_{};
};

}  // namespace sharpexcel::zip
