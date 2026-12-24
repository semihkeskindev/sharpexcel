#include "util/deflate.hpp"

#include <algorithm>
#include <cstring>

#include "sharpexcel/error.hpp"
#include "util/guard.hpp"

namespace sharpexcel::zip {

// --- CRC-32 ------------------------------------------------------------------

namespace {

struct CrcTables {
    std::uint32_t t[8][256];
    constexpr CrcTables() : t{} {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[0][i] = c;
        }
        for (std::uint32_t i = 0; i < 256; ++i) {
            for (int k = 1; k < 8; ++k) t[k][i] = (t[k - 1][i] >> 8) ^ t[0][t[k - 1][i] & 0xFF];
        }
    }
};
constexpr CrcTables kCrc;

inline std::uint32_t load32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
           static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

}  // namespace

std::uint32_t crc32(std::string_view data, std::uint32_t crc) noexcept {
    const auto* p = reinterpret_cast<const std::uint8_t*>(data.data());
    std::size_t n = data.size();
    crc = ~crc;
    for (; n >= 8; p += 8, n -= 8) {
        const std::uint32_t a = load32(p) ^ crc;
        const std::uint32_t b = load32(p + 4);
        crc = kCrc.t[7][a & 0xFF] ^ kCrc.t[6][(a >> 8) & 0xFF] ^ kCrc.t[5][(a >> 16) & 0xFF] ^
              kCrc.t[4][a >> 24] ^ kCrc.t[3][b & 0xFF] ^ kCrc.t[2][(b >> 8) & 0xFF] ^
              kCrc.t[1][(b >> 16) & 0xFF] ^ kCrc.t[0][b >> 24];
    }
    for (; n > 0; ++p, --n) crc = (crc >> 8) ^ kCrc.t[0][(crc ^ *p) & 0xFF];
    return ~crc;
}

// --- Shared tables -------------------------------------------------------------

namespace {

constexpr std::uint16_t kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                           31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::uint8_t kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::uint16_t kDistanceBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,
                                             33,  49,  65,  97,  129, 193,  257,  385,  513,  769,
                                             1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::uint8_t kDistanceExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                             6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr std::uint8_t kCodeLengthOrder[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                               11, 4,  12, 3, 13, 2, 14, 1, 15};

constexpr std::uint32_t reverseBits(std::uint32_t code, int length) noexcept {
    std::uint32_t out = 0;
    for (int i = 0; i < length; ++i) {
        out = (out << 1) | (code & 1);
        code >>= 1;
    }
    return out;
}

}  // namespace

// --- Decompression ---------------------------------------------------------------

namespace {

[[noreturn]] void corrupt(const char* reason) {
    throw ReaderException(std::string("Corrupt deflate stream: ") + reason);
}

/// Canonical Huffman decoder: a single table lookup for up to 10 bits, a bit-by-bit search for longer codes.
class Huffman {
public:
    void build(const std::uint8_t* lengths, int count) {
        std::memset(perLength_, 0, sizeof perLength_);
        for (int i = 0; i < count; ++i) ++perLength_[lengths[i]];
        perLength_[0] = 0;
        int left = 1;
        for (int length = 1; length <= 15; ++length) {
            left = (left << 1) - perLength_[length];
            if (left < 0) corrupt("over-subscribed code");
        }
        std::uint16_t offsets[16] = {};
        std::uint32_t next[16] = {};
        std::uint32_t code = 0;
        for (int length = 1; length <= 15; ++length) {
            code = (code + (length > 1 ? perLength_[length - 1] : 0)) << 1;
            next[length] = code;
            offsets[length] = static_cast<std::uint16_t>(offsets[length - 1] + perLength_[length - 1]);
        }
        std::memset(fast_, 0, sizeof fast_);
        for (int symbol = 0; symbol < count; ++symbol) {
            const int length = lengths[symbol];
            if (length == 0) continue;
            symbols_[offsets[length]++] = static_cast<std::uint16_t>(symbol);
            const std::uint32_t reversed = reverseBits(next[length]++, length);
            if (length <= kFastBits) {
                for (std::uint32_t i = reversed; i < (1u << kFastBits); i += 1u << length)
                    fast_[i] = static_cast<std::uint16_t>((symbol << 4) | length);
            }
        }
    }

