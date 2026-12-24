#include "util/text.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "util/codepages.hpp"

namespace sharpexcel::text {

// --- UTF-8 -----------------------------------------------------------------

char32_t decodeUtf8(std::string_view s, std::size_t& i) noexcept {
    const auto byte = [&](std::size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned char lead = byte(i);
    if (lead < 0x80) {
        ++i;
        return lead;
    }
    std::size_t extra = 0;
    char32_t cp = 0;
    char32_t minimum = 0;
    if ((lead & 0xE0) == 0xC0) {
        extra = 1, cp = lead & 0x1F, minimum = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
        extra = 2, cp = lead & 0x0F, minimum = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
        extra = 3, cp = lead & 0x07, minimum = 0x10000;
    } else {
        ++i;
        return 0xFFFD;
    }
    if (i + extra >= s.size()) {
        ++i;
        return 0xFFFD;
    }
    for (std::size_t k = 1; k <= extra; ++k) {
        const unsigned char next = byte(i + k);
        if ((next & 0xC0) != 0x80) {
            ++i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (next & 0x3F);
    }
    if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        ++i;
        return 0xFFFD;
    }
    i += extra + 1;
    return cp;
}

void appendUtf8(std::string& out, char32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

std::u32string toUtf32(std::string_view s) {
    std::u32string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) out += decodeUtf8(s, i);
    return out;
}

std::string fromUtf32(std::u32string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char32_t c : s) appendUtf8(out, c);
    return out;
}

std::u16string toUtf16(std::string_view s) {
    std::u16string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const char32_t cp = decodeUtf8(s, i);
        if (cp < 0x10000) {
            out += static_cast<char16_t>(cp);
        } else {
            out += static_cast<char16_t>(0xD800 + ((cp - 0x10000) >> 10));
            out += static_cast<char16_t>(0xDC00 + ((cp - 0x10000) & 0x3FF));
        }
    }
    return out;
}

std::string fromUtf16(std::u16string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        char32_t cp = s[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (static_cast<char32_t>(s[i + 1]) - 0xDC00);
            ++i;
        }
        appendUtf8(out, cp);
    }
    return out;
}

std::size_t length(std::string_view s) noexcept {
    if (isAscii(s)) return s.size();
    std::size_t n = 0;
    for (std::size_t i = 0; i < s.size(); ++n) decodeUtf8(s, i);
    return n;
}

std::size_t utf16Length(std::string_view s) noexcept {
    std::size_t n = 0;
    for (std::size_t i = 0; i < s.size(); ++n) n += decodeUtf8(s, i) >= 0x10000;
    return n;
}

std::string_view firstBytes(std::string_view s, std::size_t size) noexcept {
    if (s.size() <= size) return s;
    while (size > 0 && (static_cast<unsigned char>(s[size]) & 0xC0) == 0x80) --size;
    return s.substr(0, size);
}

bool isAscii(std::string_view s) noexcept {
    for (char c : s) {
        if (static_cast<unsigned char>(c) >= 0x80) return false;
    }
    return true;
}

bool isValidUtf8(std::string_view s) noexcept {
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t at = i;
        // A U+FFFD that is really written in the text (EF BF BD) does not count as an error.
        if (decodeUtf8(s, i) == 0xFFFD && s.substr(at, 3) != "\xEF\xBF\xBD") return false;
    }
    return true;
}

// --- Upper and lower case ------------------------------------------------------

