// Text helpers: UTF-8, code pages, number ↔ text conversion.
// None of the functions depends on the system locale.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sharpexcel::text {

// --- UTF-8 -----------------------------------------------------------------

/// Reads the code point at position i and advances i. Returns U+FFFD for a malformed byte.
char32_t decodeUtf8(std::string_view s, std::size_t& i) noexcept;
void appendUtf8(std::string& out, char32_t cp);

std::u32string toUtf32(std::string_view s);
std::string fromUtf32(std::u32string_view s);
std::u16string toUtf16(std::string_view s);
std::string fromUtf16(std::u16string_view s);

/// Number of code points.
std::size_t length(std::string_view s) noexcept;
/// Length as counted by Excel: UTF-16 units.
std::size_t utf16Length(std::string_view s) noexcept;
/// At most `size` bytes from the beginning, without cutting a character in half.
std::string_view firstBytes(std::string_view s, std::size_t size) noexcept;
bool isAscii(std::string_view s) noexcept;
bool isValidUtf8(std::string_view s) noexcept;

// --- Case and comparison -----------------------------------------------------

char32_t toUpper(char32_t c) noexcept;
char32_t toLower(char32_t c) noexcept;
bool isAlpha(char32_t c) noexcept;
std::string upper(std::string_view s);
std::string lower(std::string_view s);
std::string proper(std::string_view s);

std::string asciiUpper(std::string_view s);
bool iequals(std::string_view a, std::string_view b) noexcept;  ///< folds ASCII only

/// Case-insensitive ordering; an accented letter comes right after its base letter.
int compare(std::string_view a, std::string_view b) noexcept;

// --- General -----------------------------------------------------------------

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

// --- Numbers -----------------------------------------------------------------

/// Parses the text if all of it is a number with a dot as the decimal separator.
std::optional<double> parseNumber(std::string_view s) noexcept;
std::optional<long long> parseInteger(std::string_view s) noexcept;

/// The shortest notation that reads back as the same double (for writing to files).
std::string numberToString(double value);

/// The notation with 15 significant digits that Excel uses to convert numbers to text.
std::string numberToText(double value);

/// Decimal expansion rounded to 15 significant digits: value = 0.d1d2d3... × 10^exponent
struct Decimal {
    bool negative = false;
    std::string digits;  ///< trailing zeros removed; empty for zero
    int exponent = 0;
};
Decimal toDecimal(double value, int significant = 15);
/// Keeps the first keep digits and rounds the rest half up.
void roundDigits(Decimal& d, int keep);

/// Rounds half away from zero on the decimal expansion: 1.005 → 1.01
double roundDecimal(double value, int places);

// --- Encodings -----------------------------------------------------------------

/// Converts between UTF-8 and a code page: 65001 (UTF-8), 1200 (UTF-16LE), 1201 (UTF-16BE) or one of the
/// single-byte ones in codepages.cpp. Characters the code page does not have become "?".
std::string decode(std::string_view bytes, int codepage);
std::string encode(std::string_view utf8, int codepage);
/// "UTF-8", "windows-1252", "ISO-8859-9"... → code page number; 0 if unknown
int codepageFromName(std::string_view name);

/// The file path as UTF-8 text. Needed because path::u8string returns another type in C++20.
std::string pathText(const std::filesystem::path& path);

std::string base64(std::string_view bytes);
std::string hex(std::uint32_t value, int width);

}  // namespace sharpexcel::text
