// Kullanıcının yazdığı metni sayı, tarih, yüzde ya da para tutarı olarak yorumlama.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/number_format.hpp"

namespace sharpexcel::detail {

struct ParsedInput {
    double value = 0;
    std::string format;  ///< girdiye uygun sayı biçimi; düz sayıda boş
};

/// options: ayraçlar ve (dil İngilizce değilse) gün/ay sırası
std::optional<ParsedInput> parseInput(std::string_view text, const FormatOptions& options, bool dates = true);

/// "true"/"false" ve Türkçede "DOĞRU"/"YANLIŞ"; harf büyüklüğü önemsizdir.
std::optional<bool> parseBoolean(std::string_view text, std::string_view language);

/// "00123" ve 15 basamaktan uzun numaralar kimliktir; sayıya çevrilirse bozulur.
bool looksLikeCode(std::string_view text) noexcept;

bool hasWildcard(std::string_view pattern) noexcept;

/// * ve ? joker karakterli, harf büyüklüğüne duyarsız desen. ~ sonraki jokeri düz yapar.
/// Desen bir kez çözülür, yüz binlerce hücreyle karşılaştırılabilir.
class Wildcard {
public:
    explicit Wildcard(std::string_view pattern);
    /// Metnin tamamı desene uyuyor mu?
    bool matches(std::string_view text) const;
    /// from konumundan (karakter) başlayarak desenin uyduğu ilk yer; yoksa npos.
    std::size_t search(std::string_view text, std::size_t from) const;
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

private:
    static constexpr char32_t kAny = 0xFFFFFFFF;  ///< '?'
    static std::u32string fold(std::string_view text);
    static bool fits(const std::u32string& part, const std::u32string& text, std::size_t at) noexcept;
    static std::size_t locate(const std::u32string& part, const std::u32string& text, std::size_t from);
    std::vector<std::u32string> parts_;  ///< '*' işaretlerinin arasında kalan parçalar
};

}  // namespace sharpexcel::detail