char32_t toUpper(char32_t c) noexcept {
    if (c < 0x80) return (c >= 'a' && c <= 'z') ? c - 32 : c;
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32;
    if (c == 0xFF) return 0x178;
    if (c == 0x131) return 'I';
    if (c >= 0x100 && c <= 0x137 && c != 0x130) return c & ~char32_t{1};
    if (c >= 0x139 && c <= 0x148) return (c & 1) ? c : c - 1;
    if (c >= 0x14A && c <= 0x177) return c & ~char32_t{1};
    if (c >= 0x179 && c <= 0x17E) return (c & 1) ? c : c - 1;
    if (c == 0x3AC) return 0x386;
    if (c >= 0x3AD && c <= 0x3AF) return c - 37;
    if (c == 0x3C2) return 0x3A3;
    if (c >= 0x3B1 && c <= 0x3CB) return c - 32;
    if (c == 0x3CC) return 0x38C;
    if (c == 0x3CD || c == 0x3CE) return c - 63;
    if (c >= 0x430 && c <= 0x44F) return c - 32;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
    if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) return c & ~char32_t{1};
    if ((c >= 0x1E00 && c <= 0x1E95) || (c >= 0x1EA0 && c <= 0x1EFF)) return c & ~char32_t{1};
    return c;
}

char32_t toLower(char32_t c) noexcept {
    if (c < 0x80) return (c >= 'A' && c <= 'Z') ? c + 32 : c;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c == 0x178) return 0xFF;
    if (c == 0x130) return 'i';
    if (c >= 0x100 && c <= 0x137 && c != 0x131) return c | 1;
    if (c >= 0x139 && c <= 0x148) return (c & 1) ? c + 1 : c;
    if (c >= 0x14A && c <= 0x177) return c | 1;
    if (c >= 0x179 && c <= 0x17E) return (c & 1) ? c + 1 : c;
    if (c == 0x386) return 0x3AC;
    if (c >= 0x388 && c <= 0x38A) return c + 37;
    if (c == 0x38C) return 0x3CC;
    if (c == 0x38E || c == 0x38F) return c + 63;
    if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if ((c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) return c | 1;
    if ((c >= 0x1E00 && c <= 0x1E95) || (c >= 0x1EA0 && c <= 0x1EFF)) return c | 1;
    return c;
}

bool isAlpha(char32_t c) noexcept {
    if (c < 0x80) return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA;
    if (c == 0xD7 || c == 0xF7) return false;
    if (c < 0x2000) return !(c >= 0x300 && c <= 0x36F);
    return (c >= 0x2C00 && c <= 0x2DFF) || (c >= 0x3040 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFFDC);
}

std::string upper(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) appendUtf8(out, toUpper(decodeUtf8(s, i)));
    return out;
}

std::string lower(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) appendUtf8(out, toLower(decodeUtf8(s, i)));
    return out;
}

std::string proper(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    bool inWord = false;
    for (std::size_t i = 0; i < s.size();) {
        const char32_t c = decodeUtf8(s, i);
        const bool alpha = isAlpha(c);
        appendUtf8(out, !alpha ? c : inWord ? toLower(c) : toUpper(c));
        inWord = alpha;
    }
    return out;
}

std::string asciiUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    }
    return out;
}

bool iequals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char x = a[i];
        char y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x + 32);
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y + 32);
        if (x != y) return false;
    }
    return true;
}

namespace {

/// Base letter of an accented Latin letter that is already in lower case. Others are returned unchanged.
char32_t baseLetter(char32_t c) noexcept {
    if (c == 0xDF) return 's';
    if (c < 0xE0 || c > 0x17F || c == 0xF7) return c;
    static constexpr char kLatin1[] = "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
    static constexpr char kExtendedA[] =
        "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooooo"
        "rrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
    static_assert(sizeof kLatin1 == 33 && sizeof kExtendedA == 129);
    return static_cast<char32_t>(c < 0x100 ? kLatin1[c - 0xE0] : kExtendedA[c - 0x100]);
}

}  // namespace

int compare(std::string_view a, std::string_view b) noexcept {
    std::size_t i = 0;
    std::size_t j = 0;
    int accent = 0;
    while (i < a.size() && j < b.size()) {
        const char32_t x = toLower(decodeUtf8(a, i));
        const char32_t y = toLower(decodeUtf8(b, j));
        if (x == y) continue;
        const char32_t bx = baseLetter(x);
        const char32_t by = baseLetter(y);
        if (bx != by) return bx < by ? -1 : 1;
        if (accent == 0) accent = x < y ? -1 : 1;
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return accent;
}

// --- General -------------------------------------------------------------------

std::string_view trim(std::string_view s) noexcept {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!s.empty() && space(s.front())) s.remove_prefix(1);
    while (!s.empty() && space(s.back())) s.remove_suffix(1);
    return s;
}