    /// Returns the symbol and the number of bits it used; length = 0 for an invalid code.
    int decode(std::uint64_t bits, int& length) const noexcept {
        const std::uint16_t entry = fast_[bits & ((1u << kFastBits) - 1)];
        if (entry != 0) {
            length = entry & 15;
            return entry >> 4;
        }
        std::int32_t code = 0, first = 0, index = 0;
        for (int n = 1; n <= 15; ++n) {
            code |= static_cast<std::int32_t>(bits & 1);
            bits >>= 1;
            const std::int32_t count = perLength_[n];
            if (code - count < first) {
                length = n;
                return symbols_[index + (code - first)];
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        length = 0;
        return -1;
    }

private:
    static constexpr int kFastBits = 10;
    std::uint16_t fast_[1 << kFastBits];
    std::uint16_t perLength_[16];
    std::uint16_t symbols_[288];
};

class BitReader {
public:
    explicit BitReader(std::string_view data) noexcept
        : p_(reinterpret_cast<const std::uint8_t*>(data.data())), end_(p_ + data.size()) {}

    /// Makes at least 48 bits available; bits past the end of the input count as zero.
    void refill() noexcept {
        while (count_ <= 56) {
            if (p_ < end_) {
                buffer_ |= static_cast<std::uint64_t>(*p_++) << count_;
            } else {
                padding_ += 8;
            }
            count_ += 8;
        }
    }
    std::uint64_t peek() const noexcept { return buffer_; }
    void skip(int n) {
        buffer_ >>= n;
        count_ -= n;
        if (count_ < padding_) corrupt("unexpected end of data");
    }
    std::uint32_t take(int n) {
        refill();
        const auto value = static_cast<std::uint32_t>(buffer_ & ((std::uint64_t{1} << n) - 1));
        skip(n);
        return value;
    }
    void alignToByte() { skip(count_ & 7); }

private:
    const std::uint8_t* p_;
    const std::uint8_t* end_;
    std::uint64_t buffer_ = 0;
    int count_ = 0;
    int padding_ = 0;  ///< number of bits in the buffer that do not really exist
};

}  // namespace

namespace {

/// Fixed Huffman codes (RFC 1951 §3.2.6); not rebuilt for every block.
struct FixedCodes {
    Huffman literals, distances;
    FixedCodes() {
        std::uint8_t lengths[288];
        for (int i = 0; i < 288; ++i) lengths[i] = static_cast<std::uint8_t>(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
        literals.build(lengths, 288);
        std::memset(lengths, 5, 30);
        distances.build(lengths, 30);
    }
};
const FixedCodes& fixedCodes() {
    static const FixedCodes codes;
    return codes;
}

}  // namespace

std::string inflate(std::string_view input, std::size_t expectedSize) {
    // Deflate can expand at most about 1032 times; do not fall for made-up sizes in the header.
    if (expectedSize / 1032 > input.size() + 1) corrupt("implausible uncompressed size");
    std::string out(expectedSize, '\0');
    char* const dst = out.data();
    std::size_t at = 0;

    BitReader in(input);
    Huffman dynamicLiterals;
    Huffman dynamicDistances;
    detail::Poll poll;
    std::size_t checkpoint = std::size_t{1} << 22;
    bool last = false;
    while (!last) {
        last = in.take(1) != 0;
        const std::uint32_t type = in.take(2);
        if (type == 0) {
            in.alignToByte();
            const std::uint32_t length = in.take(16);
            const std::uint32_t check = in.take(16);
            if ((length ^ check) != 0xFFFF) corrupt("stored block length mismatch");
            if (length > expectedSize - at) corrupt("output larger than declared");
            for (std::uint32_t i = 0; i < length; ++i) dst[at++] = static_cast<char>(in.take(8));
            continue;
        }
        if (type == 3) corrupt("invalid block type");

        poll(64);  // even empty blocks of ten bits make the decoder build tables
        const bool isFixed = type == 1;
        if (!isFixed) {
            std::uint8_t lengths[320] = {};
            const int literalCount = static_cast<int>(in.take(5)) + 257;
            const int distanceCount = static_cast<int>(in.take(5)) + 1;
            const int codeCount = static_cast<int>(in.take(4)) + 4;
            if (literalCount > 286 || distanceCount > 30) corrupt("too many codes");
            std::uint8_t codeLengths[19] = {};
            for (int i = 0; i < codeCount; ++i)
                codeLengths[kCodeLengthOrder[i]] = static_cast<std::uint8_t>(in.take(3));
            Huffman codes;
            codes.build(codeLengths, 19);
            for (int i = 0; i < literalCount + distanceCount;) {
                in.refill();
                int used = 0;
                const int symbol = codes.decode(in.peek(), used);
                if (used == 0) corrupt("invalid code length code");
                in.skip(used);
                if (symbol < 16) {
                    lengths[i++] = static_cast<std::uint8_t>(symbol);
                    continue;
                }
                std::uint8_t value = 0;
                int repeat = 0;
                if (symbol == 16) {
                    if (i == 0) corrupt("repeat without previous length");
                    value = lengths[i - 1];
                    repeat = 3 + static_cast<int>(in.take(2));
                } else if (symbol == 17) {
                    repeat = 3 + static_cast<int>(in.take(3));
                } else {
                    repeat = 11 + static_cast<int>(in.take(7));
                }
                if (i + repeat > literalCount + distanceCount) corrupt("too many lengths");
                while (repeat-- > 0) lengths[i++] = value;
            }
            if (lengths[256] == 0) corrupt("missing end-of-block code");
            dynamicLiterals.build(lengths, literalCount);
            dynamicDistances.build(lengths + literalCount, distanceCount);
        }
        const Huffman& literals = isFixed ? fixedCodes().literals : dynamicLiterals;
        const Huffman& distances = isFixed ? fixedCodes().distances : dynamicDistances;

        while (true) {
            in.refill();
            int used = 0;
            int symbol = literals.decode(in.peek(), used);
            if (used == 0) corrupt("invalid literal/length code");
            in.skip(used);
            if (symbol < 256) {
                if (at == expectedSize) corrupt("output larger than declared");
                dst[at++] = static_cast<char>(symbol);
                continue;
            }
            if (symbol == 256) break;
            symbol -= 257;
            if (symbol >= 29) corrupt("invalid length code");
            // Length + distance take at most 15+5+15+13 = 48 bits; one refill is enough.
            std::uint64_t bits = in.peek();
            const std::size_t length = kLengthBase[symbol] + (bits & ((1u << kLengthExtra[symbol]) - 1));
            in.skip(kLengthExtra[symbol]);
            const int distanceSymbol = distances.decode(in.peek(), used);
            if (used == 0 || distanceSymbol >= 30) corrupt("invalid distance code");
            in.skip(used);
            bits = in.peek();
            const std::size_t distance =
                kDistanceBase[distanceSymbol] + (bits & ((1u << kDistanceExtra[distanceSymbol]) - 1));
            in.skip(kDistanceExtra[distanceSymbol]);
            if (distance > at) corrupt("distance too far back");
            if (length > expectedSize - at) corrupt("output larger than declared");
            const char* source = dst + at - distance;
            if (distance >= length) {
                std::memcpy(dst + at, source, length);
            } else {
                for (std::size_t i = 0; i < length; ++i) dst[at + i] = source[i];
            }
            at += length;
            if (at >= checkpoint) {
                detail::checkInterrupt();
                checkpoint = at + (std::size_t{1} << 22);
            }
        }
    }
    if (at != expectedSize) corrupt("output smaller than declared");
    return out;
}

// --- Compression -------------------------------------------------------------------

namespace {

constexpr std::size_t kWindow = 32768;
constexpr std::size_t kBlock = 1 << 17;
constexpr int kHashBits = 15;
constexpr int kMinMatch = 4;  // hash of 4 bytes; matches of 3 bytes do not pay off in XML
constexpr int kMaxMatch = 258;
constexpr int kNiceLength = 128;
constexpr int kLazyLimit = 32;
constexpr int kMaxChain = 32;

inline std::uint32_t hash4(const std::uint8_t* p) noexcept {
    return (load32(p) * 2654435761u) >> (32 - kHashBits);
}

inline int floorLog2(std::uint32_t v) noexcept {
    int n = 0;
    while (v >>= 1) ++n;
    return n;
}

struct LengthCodes {
    std::uint8_t code[256];
    constexpr LengthCodes() : code{} {
        int c = 0;
        for (int length = 3; length <= 258; ++length) {
            while (c + 1 < 29 && kLengthBase[c + 1] <= length) ++c;
            code[length - 3] = static_cast<std::uint8_t>(c);
        }
    }
};
constexpr LengthCodes kLengthCodes;

inline int distanceCode(std::uint32_t distance) noexcept {
    const std::uint32_t d = distance - 1;
    if (d < 4) return static_cast<int>(d);
    const int n = floorLog2(d);
    return 2 * n + static_cast<int>((d >> (n - 1)) & 1);
}

/// Produces code lengths of at most maxLength bits from the frequencies (the Kraft equality holds).
void buildLengths(const std::uint32_t* frequency, int count, int maxLength, std::uint8_t* lengths) {
    struct Leaf {
        std::uint32_t weight;
        int symbol;
    };
    std::vector<Leaf> leaves;
    std::memset(lengths, 0, static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        if (frequency[i] > 0) leaves.push_back({frequency[i], i});
    }
    // Decoders expect a valid 1-bit code even in a tree with a single symbol.
    for (int i = 0; leaves.size() < 2; ++i) {
        const bool used = !leaves.empty() && leaves.front().symbol == i;
        if (!used) leaves.push_back({1, i});
    }
    std::sort(leaves.begin(), leaves.end(), [](const Leaf& a, const Leaf& b) {
        return a.weight != b.weight ? a.weight < b.weight : a.symbol < b.symbol;
    });

    // Huffman construction with two queues.
    const std::size_t n = leaves.size();
    std::vector<std::uint64_t> weight(2 * n - 1);
    std::vector<std::size_t> parent(2 * n - 1);
    for (std::size_t i = 0; i < n; ++i) weight[i] = leaves[i].weight;
    std::size_t leaf = 0, internal = n;
    for (std::size_t node = n; node < 2 * n - 1; ++node) {
        const auto pick = [&] {
            if (leaf < n && (internal >= node || weight[leaf] <= weight[internal])) return leaf++;
            return internal++;
        };
        const std::size_t a = pick();
        const std::size_t b = pick();
        weight[node] = weight[a] + weight[b];
        parent[a] = parent[b] = node;
    }
    std::vector<int> depth(2 * n - 1);
    std::vector<int> perLength(static_cast<std::size_t>(maxLength) + 1);
    depth[2 * n - 2] = 0;
    for (std::size_t i = 2 * n - 2; i-- > 0;) {
        depth[i] = depth[parent[i]] + 1;
        if (i < n) ++perLength[static_cast<std::size_t>(std::min(depth[i], maxLength))];
    }
    // If the truncated lengths exceed the code space, restore the balance by lengthening shorter codes.
    std::uint64_t total = 0;
    for (int length = 1; length <= maxLength; ++length)
        total += static_cast<std::uint64_t>(perLength[static_cast<std::size_t>(length)]) << (maxLength - length);
    const std::uint64_t capacity = std::uint64_t{1} << maxLength;
    while (total > capacity) {
        int length = maxLength - 1;
        while (perLength[static_cast<std::size_t>(length)] == 0) --length;
        --perLength[static_cast<std::size_t>(length)];
        perLength[static_cast<std::size_t>(length) + 1] += 2;
        --perLength[static_cast<std::size_t>(maxLength)];
        --total;
    }
    std::size_t index = 0;
    for (int length = maxLength; length >= 1; --length) {
        for (int k = perLength[static_cast<std::size_t>(length)]; k > 0; --k)
            lengths[leaves[index++].symbol] = static_cast<std::uint8_t>(length);
    }
}

void assignCodes(const std::uint8_t* lengths, int count, std::uint16_t* codes) {
    std::uint32_t perLength[16] = {};
    for (int i = 0; i < count; ++i) ++perLength[lengths[i]];
    perLength[0] = 0;
    std::uint32_t next[16] = {};
    for (int length = 1; length <= 15; ++length)
        next[length] = (next[length - 1] + perLength[length - 1]) << 1;
    for (int i = 0; i < count; ++i) {
        if (lengths[i] != 0)
            codes[i] = static_cast<std::uint16_t>(reverseBits(next[lengths[i]]++, lengths[i]));
    }
}

}  // namespace

Deflater::Deflater(std::string& out)
    : out_(out), head_(std::size_t{1} << kHashBits), previous_(kWindow) {
    buffer_.reserve(kWindow + kBlock);
    tokens_.reserve(kBlock / 2);
}

void Deflater::write(std::string_view data) {
    while (!data.empty()) {
        const std::size_t room = history_ + kBlock - buffer_.size();
        const std::size_t n = std::min(room, data.size());
        buffer_.insert(buffer_.end(), data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n));
        data.remove_prefix(n);
        if (buffer_.size() == history_ + kBlock) compressBlock(false);
    }
}

void Deflater::finish() {
    compressBlock(true);
    alignToByte();
}

void Deflater::putBits(std::uint32_t bits, int count) {
    bitBuffer_ |= static_cast<std::uint64_t>(bits) << bitCount_;
    bitCount_ += count;
    while (bitCount_ >= 8) {
        out_.push_back(static_cast<char>(bitBuffer_ & 0xFF));
        bitBuffer_ >>= 8;
        bitCount_ -= 8;
    }
}

void Deflater::alignToByte() {
    if (bitCount_ > 0) putBits(0, 8 - bitCount_);
}

void Deflater::insert(std::size_t position) noexcept {
    const std::uint32_t h = hash4(buffer_.data() + position);
    const std::uint32_t absolute = base_ + static_cast<std::uint32_t>(position);
    previous_[absolute & (kWindow - 1)] = head_[h];
    head_[h] = absolute;
}

Deflater::Match Deflater::findMatch(std::size_t position, std::size_t end, int atLeast) const noexcept {
    const std::uint8_t* const data = buffer_.data();
    const std::uint8_t* const here = data + position;
    const int limit = static_cast<int>(std::min<std::size_t>(kMaxMatch, end - position));
    const std::uint32_t absolute = base_ + static_cast<std::uint32_t>(position);
    Match best;
    int bestLength = std::max(atLeast, kMinMatch - 1);
    if (bestLength >= limit) return best;
    std::uint32_t candidate = head_[hash4(here)];
    for (int chain = kMaxChain; chain > 0 && candidate != 0; --chain) {
        const std::uint32_t distance = absolute - candidate;
        if (distance == 0 || distance > kWindow || distance > position) break;
        const std::uint8_t* const there = here - distance;
        if (there[bestLength] == here[bestLength] && load32(there) == load32(here)) {
            int length = 4;
            while (length < limit && there[length] == here[length]) ++length;
            if (length > bestLength) {
                best = {length, static_cast<int>(distance)};
                bestLength = length;
                if (length >= kNiceLength || length == limit) break;
            }
        }
        const std::uint32_t next = previous_[candidate & (kWindow - 1)];
        if (next >= candidate) break;
        candidate = next;
    }
    return best;
}

void Deflater::emitLiteral(std::uint8_t byte) {
    tokens_.push_back(byte);
    ++literalFrequency_[byte];
}

void Deflater::emitMatch(Match match) {
    tokens_.push_back(0x80000000u | static_cast<std::uint32_t>(match.length - 3) << 15 |
                      static_cast<std::uint32_t>(match.distance - 1));
    ++literalFrequency_[257u + kLengthCodes.code[match.length - 3]];
    ++distanceFrequency_[static_cast<std::size_t>(distanceCode(static_cast<std::uint32_t>(match.distance)))];
}

void Deflater::compressBlock(bool last) {
    detail::checkInterrupt();
    const std::size_t end = buffer_.size();
    std::size_t position = history_;
    tokens_.clear();
    literalFrequency_.fill(0);
    distanceFrequency_.fill(0);

    const auto insertUntil = [&](std::size_t stop) {
        for (; position < stop; ++position) {
            if (position + 4 <= end) insert(position);
        }
    };

    // Lazy matching, one step ahead: if the next position has a longer match, write this byte as a literal and
    // prefer that one.
    Match pending;
    bool hasPending = false;
    while (position < end) {
        Match match;
        if (position + 4 <= end) {
            match = findMatch(position, end, hasPending ? pending.length : 0);
            insert(position);
        }
        if (hasPending) {
            if (match.length <= pending.length) {
                emitMatch(pending);
                const std::size_t stop = position - 1 + static_cast<std::size_t>(pending.length);
                ++position;
                insertUntil(stop);
                hasPending = false;
                continue;
            }
            emitLiteral(buffer_[position - 1]);
            hasPending = false;
        }
        if (match.length >= kLazyLimit) {
            emitMatch(match);
            const std::size_t stop = position + static_cast<std::size_t>(match.length);
            ++position;
            insertUntil(stop);
        } else if (match.length > 0) {
            pending = match;
            hasPending = true;
            ++position;
        } else {
            emitLiteral(buffer_[position++]);
        }
    }

    flushTokens({reinterpret_cast<const char*>(buffer_.data()) + history_, end - history_}, last);

    // Move the last 32 KB to the front for the next block.
    if (end > kWindow) {
        const std::size_t shift = end - kWindow;
        std::memmove(buffer_.data(), buffer_.data() + shift, kWindow);
        buffer_.resize(kWindow);
        base_ += static_cast<std::uint32_t>(shift);
    }
    history_ = buffer_.size();
}

void Deflater::flushTokens(std::string_view raw, bool last) {
    ++literalFrequency_[256];
    std::uint8_t lengths[286 + 30];
    std::uint8_t literalLengths[286];
    std::uint8_t distanceLengths[30];
    buildLengths(literalFrequency_.data(), 286, 15, literalLengths);
    buildLengths(distanceFrequency_.data(), 30, 15, distanceLengths);

    int literalCount = 286;
    while (literalCount > 257 && literalLengths[literalCount - 1] == 0) --literalCount;
    int distanceCount = 30;
    while (distanceCount > 1 && distanceLengths[distanceCount - 1] == 0) --distanceCount;
    std::memcpy(lengths, literalLengths, static_cast<std::size_t>(literalCount));
    std::memcpy(lengths + literalCount, distanceLengths, static_cast<std::size_t>(distanceCount));

    // Compress the code lengths with the repeat codes 16/17/18.
    struct Run {
        std::uint8_t symbol, extra;
    };
    std::vector<Run> runs;
    std::uint32_t codeFrequency[19] = {};
    const int total = literalCount + distanceCount;
    for (int i = 0; i < total;) {
        const std::uint8_t value = lengths[i];
        int repeat = 1;
        while (i + repeat < total && lengths[i + repeat] == value) ++repeat;
        i += repeat;
        if (value == 0) {
            while (repeat >= 11) {
                const int n = std::min(repeat, 138);
                runs.push_back({18, static_cast<std::uint8_t>(n - 11)});
                repeat -= n;
            }
            if (repeat >= 3) {
                runs.push_back({17, static_cast<std::uint8_t>(repeat - 3)});
                repeat = 0;
            }
        } else {
            runs.push_back({value, 0});
            --repeat;
            while (repeat >= 3) {
                const int n = std::min(repeat, 6);
                runs.push_back({16, static_cast<std::uint8_t>(n - 3)});
                repeat -= n;
            }
        }
        while (repeat-- > 0) runs.push_back({value, 0});
    }
    for (const Run& run : runs) ++codeFrequency[run.symbol];
    std::uint8_t codeLengths[19];
    buildLengths(codeFrequency, 19, 7, codeLengths);
    int codeCount = 19;
    while (codeCount > 4 && codeLengths[kCodeLengthOrder[codeCount - 1]] == 0) --codeCount;

    std::uint8_t fixedLiteral[288];
    for (int i = 0; i < 288; ++i)
        fixedLiteral[i] = static_cast<std::uint8_t>(i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
    std::uint8_t fixedDistance[30];
    std::memset(fixedDistance, 5, sizeof fixedDistance);

    // Choose the smallest of the three block types.
    std::uint64_t dynamicBits = 14 + 3u * static_cast<unsigned>(codeCount);
    for (const Run& run : runs)
        dynamicBits += codeLengths[run.symbol] + (run.symbol == 16 ? 2u : run.symbol == 17 ? 3u : run.symbol == 18 ? 7u : 0u);
    std::uint64_t fixedBits = 0;
    for (std::size_t i = 0; i < 286; ++i) {
        const std::uint64_t extra = i > 256 ? kLengthExtra[i - 257] : 0;
        dynamicBits += literalFrequency_[i] * (literalLengths[i] + extra);
        fixedBits += literalFrequency_[i] * (fixedLiteral[i] + extra);
    }
    for (std::size_t i = 0; i < 30; ++i) {
        dynamicBits += static_cast<std::uint64_t>(distanceFrequency_[i]) * (distanceLengths[i] + kDistanceExtra[i]);
        fixedBits += static_cast<std::uint64_t>(distanceFrequency_[i]) * (5u + kDistanceExtra[i]);
    }
    const std::uint64_t storedBits = 8 * static_cast<std::uint64_t>(raw.size()) + 40 * (raw.size() / 65535 + 1);

    if (storedBits < dynamicBits && storedBits < fixedBits) {
        do {
            const std::size_t n = std::min<std::size_t>(raw.size(), 65535);
            putBits(last && n == raw.size() ? 1 : 0, 1);
            putBits(0, 2);
            alignToByte();
            putBits(static_cast<std::uint32_t>(n), 16);
            putBits(static_cast<std::uint32_t>(~n & 0xFFFF), 16);
            out_.append(raw.substr(0, n));
            raw.remove_prefix(n);
        } while (!raw.empty());
        return;
    }

    putBits(last ? 1 : 0, 1);
    const bool dynamic = dynamicBits < fixedBits;
    std::uint16_t literalCodes[288] = {};
    std::uint16_t distanceCodes[30] = {};
    const std::uint8_t* literalSizes = dynamic ? literalLengths : fixedLiteral;
    const std::uint8_t* distanceSizes = dynamic ? distanceLengths : fixedDistance;
    putBits(dynamic ? 2 : 1, 2);
    if (dynamic) {
        putBits(static_cast<std::uint32_t>(literalCount - 257), 5);
        putBits(static_cast<std::uint32_t>(distanceCount - 1), 5);
        putBits(static_cast<std::uint32_t>(codeCount - 4), 4);
        for (int i = 0; i < codeCount; ++i) putBits(codeLengths[kCodeLengthOrder[i]], 3);
        std::uint16_t codes[19] = {};
        assignCodes(codeLengths, 19, codes);
        for (const Run& run : runs) {
            putBits(codes[run.symbol], codeLengths[run.symbol]);
            if (run.symbol >= 16) putBits(run.extra, run.symbol == 16 ? 2 : run.symbol == 17 ? 3 : 7);
        }
    }
    assignCodes(literalSizes, dynamic ? 286 : 288, literalCodes);
    assignCodes(distanceSizes, 30, distanceCodes);

    for (std::uint32_t token : tokens_) {
        if ((token & 0x80000000u) == 0) {
            putBits(literalCodes[token], literalSizes[token]);
            continue;
        }
        const std::uint32_t length = ((token >> 15) & 0xFF) + 3;
        const std::uint32_t distance = (token & 0x7FFF) + 1;
        const int lengthCode = kLengthCodes.code[length - 3];
        putBits(literalCodes[257 + lengthCode], literalSizes[257 + lengthCode]);
        if (kLengthExtra[lengthCode] > 0) putBits(length - kLengthBase[lengthCode], kLengthExtra[lengthCode]);
        const int code = distanceCode(distance);
        putBits(distanceCodes[code], distanceSizes[code]);
        if (kDistanceExtra[code] > 0) putBits(distance - kDistanceBase[code], kDistanceExtra[code]);
    }
    putBits(literalCodes[256], literalSizes[256]);
}

}  // namespace sharpexcel::zip
