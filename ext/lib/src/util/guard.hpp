// Shared protection against untrusted files: interrupt checks, expansion budget, salted hash.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace sharpexcel::detail {

/// Calls the handler set with setInterruptHandler.
void checkInterrupt();

/// Cheap check for loops: the handler is called about once per 1024 units of work.
class Poll {
public:
    void operator()(std::size_t work = 1) {
        work_ += work;
        if (work_ >= 1024) {
            work_ = 0;
            checkInterrupt();
        }
    }

private:
    std::size_t work_ = 0;
};

/// A file of a few kilobytes must not be able to fill the whole memory through compression and repetition. Any
/// growth without a counterpart in the file is deducted from here; LimitException is thrown when it runs out.
class Budget {
public:
    explicit Budget(std::uint64_t limit) noexcept : limit_(limit), left_(limit) {}
    void spend(std::uint64_t bytes) {
        if (bytes > left_) exceeded();
        left_ -= bytes;
    }

private:
    [[noreturn]] void exceeded() const;
    std::uint64_t limit_;
    std::uint64_t left_;
};

/// SipHash-1-3 with a random key per process. The key of std::hash is fixed, so tables could be slowed down on
/// purpose by putting thousands of strings with the same hash into a file.
std::uint64_t hashBytes(std::string_view bytes) noexcept;

struct TextHash {
    std::size_t operator()(std::string_view s) const noexcept { return static_cast<std::size_t>(hashBytes(s)); }
};

/// Stack address: to measure how much space recursive evaluation has used.
inline std::uintptr_t stackPosition() noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
#else
    const volatile char here = 0;
    return reinterpret_cast<std::uintptr_t>(&here);
#endif
}

}  // namespace sharpexcel::detail
