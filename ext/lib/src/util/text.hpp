// Metin yardımcıları: UTF-8, kod sayfaları, sayı ↔ metin dönüşümü.
// Hiçbir işlev sistem yerel ayarına (locale) bağlı değildir.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sharpexcel::text {

// --- UTF-8 -----------------------------------------------------------------

/// i konumundaki kod noktasını okur ve i'yi ilerletir. Bozuk baytta U+FFFD döner.
char32_t decodeUtf8(std::string_view s, std::size_t& i) noexcept;
void appendUtf8(std::string& out, char32_t cp);

std::u32string toUtf32(std::string_view s);
std::string fromUtf32(std::u32string_view s);
std::u16string toUtf16(std::string_view s);
std::string fromUtf16(std::u16string_view s);

/// Kod noktası sayısı.
std::size_t length(std::string_view s) noexcept;
/// Excel'in saydığı uzunluk: UTF-16 birimi.
std::size_t utf16Length(std::string_view s) noexcept;
bool isAscii(std::string_view s) noexcept;
bool isValidUtf8(std::string_view s) noexcept;

// --- Büyük/küçük harf ve karşılaştırma ---------------------------------------

char32_t toUpper(char32_t c) noexcept;
char32_t toLower(char32_t c) noexcept;
bool isAlpha(char32_t c) noexcept;
std::string upper(std::string_view s);
std::string lower(std::string_view s);
std::string proper(std::string_view s);

std::string asciiUpper(std::string_view s);
bool iequals(std::string_view a, std::string_view b) noexcept;  ///< yalnızca ASCII katlama

/// Harf büyüklüğüne duyarsız sıralama; aksanlı harf, temel harfinden hemen sonra gelir.
int compare(std::string_view a, std::string_view b) noexcept;

// --- Genel -------------------------------------------------------------------

std::string_view trim(std::string_view s) noexcept;
std::vector<std::string_view> split(std::string_view s, char separator);
std::string replaceAll(std::string s, std::string_view from, std::string_view to);
inline bool startsWith(std::string_view s, std::string_view p) noexcept {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}
inline bool endsWith(std::string_view s, std::string_view p) noexcept {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}
inline bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }

// --- Sayılar -----------------------------------------------------------------

/// Metnin tamamı ondalık ayracı nokta olan bir sayıysa çözer.
std::optional<double> parseNumber(std::string_view s) noexcept;
std::optional<long long> parseInteger(std::string_view s) noexcept;

/// Geri okunduğunda aynı double'ı veren en kısa gösterim (dosyaya yazmak için).
std::string numberToString(double value);

/// Excel'in sayıyı metne çevirirken kullandığı 15 anlamlı basamaklı gösterim.
std::string numberToText(double value);

/// 15 anlamlı basamağa yuvarlanmış ondalık açılım: value = 0.d1d2d3... × 10^exponent
struct Decimal {
    bool negative = false;
    std::string digits;  ///< sondaki sıfırlar atılmış; sıfır için boş
    int exponent = 0;
};
Decimal toDecimal(double value, int significant = 15);
/// İlk keep basamağı tutar, kalanı yarım yukarı yuvarlar.
void roundDigits(Decimal& d, int keep);

/// Ondalık açılım üzerinde yarımı sıfırdan uzağa yuvarlar: 1.005 → 1.01
double roundDecimal(double value, int places);

// --- Kodlamalar ----------------------------------------------------------------

/// Tek baytlı kod sayfası ya da UTF-16 metni UTF-8'e çevirir.
/// Desteklenen: 1252, 1254, 28591, 28599, 1200 (UTF-16LE), 1201 (UTF-16BE), 65001
std::string decode(std::string_view bytes, int codepage);
std::string encode(std::string_view utf8, int codepage);
/// "UTF-8", "windows-1254", "ISO-8859-9"... → kod sayfası numarası; bilinmiyorsa 0
int codepageFromName(std::string_view name);

/// Dosya yolunun UTF-8 metni. path::u8string C++20'de başka tür döndürdüğü için gerekli.
std::string pathText(const std::filesystem::path& path);

std::string base64(std::string_view bytes);
std::string hex(std::uint32_t value, int width);

}  // namespace sharpexcel::text