std::vector<std::string_view> split(std::string_view s, char separator) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = s.find(separator, start);
        if (end == std::string_view::npos) {
            parts.push_back(s.substr(start));
            return parts;
        }
        parts.push_back(s.substr(start, end - start));
        start = end + 1;
    }
}

std::string replaceAll(std::string s, std::string_view from, std::string_view to) {
    if (from.empty()) return s;
    std::size_t at = s.find(from);
    if (at == std::string::npos) return s;
    // Replacing in place would shift the rest at every match, which is quadratic for long text.
    std::string out;
    out.reserve(s.size());
    std::size_t copied = 0;
    for (; at != std::string::npos; at = s.find(from, copied)) {
        out.append(s, copied, at - copied);
        out += to;
        copied = at + from.size();
    }
    out.append(s, copied, std::string::npos);
    return out;
}

// --- Numbers ---------------------------------------------------------------------

#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
#define SHARPEXCEL_FLOAT_CHARCONV 1
#endif

namespace {

/// "Numbers" longer than this are treated as text; the longest full expansion of a double has 1074 digits.
constexpr std::size_t kMaxNumberLength = 1100;

/// Accepts only [sign] digits [. digits] [E sign digits].
bool looksNumeric(std::string_view s) noexcept {
    std::size_t i = 0;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
    std::size_t digits = 0;
    while (i < s.size() && isDigit(s[i])) ++i, ++digits;
    if (i < s.size() && s[i] == '.') {
        ++i;
        while (i < s.size() && isDigit(s[i])) ++i, ++digits;
    }
    if (digits == 0) return false;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
        const std::size_t at = i;
        while (i < s.size() && isDigit(s[i])) ++i;
        if (i == at) return false;
    }
    return i == s.size();
}

}  // namespace

std::optional<double> parseNumber(std::string_view s) noexcept {
    if (s.size() > kMaxNumberLength || !looksNumeric(s)) return std::nullopt;
    if (s.front() == '+') s.remove_prefix(1);
#ifdef SHARPEXCEL_FLOAT_CHARCONV
    double value = 0;
    const auto result = std::from_chars(s.data(), s.data() + s.size(), value);
    if (result.ec == std::errc::result_out_of_range) {
        // Underflow goes to zero; overflow is not accepted as a number.
        const std::size_t e = s.find_first_of("eE");
        if (e != std::string_view::npos && e + 1 < s.size() && s[e + 1] == '-') return 0.0;
        return std::nullopt;
    }
    if (result.ec != std::errc()) return std::nullopt;
    return value;
#else
    // strtod expects the decimal separator of the current locale; convert the dot to it.
    char probe[8];
    std::snprintf(probe, sizeof probe, "%.1f", 0.5);
    const char point = probe[1];
    char copy[kMaxNumberLength + 1];  // noexcept: no memory may be allocated here
    std::replace_copy(s.begin(), s.end(), copy, '.', point);
    copy[s.size()] = '\0';
    char* end = nullptr;
    const double value = std::strtod(copy, &end);
    if (end != copy + s.size() || !std::isfinite(value)) return std::nullopt;
    return value;
#endif
}

std::optional<long long> parseInteger(std::string_view s) noexcept {
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    long long value = 0;
    const auto result = std::from_chars(s.data(), s.data() + s.size(), value);
    if (result.ec != std::errc() || result.ptr != s.data() + s.size() || s.empty()) return std::nullopt;
    return value;
}

std::string numberToString(double value) {
    if (value == 0 || !std::isfinite(value)) return "0";
    char buffer[40];
    if (value == std::floor(value) && std::fabs(value) < 1e15) {
        const auto r = std::to_chars(buffer, buffer + sizeof buffer, static_cast<long long>(value));
        return std::string(buffer, r.ptr);
    }
#ifdef SHARPEXCEL_FLOAT_CHARCONV
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value);
    std::string out(buffer, result.ptr);
