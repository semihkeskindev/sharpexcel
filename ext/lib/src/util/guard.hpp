// Güvenilmeyen dosyalara karşı ortak korumalar: iptal yoklaması, açılma bütçesi, tuzlu özet.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace sharpexcel::detail {

/// setInterruptHandler ile verilen işleyiciyi çağırır.
void checkInterrupt();

/// Döngüler için ucuz yoklama: işleyici yaklaşık her 1024 birim işte bir çağrılır.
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

/// Birkaç kilobaytlık dosya, sıkıştırma ve yinelemeyle belleğin tamamına açılamasın.
/// Dosyada karşılığı olmayan her büyüme buradan düşülür; bitince LimitException fırlatılır.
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

/// SipHash-1-3, süreç başına rastgele anahtarla. std::hash'in anahtarı sabittir; dosyaya aynı
/// özeti veren binlerce metin konarak tablolar kasten yavaşlatılabilirdi.
std::uint64_t hashBytes(std::string_view bytes) noexcept;

struct TextHash {
    std::size_t operator()(std::string_view s) const noexcept { return static_cast<std::size_t>(hashBytes(s)); }
};

/// Yığın adresi: özyinelemeli değerlendirmenin ne kadar yer tükettiğini ölçmek için.
inline std::uintptr_t stackPosition() noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0));
#else
    const volatile char here = 0;
    return reinterpret_cast<std::uintptr_t>(&here);
#endif
}

}  // namespace sharpexcel::detail
