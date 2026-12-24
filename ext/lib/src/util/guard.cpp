#include "util/guard.hpp"

#include <chrono>
#include <exception>
#include <random>
#include <string>

#include "sharpexcel/error.hpp"
#include "sharpexcel/interrupt.hpp"

namespace sharpexcel {

namespace {
thread_local InterruptHandler interruptHandler = nullptr;
}  // namespace

void setInterruptHandler(InterruptHandler handler) noexcept { interruptHandler = handler; }

namespace detail {

void checkInterrupt() {
    if (interruptHandler) interruptHandler();
}

void Budget::exceeded() const {
    throw LimitException("The file expands to more than " + std::to_string(limit_ >> 20) +
                         " MB; refusing to read it (see Reader::setMaxExpandedSize)");
}

namespace {

struct HashKey {
    std::uint64_t k0, k1;
    HashKey() noexcept {
        // Without a source of randomness (or if it throws), the clock and the address layout are used.
        k0 = static_cast<std::uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
        k1 = reinterpret_cast<std::uintptr_t>(this) * 0x9E3779B97F4A7C15u;
        try {
            std::random_device device;
            k0 ^= static_cast<std::uint64_t>(device()) << 32 | device();
            k1 ^= static_cast<std::uint64_t>(device()) << 32 | device();
        } catch (const std::exception&) {
        }
    }
};

inline std::uint64_t rotate(std::uint64_t v, int n) noexcept { return v << n | v >> (64 - n); }

struct SipState {
    std::uint64_t v0, v1, v2, v3;
    void round() noexcept {
        v0 += v1, v1 = rotate(v1, 13), v1 ^= v0, v0 = rotate(v0, 32);
        v2 += v3, v3 = rotate(v3, 16), v3 ^= v2;
        v0 += v3, v3 = rotate(v3, 21), v3 ^= v0;
        v2 += v1, v1 = rotate(v1, 17), v1 ^= v2, v2 = rotate(v2, 32);
    }
};

}  // namespace

std::uint64_t hashBytes(std::string_view bytes) noexcept {
    static const HashKey key;
    SipState s{key.k0 ^ 0x736F6D6570736575u, key.k1 ^ 0x646F72616E646F6Du, key.k0 ^ 0x6C7967656E657261u, key.k1 ^ 0x7465646279746573u};
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data());
    std::size_t left = bytes.size();
    const auto word = [](const unsigned char* q, std::size_t n) noexcept {
        std::uint64_t m = 0;
        for (std::size_t i = 0; i < n; ++i) m |= static_cast<std::uint64_t>(q[i]) << (8 * i);
        return m;
    };
    for (; left >= 8; p += 8, left -= 8) {
        const std::uint64_t m = word(p, 8);
        s.v3 ^= m;
        s.round();
        s.v0 ^= m;
    }
    const std::uint64_t tail = word(p, left) | static_cast<std::uint64_t>(bytes.size()) << 56;
    s.v3 ^= tail;
    s.round();
    s.v0 ^= tail;
    s.v2 ^= 0xFF;
    s.round();
    s.round();
    s.round();
    return s.v0 ^ s.v1 ^ s.v2 ^ s.v3;
}

}  // namespace detail

}  // namespace sharpexcel