#else
    for (int precision = 15; precision <= 17; ++precision) {
        std::snprintf(buffer, sizeof buffer, "%.*g", precision, value);
        if (std::strtod(buffer, nullptr) == value) break;
    }
    std::string out(buffer);
    std::replace(out.begin(), out.end(), ',', '.');
#endif
    std::replace(out.begin(), out.end(), 'e', 'E');
    return out;
}

Decimal toDecimal(double value, int significant) {
    Decimal d;
    if (value == 0 || !std::isfinite(value)) return d;
    d.negative = value < 0;
    char buffer[48];
    std::snprintf(buffer, sizeof buffer, "%.*e", significant - 1, std::fabs(value));
    const char* p = buffer;
    for (; *p != 'e'; ++p) {
        if (isDigit(*p)) d.digits += *p;
    }
    d.exponent = std::atoi(p + 1) + 1;
    while (!d.digits.empty() && d.digits.back() == '0') d.digits.pop_back();
    return d;
}

void roundDigits(Decimal& d, int keep) {
    if (keep >= static_cast<int>(d.digits.size())) return;
    if (keep < 0) {
        d = Decimal();
        return;
    }
    const bool up = d.digits[static_cast<std::size_t>(keep)] >= '5';
    d.digits.resize(static_cast<std::size_t>(keep));
    if (up) {
        while (!d.digits.empty() && d.digits.back() == '9') d.digits.pop_back();
        if (d.digits.empty()) {
            d.digits = "1";
            ++d.exponent;
        } else {
            ++d.digits.back();
        }
    }
    while (!d.digits.empty() && d.digits.back() == '0') d.digits.pop_back();
}

double roundDecimal(double value, int places) {
    if (value == 0 || !std::isfinite(value) || places > 300) return value;
    Decimal d = toDecimal(value);
    const int keep = d.exponent + std::max(places, -400);
    if (keep >= static_cast<int>(d.digits.size())) return value;
    roundDigits(d, keep);
    if (d.digits.empty()) return 0;
    const std::string s = (d.negative ? "-0." : "0.") + d.digits + "e" + std::to_string(d.exponent);
    return parseNumber(s).value_or(value);
}

std::string numberToText(double value) {
    const Decimal d = toDecimal(value);
    if (d.digits.empty()) return "0";
    const int digits = static_cast<int>(d.digits.size());
    std::string out = d.negative ? "-" : "";
    if (d.exponent > 20 || d.exponent < -8 || (d.exponent < -3 && digits - d.exponent > 20)) {
        out += d.digits[0];
        if (digits > 1) out += "." + d.digits.substr(1);
        const int e = d.exponent - 1;
        out += e < 0 ? "E-" : "E+";
        if (std::abs(e) < 10) out += '0';
        return out + std::to_string(std::abs(e));
    }
    if (d.exponent <= 0) {
        out += "0.";
        out.append(static_cast<std::size_t>(-d.exponent), '0');
        return out + d.digits;
    }
    if (d.exponent >= digits) {
        out += d.digits;
        out.append(static_cast<std::size_t>(d.exponent - digits), '0');
        return out;
    }
    const auto point = static_cast<std::size_t>(d.exponent);
    return out + d.digits.substr(0, point) + "." + d.digits.substr(point);
}

// --- Encodings ---------------------------------------------------------------------

namespace {

/// Unknown code pages are read as windows-1252, the most common one.
const char16_t* charactersOf(int codepage) noexcept {
    if (codepage == 367) codepage = 1252;     // ASCII
    if (codepage == 32768) codepage = 10000;  // two numbers of the old xls format
    const char16_t* characters = codepageCharacters(codepage);
    return characters ? characters : codepageCharacters(1252);
}

}  // namespace

std::string decode(std::string_view bytes, int codepage) {
    if (codepage == 65001 || codepage == 0) return std::string(bytes);
    if (codepage == 1200 || codepage == 1201) {
        std::u16string wide;
        wide.reserve(bytes.size() / 2);
        for (std::size_t i = 0; i + 1 < bytes.size(); i += 2) {
            const auto a = static_cast<unsigned char>(bytes[i]);
            const auto b = static_cast<unsigned char>(bytes[i + 1]);
            wide += static_cast<char16_t>(codepage == 1200 ? a | (b << 8) : b | (a << 8));
        }
        return fromUtf16(wide);
    }
    std::string out;
    out.reserve(bytes.size() + bytes.size() / 8);
    const char16_t* characters = charactersOf(codepage);
    for (char c : bytes) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x80) out += c;
        else appendUtf8(out, characters[byte - 0x80]);
    }
    return out;
}

std::string encode(std::string_view utf8, int codepage) {
    if (codepage == 65001 || codepage == 0) return std::string(utf8);
    if (codepage == 1200 || codepage == 1201) {
        std::string out;
        for (char16_t unit : toUtf16(utf8)) {
            const char low = static_cast<char>(unit & 0xFF);
            const char high = static_cast<char>(unit >> 8);
            out += codepage == 1200 ? low : high;
            out += codepage == 1200 ? high : low;
        }
        return out;
    }
    std::string out;
    out.reserve(utf8.size());
    const char16_t* characters = charactersOf(codepage);
    for (std::size_t i = 0; i < utf8.size();) {
        const char32_t cp = decodeUtf8(utf8, i);
        if (cp < 0x80) {
            out += static_cast<char>(cp);
            continue;
        }
        const char16_t* found = std::find(characters, characters + 128, cp);
        out += found == characters + 128 ? '?' : static_cast<char>(0x80 + (found - characters));
    }
    return out;
}

int codepageFromName(std::string_view name) {
    std::string key;
    for (char c : name) {
        if (c >= 'A' && c <= 'Z') key += static_cast<char>(c + 32);
        else if ((c >= 'a' && c <= 'z') || isDigit(c)) key += c;
    }
    if (key == "utf8" || key == "usascii" || key == "ascii") return 65001;
    if (key == "utf16" || key == "utf16le") return 1200;
    if (key == "utf16be") return 1201;
    if (key == "koi8r") return 20866;
    if (key == "koi8u") return 21866;
    if (key == "macintosh" || key == "macroman") return 10000;
    if (key == "tis620") return 874;
    if (key == "latin2") return 28592;
    if (key == "latin5") return 28599;
    if (key == "latin9") return 28605;
    if (key == "latin1") return 28591;
    // "windows-1252", "CP850", "IBM437", "ISO-8859-15"
    for (std::string_view prefix : {"windows", "cp", "ibm", "iso8859"}) {
        if (!startsWith(key, prefix)) continue;
        const auto number = parseInteger(std::string_view(key).substr(prefix.size()));
        if (!number || *number < 1 || *number > 30000) return 0;
        const int codepage = static_cast<int>(*number) + (prefix == "iso8859" ? 28590 : 0);
        return codepageCharacters(codepage) ? codepage : 0;
    }
    return 0;
}

std::string pathText(const std::filesystem::path& path) {
    const auto s = path.u8string();
    return std::string(s.begin(), s.end());
}

std::string base64(std::string_view bytes) {
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        std::uint32_t chunk = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << 16;
        if (i + 1 < bytes.size()) chunk |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i + 1])) << 8;
        if (i + 2 < bytes.size()) chunk |= static_cast<unsigned char>(bytes[i + 2]);
        out += kAlphabet[chunk >> 18];
        out += kAlphabet[(chunk >> 12) & 63];
        out += i + 1 < bytes.size() ? kAlphabet[(chunk >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? kAlphabet[chunk & 63] : '=';
    }
    return out;
}

std::string hex(std::uint32_t value, int width) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string out(static_cast<std::size_t>(width), '0');
    for (int i = width - 1; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kDigits[value & 15];
        value >>= 4;
    }
    return out;
}

}  // namespace sharpexcel::text
