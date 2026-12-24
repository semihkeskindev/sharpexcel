#include "sharpexcel/number_format.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <vector>

#include "core/format_code.hpp"
#include "core/palette.hpp"
#include "locale/locale.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel {

FormatOptions FormatOptions::forLanguage(std::string_view language) {
    const detail::Locale& locale = detail::localeOrEnglish(language);
    FormatOptions options;
    options.language = std::string(locale.code);
    options.decimalSeparator = std::string(locale.decimalSeparator);
    options.thousandsSeparator = std::string(locale.thousandsSeparator);
    return options;
}

namespace format {

namespace {

std::vector<std::string_view> splitSections(std::string_view code) {
    std::vector<std::string_view> sections;
    std::size_t start = 0;
    bool quoted = false;
    bool bracket = false;
    for (std::size_t i = 0; i < code.size(); ++i) {
        const char c = code[i];
        if (quoted) {
            if (c == '"') quoted = false;
        } else if (c == '"') {
            quoted = true;
        } else if (c == '\\' || c == '_' || c == '*') {
            ++i;
        } else if (c == '[') {
            bracket = true;
        } else if (c == ']') {
            bracket = false;
        } else if (c == ';' && !bracket) {
            sections.push_back(code.substr(start, i - start));
            start = i + 1;
        }
    }
    sections.push_back(code.substr(start));
    return sections;
}

void parseBracket(std::string_view body, Section& section, std::vector<Token>& out) {
    if (body.empty()) return;
    if (body[0] == '$') {
        // [$€-407]: currency symbol and language code
        const std::size_t dash = body.size() > 1 && body[1] == '-' ? 1 : body.rfind('-');
        const std::string_view symbol =
            body.substr(1, dash == std::string_view::npos ? std::string_view::npos : dash - 1);
        if (!symbol.empty()) out.push_back({T::Literal, std::string(symbol)});
        if (dash != std::string_view::npos) {
            const std::string code(body.substr(dash + 1));
            char* end = nullptr;
            const unsigned long lcid = std::strtoul(code.c_str(), &end, 16);
            const detail::Locale* locale = nullptr;
            if (*end == '\0' && !code.empty()) locale = detail::localeOfLcid(static_cast<unsigned>(lcid & 0xFFFF));
            if (locale) section.language = std::string(locale->code);
        }
        if (dash == 1 && body.find('-', 2) != std::string_view::npos) {  // [$-de-DE]
            if (const detail::Locale* locale = detail::findLocale(body.substr(2, body.find(',') - 2)))
                section.language = std::string(locale->code);
        }
        return;
    }
    if (body[0] == '<' || body[0] == '>' || body[0] == '=') {
        std::size_t n = 1;
        if (body.size() > 1 && (body[1] == '=' || body[1] == '>')) n = 2;
        if (const auto limit = text::parseNumber(text::trim(body.substr(n)))) {
            section.condition = std::string(body.substr(0, n));
            section.limit = *limit;
        }
        return;
    }
    const char first = static_cast<char>(body[0] | 0x20);
    if (first == 'h' || first == 'm' || first == 's') {
        const bool uniform = std::all_of(body.begin(), body.end(), [&](char c) { return (c | 0x20) == first; });
        if (uniform) {
            const T type = first == 'h' ? T::ElapsedHour : first == 'm' ? T::ElapsedMinute : T::ElapsedSecond;
            out.push_back({type, "", static_cast<int>(body.size())});
            return;
        }
    }
    struct Named {
        std::string_view name;
        std::uint32_t argb;
    };
    static constexpr Named kColors[] = {{"black", 0xFF000000}, {"blue", 0xFF0000FF}, {"cyan", 0xFF00FFFF},
        {"green", 0xFF00FF00}, {"magenta", 0xFFFF00FF}, {"red", 0xFFFF0000}, {"white", 0xFFFFFFFF},
        {"yellow", 0xFFFFFF00}};
    for (const Named& named : kColors) {
        if (text::iequals(body, named.name)) section.color = Color::argb(named.argb);
    }
    if (body.size() > 5 && text::iequals(body.substr(0, 5), "color")) {
        const auto index = text::parseInteger(text::trim(body.substr(5)));
        if (index && *index >= 1 && *index <= 56)
            section.color = Color::argb(detail::kIndexedColors[static_cast<std::size_t>(*index) + 7]);
    }
}

Section parseSection(std::string_view s) {
    Section section;
    std::vector<Token>& tokens = section.tokens;
    bool date = false;
    const auto literal = [&](std::string_view text) {
        if (!tokens.empty() && tokens.back().type == T::Literal) tokens.back().text += text;
        else tokens.push_back({T::Literal, std::string(text)});
    };
    const auto characterAt = [&](std::size_t i) {
        std::size_t next = i;
        text::decodeUtf8(s, next);
        return s.substr(i, next - i);
    };

    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c;
        if (c == '"') {
            const std::size_t end = std::min(s.find('"', i + 1), s.size());
            literal(s.substr(i + 1, end - i - 1));
            i = end + 1;
        } else if (c == '\\' || c == '_' || c == '*') {
            if (i + 1 >= s.size()) break;
            const std::string_view next = characterAt(i + 1);
            if (c == '\\') literal(next);
            if (c == '_') literal(" ");  // a space as wide as the next character
            i += 1 + next.size();
        } else if (c == '[') {
            const std::size_t end = s.find(']', i);
            if (end == std::string_view::npos) {
                literal("[");
                ++i;
                continue;
            }
            const std::size_t before = tokens.size();
            parseBracket(s.substr(i + 1, end - i - 1), section, tokens);
            if (tokens.size() > before && tokens.back().type != T::Literal) date = true;
            i = end + 1;
        } else if (s.size() - i >= 7 && text::iequals(s.substr(i, 7), "general")) {
            tokens.push_back({T::General, ""});
            i += 7;
        } else if (c == '0' || c == '#' || c == '?') {
            tokens.push_back({c == '0' ? T::Zero : c == '#' ? T::Hash : T::Question, ""});
            ++i;
        } else if (c == '.') {
            tokens.push_back({T::Point, ""});
            ++i;
        } else if (c == ',') {
            tokens.push_back({T::Group, ""});
            ++i;
        } else if (c == '%') {
            ++section.percent;
            literal("%");
            ++i;
        } else if (lower == 'e' && i + 1 < s.size() && (s[i + 1] == '+' || s[i + 1] == '-')) {
            tokens.push_back({T::Exponent, std::string(s.substr(i, 2))});
            i += 2;
        } else if (c == '/') {
            tokens.push_back({T::Slash, ""});
            ++i;
        } else if (c == '@') {
            tokens.push_back({T::TextPlaceholder, ""});
            ++i;
        } else if (s.size() - i >= 5 && text::iequals(s.substr(i, 5), "am/pm")) {
            tokens.push_back({T::AmPm, std::string(s.substr(i, 5))});
            section.twelveHour = date = true;
            i += 5;
        } else if (s.size() - i >= 3 && text::iequals(s.substr(i, 3), "a/p")) {
            tokens.push_back({T::AmPm, std::string(s.substr(i, 3))});
            section.twelveHour = date = true;
            i += 3;
        } else if (lower == 'y' || lower == 'm' || lower == 'd' || lower == 'h' || lower == 's' || lower == 'e' ||
            lower == 'b') {
            std::size_t end = i;
            while (end < s.size() && (s[end] | 0x20) == lower) ++end;
            const int count = static_cast<int>(end - i);
            const T type = lower == 'm' ? T::Month
                : lower == 'd'          ? T::Day
                : lower == 'h'          ? T::Hour
                : lower == 's'          ? T::Second
                                        : T::Year;
            tokens.push_back({type, lower == 'b' ? "b" : "", lower == 'e' ? 4 : count});
            date = true;
            i = end;
        } else {
            const std::string_view character = characterAt(i);
            literal(character);
            i += character.size();
        }
    }

    const auto toLiteral = [](Token& t, const char* text) { t = {T::Literal, text}; };

    if (date) {
        section.kind = Kind::Date;
        // An "m" after the hours or before the seconds means minutes, not months.
        std::vector<std::size_t> parts;
        for (std::size_t i = 0; i < tokens.size(); ++i) {
            if (tokens[i].type >= T::Year && tokens[i].type != T::AmPm) parts.push_back(i);
        }
        for (std::size_t k = 0; k < parts.size(); ++k) {
            Token& t = tokens[parts[k]];
            if (t.type != T::Month || t.count > 2) continue;
            const T previous = k > 0 ? tokens[parts[k - 1]].type : T::Literal;
            const T next = k + 1 < parts.size() ? tokens[parts[k + 1]].type : T::Literal;
            if (previous == T::Hour || previous == T::ElapsedHour || next == T::Second || next == T::ElapsedSecond)
                t.type = T::Minute;
        }
        // ".000" is the fraction of the seconds; other number signs count as plain text.
        T lastPart = T::Literal;
        for (std::size_t i = 0; i < tokens.size(); ++i) {
            Token& t = tokens[i];
            if (t.type == T::Point) {
                std::size_t zeros = 0;
                while (i + 1 + zeros < tokens.size() && tokens[i + 1 + zeros].type == T::Zero) ++zeros;
                if (zeros > 0 && (lastPart == T::Second || lastPart == T::ElapsedSecond)) {
                    t = {T::Fraction, "", static_cast<int>(zeros)};
                    tokens.erase(tokens.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                        tokens.begin() + static_cast<std::ptrdiff_t>(i + 1 + zeros));
                } else {
                    toLiteral(t, ".");
                }
            } else if (t.type == T::Group) {
                toLiteral(t, ",");
            } else if (t.type == T::Slash) {
                toLiteral(t, "/");
            } else if (t.type == T::Zero) {
                toLiteral(t, "0");
            } else if (t.type == T::Hash || t.type == T::Question || t.type == T::Exponent) {
                toLiteral(t, "");
            } else if (t.type >= T::Year) {
                lastPart = t.type;
            }
        }
        return section;
    }

    std::ptrdiff_t firstDigit = -1, lastDigit = -1, slash = -1, exponent = -1;
    bool hasGeneral = false, hasText = false;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const auto at = static_cast<std::ptrdiff_t>(i);
        if (isDigitToken(tokens[i].type)) {
            if (firstDigit < 0) firstDigit = at;
            lastDigit = at;
        }
        if (tokens[i].type == T::Slash && slash < 0) slash = at;
        if (tokens[i].type == T::Exponent && exponent < 0) exponent = at;
        hasGeneral |= tokens[i].type == T::General;
        hasText |= tokens[i].type == T::TextPlaceholder;
    }
    if (hasGeneral) section.kind = Kind::General;
    else if (hasText) section.kind = Kind::Text;
    else if (firstDigit < 0) section.kind = Kind::Literal;
    else if (exponent > firstDigit && exponent < lastDigit) section.kind = Kind::Scientific;
    else if (slash > firstDigit) section.kind = Kind::Fraction;
    else section.kind = Kind::Number;

    // Comma: a thousands separator between digits, division by a thousand after the last digit.
    std::ptrdiff_t integerEnd = lastDigit;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (tokens[i].type == T::Point) {
            integerEnd = -1;
            for (std::size_t k = 0; k < i; ++k) {
                if (isDigitToken(tokens[k].type)) integerEnd = static_cast<std::ptrdiff_t>(k);
            }
            break;
        }
    }
    std::vector<Token> kept;
    bool pointSeen = false;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        Token& t = tokens[i];
        const auto at = static_cast<std::ptrdiff_t>(i);
        if (t.type == T::Group) {
            if (firstDigit >= 0 && at > firstDigit && at < integerEnd) {
                section.grouping = true;
            } else if (firstDigit >= 0 && i > 0 &&
                (isDigitToken(tokens[i - 1].type) || tokens[i - 1].type == T::Group) &&
                (at > lastDigit || at == integerEnd + 1 || (at > integerEnd && !pointSeen))) {
                ++section.thousandScale;
            } else {
                kept.push_back({T::Literal, ","});
            }
            continue;
        }
        if (t.type == T::Point) {
            if (pointSeen || firstDigit < 0) {
                kept.push_back({T::Literal, "."});
                continue;
            }
            pointSeen = true;
        }
        if (t.type == T::Slash && section.kind != Kind::Fraction) {
            kept.push_back({T::Literal, "/"});
            continue;
        }
        if (t.type == T::Exponent && section.kind != Kind::Scientific) {
            kept.push_back({T::Literal, t.text});
            continue;
        }
        kept.push_back(std::move(t));
    }
    tokens = std::move(kept);
    return section;
}

}  // namespace

std::shared_ptr<const Format> parseFormat(std::string_view code) {
    thread_local std::unordered_map<std::string, std::shared_ptr<const Format>, detail::TextHash> cache;
    const std::string key(code);
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    auto format = std::make_shared<Format>();
    for (std::string_view part : splitSections(code)) format->sections.push_back(parseSection(part));
    // Keep the cache from growing with codes that come from files in a long-running process (such as PHP-FPM).
    if (cache.size() >= 512) cache.clear();
    if (key.size() <= 1024) cache.emplace(key, format);
    return format;
}

FractionParts fractionParts(const Section& section) {
    constexpr std::size_t kMaxDigits = 9;
    const std::vector<Token>& tokens = section.tokens;
    FractionParts parts;
    while (parts.slash < tokens.size() && tokens[parts.slash].type != T::Slash) ++parts.slash;
    // Numerator: the unbroken run of digits right before the fraction bar.
    parts.numerator = parts.slash;
    while (parts.numerator > 0 && isDigitToken(tokens[parts.numerator - 1].type)) --parts.numerator;
    for (std::size_t i = 0; i < parts.numerator; ++i) parts.hasInteger |= isDigitToken(tokens[i].type);
    // Denominator: either digit placeholders or a fixed number, as in "# ?/8".
    parts.end = parts.slash + 1;
    while (parts.end < tokens.size() && isDigitToken(tokens[parts.end].type)) ++parts.slots, ++parts.end;
    if (parts.slots > 0 || parts.end >= tokens.size() || tokens[parts.end].type != T::Literal) return parts;
    const std::string& literal = tokens[parts.end].text;
    std::size_t n = 0;
    while (n < std::min(literal.size(), kMaxDigits) && text::isDigit(literal[n])) ++n;
    if (n == 0) return parts;
    parts.fixed = literal.substr(0, n);
    parts.rest = literal.substr(n);
    ++parts.end;
    // "?/100": the zeros were parsed as placeholders.
    while (parts.end < tokens.size() && tokens[parts.end].type == T::Zero && parts.rest.empty() &&
        parts.fixed.size() < kMaxDigits) {
        parts.fixed += '0';
        ++parts.end;
    }
    return parts;
}

}  // namespace format

namespace NumberFormat {

using namespace format;

namespace {

// --- Numbers -------------------------------------------------------------------------

struct Digits {
    std::string integer;   ///< empty for zero
    std::string fraction;  ///< exactly the requested number of digits
};

Digits splitDigits(text::Decimal d, int decimals) {
    text::roundDigits(d, d.exponent + decimals);
    Digits out;
    const auto digitAt = [&](int i) {
        return i >= 0 && i < static_cast<int>(d.digits.size()) ? d.digits[static_cast<std::size_t>(i)] : '0';
    };
    if (d.digits.empty()) d.exponent = 0;
    for (int i = 0; i < d.exponent; ++i) out.integer += digitAt(i);
    for (int i = 0; i < decimals; ++i) out.fraction += digitAt(d.exponent + i);
    return out;
}

/// (string) $number in PHP: integers in full, fractions with 14 significant digits, exponents as in "1.0E-5".
std::string phpText(double value) {
    if (std::floor(value) == value && std::fabs(value) < 1e18) {
        char buffer[32];
        std::snprintf(buffer, sizeof buffer, "%.0f", value);
        return buffer;
    }
    const text::Decimal d = text::toDecimal(value, 14);
    std::string out = d.negative ? "-" : "";
    const int magnitude = d.exponent - 1;
    if (magnitude >= -4 && magnitude < 14) {
        const Digits digits = splitDigits(d, std::max(0, static_cast<int>(d.digits.size()) - d.exponent));
        out += digits.integer.empty() ? "0" : digits.integer;
        return digits.fraction.empty() ? out : out + "." + digits.fraction;
    }
    out += d.digits[0];
    out += "." + (d.digits.size() > 1 ? d.digits.substr(1) : "0") + (magnitude < 0 ? "E-" : "E+");
    return out + std::to_string(std::abs(magnitude));
}

std::string generalText(double value, const FormatOptions& options) {
    if (value == 0) return "0";
    if (options.phpStyle) return phpText(value);
    text::Decimal d = text::toDecimal(value, 15);
    std::string out = d.negative ? "-" : "";
    // What a narrow cell shows: at most 11 characters, scientific notation if it does not fit.
    text::Decimal rounded = d;
    const int magnitude = d.exponent - 1;
    if (magnitude >= -5 && magnitude < 11) {
        const int decimals = magnitude >= 10 ? 0 : 9 - std::max(magnitude, 0);
        text::roundDigits(rounded, d.exponent + decimals);
        if (!rounded.digits.empty() && rounded.exponent <= 11 && rounded.exponent > -4) {
            const Digits digits = splitDigits(rounded, decimals);
            std::string fraction = digits.fraction;
            while (!fraction.empty() && fraction.back() == '0') fraction.pop_back();
            out += digits.integer.empty() ? "0" : digits.integer;
            if (!fraction.empty()) out += options.decimalSeparator + fraction;
            return out;
        }
    }
    rounded = d;
    text::roundDigits(rounded, 6);
    out += rounded.digits[0];
    if (rounded.digits.size() > 1) out += options.decimalSeparator + rounded.digits.substr(1);
    const int e = rounded.exponent - 1;
    out += e < 0 ? "E-" : "E+";
    if (std::abs(e) < 10) out += '0';
    return out + std::to_string(std::abs(e));
}

/// Places the digits into the placeholders, aligned to the right.
void placeInteger(const std::vector<Token>& tokens, std::size_t from, std::size_t to, const std::string& digits,
    bool grouping, const FormatOptions& options, std::string& out) {
    int slots = 0;
    for (std::size_t i = from; i < to; ++i) slots += isDigitToken(tokens[i].type) ? 1 : 0;
    const int length = static_cast<int>(digits.size());
    int remaining = std::max(slots, length);  // number of positions to write
    int next = 0;
    const auto emit = [&](char c) {
        out += c;
        --remaining;
        if (grouping && remaining > 0 && remaining % 3 == 0 && c != ' ') out += options.thousandsSeparator;
    };
    bool first = true;
    for (std::size_t i = from; i < to; ++i) {
        const Token& t = tokens[i];
        if (!isDigitToken(t.type)) {
            if (t.type == T::Literal) out += t.text;
            continue;
        }
        if (first) {
            while (length - next > slots) emit(digits[static_cast<std::size_t>(next++)]);
            first = false;
        }
        if (remaining > length - next) {  // no digit at this position
            if (t.type == T::Zero) emit('0');
            else if (t.type == T::Question) emit(' ');
            else --remaining;
        } else {
            emit(digits[static_cast<std::size_t>(next++)]);
        }
    }
    if (first) {
        while (next < length) emit(digits[static_cast<std::size_t>(next++)]);
    }
}

void placeFraction(
    const std::vector<Token>& tokens, std::size_t from, std::size_t to, const std::string& digits, std::string& out) {
    std::size_t significant = digits.size();
    while (significant > 0 && digits[significant - 1] == '0') --significant;
    std::size_t k = 0;
    for (std::size_t i = from; i < to; ++i) {
        const Token& t = tokens[i];
        if (t.type == T::Literal) out += t.text;
        if (!isDigitToken(t.type)) continue;
        if (k < significant || t.type == T::Zero) out += digits[k];
        else if (t.type == T::Question) out += ' ';
        ++k;
    }
}

std::size_t findToken(const std::vector<Token>& tokens, T type, std::size_t from, std::size_t to) {
    for (std::size_t i = from; i < to; ++i) {
        if (tokens[i].type == type) return i;
    }
    return to;
}

int countDigits(const std::vector<Token>& tokens, std::size_t from, std::size_t to) {
    int n = 0;
    for (std::size_t i = from; i < to; ++i) n += isDigitToken(tokens[i].type) ? 1 : 0;
    return n;
}

std::string numberText(const Section& section, double value, const FormatOptions& options) {
    const std::vector<Token>& tokens = section.tokens;
    text::Decimal d = text::toDecimal(value);
    d.exponent += 2 * section.percent - 3 * section.thousandScale;
    const std::size_t point = findToken(tokens, T::Point, 0, tokens.size());
    const Digits digits = splitDigits(d, countDigits(tokens, point, tokens.size()));
    std::string out;
    placeInteger(tokens, 0, point, digits.integer, section.grouping, options, out);
    if (point < tokens.size()) {
        out += options.decimalSeparator;
        placeFraction(tokens, point + 1, tokens.size(), digits.fraction, out);
    }
    return out;
}

std::string scientificText(const Section& section, double value, const FormatOptions& options) {
    const std::vector<Token>& tokens = section.tokens;
    const std::size_t exponentAt = findToken(tokens, T::Exponent, 0, tokens.size());
    const std::size_t point = findToken(tokens, T::Point, 0, exponentAt);
    const int integerDigits = std::max(1, countDigits(tokens, 0, point));
    const int decimals = point < exponentAt ? countDigits(tokens, point, exponentAt) : 0;
    text::Decimal d = text::toDecimal(value);
    int exponent = 0;
    if (!d.digits.empty()) {
        const auto stepFor = [&](int magnitude) {
            // "##0.0E+0" keeps the exponent a multiple of 3; "0.0E+0" always leaves a single digit.
            if (integerDigits == 1) return magnitude;
            return static_cast<int>(std::floor(static_cast<double>(magnitude) / integerDigits)) * integerDigits;
        };
        exponent = stepFor(d.exponent - 1);
        text::Decimal rounded = d;
        text::roundDigits(rounded, d.exponent - exponent + decimals);
        if (rounded.exponent > d.exponent) exponent = stepFor(rounded.exponent - 1);
        d.exponent -= exponent;
    }
    const Digits digits = splitDigits(d, decimals);
    std::string out;
    placeInteger(tokens, 0, point, digits.integer, false, options, out);
    if (point < exponentAt) {
        out += options.decimalSeparator;
        placeFraction(tokens, point + 1, exponentAt, digits.fraction, out);
    }
    out += tokens[exponentAt].text[0];
    if (exponent < 0) out += '-';
    else if (tokens[exponentAt].text[1] == '+') out += '+';
    placeInteger(tokens, exponentAt + 1, tokens.size(), std::to_string(std::abs(exponent)), false, options, out);
    return out;
}

std::string fractionText(const Section& section, double value) {
    const std::vector<Token>& tokens = section.tokens;
    const FractionParts parts = fractionParts(section);
    const bool hasInteger = parts.hasInteger;
    const int slots = parts.slots;
    const auto fixed = static_cast<double>(text::parseInteger(parts.fixed).value_or(0));

    double whole = hasInteger ? std::floor(value) : 0;
    const double rest = value - whole;
    // Whole numbers; without an integer part the numerator can be larger than any integer type.
    double bestN = 0, bestD = 1;
    if (fixed > 0) {
        bestD = fixed;
        bestN = std::round(rest * fixed);
    } else {
        // The last convergent of the continued fraction whose denominator fits the placeholders (as Excel
        // does).
        const double limit = std::pow(10, std::clamp(slots, 1, 7));
        double p0 = 0, q0 = 1, p1 = 1, q1 = 0, x = rest;
        for (int step = 0; step < 32; ++step) {
            const double a = std::floor(x);
            const double p2 = a * p1 + p0, q2 = a * q1 + q0;
            if (q2 >= limit) break;
            p0 = p1, q0 = q1, p1 = p2, q1 = q2;
            if (x - a < 5e-8) break;
            x = 1 / (x - a);
        }
        bestN = p1;
        bestD = q1;
        if (bestD == 1 && bestN == 0 && rest * (limit - 1) >= 0.5) {
            bestN = 1;  // the nearest unit fraction for values such as 0.1 with "# ?/?"
            bestD = std::min(limit - 1, std::round(1 / rest));
        }
    }
    if (hasInteger && bestN == bestD) {
        whole += 1;
        bestN = 0;
    }

    std::string out;
    FormatOptions plain;
    placeInteger(
        tokens, 0, parts.numerator, whole == 0 ? "" : text::numberToString(whole), section.grouping, plain, out);
    const bool blank = hasInteger && bestN == 0;
    if (blank && whole == 0 && (out.empty() || out.find_first_not_of(' ') == std::string::npos)) out = "0" + out;
    const std::string numerator = blank ? "" : text::numberToString(bestN);
    const std::string denominator = blank ? "" : fixed > 0 ? parts.fixed : text::numberToString(bestD);
    const auto width = static_cast<int>(parts.slash - parts.numerator);
    for (int i = static_cast<int>(numerator.size()); i < width; ++i) {
        const T type = tokens[parts.numerator + static_cast<std::size_t>(i) - numerator.size()].type;
        out += blank || type == T::Question ? " " : type == T::Zero ? "0" : "";
    }
    out += numerator;
    out += blank ? " " : "/";
    const auto missing =
        std::max(0, (fixed > 0 ? static_cast<int>(parts.fixed.size()) : slots) - static_cast<int>(denominator.size()));
    const bool zeros = !blank && slots > 0 && tokens[parts.slash + 1].type == T::Zero;
    if (zeros) out.append(static_cast<std::size_t>(missing), '0');
    out += denominator;
    if (!zeros) out.append(static_cast<std::size_t>(missing), ' ');
    out += parts.rest;
    for (std::size_t i = parts.end; i < tokens.size(); ++i) out += tokens[i].text;
    return out;
}

// --- Dates -------------------------------------------------------------------------------

std::string padded(long long value, int width) {
    std::string s = std::to_string(value);
    if (static_cast<int>(s.size()) < width) s.insert(0, static_cast<std::size_t>(width) - s.size(), '0');
    return s;
}

std::string dateText(const Section& section, double serial, const FormatOptions& options) {
    if (serial < 0 || serial >= 2958466) return "########";  // Excel does not show negative dates either
    const detail::Locale& names =
        detail::localeOrEnglish(section.language.empty() ? options.language : section.language);
    int subDigits = 0;
    bool hasSeconds = false;
    for (const Token& t : section.tokens) {
        if (t.type == T::Fraction) subDigits = std::max(subDigits, std::min(t.count, 3));
        if (t.type == T::Second || t.type == T::ElapsedSecond) hasSeconds = true;
    }
    // Round to the smallest unit shown; truncate if only hours/minutes are shown.
    const long long unit = subDigits == 0 ? 1000 : subDigits == 1 ? 100 : subDigits == 2 ? 10 : 1;
    long long ms = std::llround(serial * 86400000.0);
    ms = (ms + unit / 2) / unit * unit;
    if (!hasSeconds) ms = std::llround(serial * 86400.0) * 1000;
    const double rounded = static_cast<double>(ms) / 86400000.0;
    const DateTime t = Date::fromSerial(rounded, options.date1904);
    const long long totalSeconds = ms / 1000;
    const int second = static_cast<int>(totalSeconds % 60);
    const int day = Date::weekday(rounded, options.date1904) - 1;

    std::string out;
    for (const Token& token : section.tokens) {
        const int n = token.count;
        switch (token.type) {
            case T::Literal: out += token.text; break;
            case T::Year: {
                const int year = token.text == "b" ? t.year + 543 : t.year;
                out += n <= 2 ? padded(year % 100, 2) : padded(year, 4);
                break;
            }
            case T::Month: {
                const auto m = static_cast<std::size_t>(t.month - 1);
                if (n <= 2) {
                    out += padded(t.month, n);
                } else if (n == 3) {
                    out += names.shortMonths[m];
                } else if (n == 5) {
                    std::size_t end = 0;
                    text::decodeUtf8(names.months[m], end);
                    out += names.months[m].substr(0, end);
                } else {
                    out += names.months[m];
                }
                break;
            }
            case T::Day:
                if (n <= 2) out += padded(t.day, n);
                else out += n == 3 ? names.shortDays[day] : names.days[day];
                break;
            case T::Hour: {
                int hour = t.hour;
                if (section.twelveHour) hour = hour % 12 == 0 ? 12 : hour % 12;
                out += padded(hour, std::min(n, 2));
                break;
            }
            case T::Minute: out += padded(t.minute, std::min(n, 2)); break;
            case T::Second: out += padded(second, std::min(n, 2)); break;
            case T::Fraction: {
                std::string digits = padded(ms % 1000, 3).substr(0, static_cast<std::size_t>(std::min(n, 3)));
                digits.append(static_cast<std::size_t>(std::max(0, n - 3)), '0');
                out += options.decimalSeparator + digits;
                break;
            }
            case T::AmPm: {
                const bool pm = t.hour >= 12;
                const std::size_t half = token.text.find('/');
                out += pm ? token.text.substr(half + 1) : token.text.substr(0, half);
                break;
            }
            case T::ElapsedHour: out += padded(totalSeconds / 3600, n); break;
            case T::ElapsedMinute: out += padded(totalSeconds / 60, n); break;
            case T::ElapsedSecond: out += padded(totalSeconds, n); break;
            default: break;
        }
    }
    return out;
}

std::string renderNumber(const Section& section, double value, const FormatOptions& options) {
    switch (section.kind) {
        case Kind::Number: return numberText(section, value, options);
        case Kind::Scientific: return scientificText(section, value, options);
        case Kind::Fraction: return fractionText(section, value);
        case Kind::Date:  // see formatNumber
        case Kind::General:
        case Kind::Text:
        case Kind::Literal: break;
    }
    std::string out;
    for (const Token& t : section.tokens) {
        if (t.type == T::General || t.type == T::TextPlaceholder) out += generalText(value, options);
        else out += t.text;
    }
    return out;
}

Result formatNumber(double value, std::string_view code, const FormatOptions& options) {
    if (code.empty() || text::iequals(code, "General")) return {generalText(value, options), std::nullopt};
    const auto format = parseFormat(code);
    const std::vector<Section>& all = format->sections;
    // The last section, if it is for text only (@), is ignored for numbers.
    std::size_t count = std::min<std::size_t>(all.size(), 3);
    if (all[count - 1].kind == Kind::Text) --count;
    if (count == 0) return {generalText(value, options), std::nullopt};

    std::size_t index = 0;
    const bool conditional = !all[0].condition.empty() || (count > 1 && !all[1].condition.empty());
    if (conditional) {
        if (all[0].condition.empty() ? value > 0 : all[0].matches(value)) index = 0;
        else if (count == 1) return {generalText(value, options), std::nullopt};
        else if (all[1].condition.empty() ? count == 2 || value < 0 : all[1].matches(value)) index = 1;
        else if (count > 2) index = 2;
        else index = 1;
    } else if (value < 0 && count > 1) {
        index = 1;
    } else if (value == 0 && count > 2) {
        index = 2;
    }
    const Section& section = all[index];
    bool minus = value < 0;
    if (index == 1 && !conditional) minus = false;
    if (section.onlyNegative()) minus = false;
    if (index == 1 && conditional && section.condition.empty() && !all[0].condition.empty() &&
        all[0].condition[0] == '>' && all[0].limit >= 0 && count == 2)
        minus = minus && all[0].limit > 0;
    if (section.kind == Kind::Date) return {dateText(section, value, options), section.color};
    if (section.kind == Kind::General) minus = false;  // General writes the sign itself
    const double magnitude = section.kind == Kind::General && !(index == 1 && !conditional) ? value : std::fabs(value);
    return {(minus ? "-" : "") + renderNumber(section, magnitude, options), section.color};
}

}  // namespace

Result format(const CellValue& value, std::string_view code, const FormatOptions& options) {
    switch (value.type()) {
        case DataType::Number: return formatNumber(value.number(), code, options);
        case DataType::Formula: return format(CellValue(value.formula().cached), code, options);
        case DataType::String:
        case DataType::RichText: {
            const std::string text = value.toString();
            if (code.empty() || text::iequals(code, "General") || code == "@") return {text, std::nullopt};
            const auto parsed = parseFormat(code);
            const Section& last = parsed->sections.back();
            if (last.kind != Kind::Text && parsed->sections.size() < 4) return {text, std::nullopt};
            std::string out;
            for (const Token& t : last.tokens) out += t.type == T::TextPlaceholder ? text : t.text;
            return {out, last.color};
        }
        case DataType::Boolean:
            if (options.phpStyle) return {value.boolean() ? "1" : "", std::nullopt};
            return {std::string(detail::localeOrEnglish(options.language).booleans[value.boolean()]), std::nullopt};
        case DataType::Error:
            return {
                std::string(detail::localeOrEnglish(options.language).errors[static_cast<std::size_t>(value.error())]),
                std::nullopt};
        case DataType::Null: break;
    }
    return {value.toString(), std::nullopt};
}

std::string toText(double value, std::string_view code, const FormatOptions& options) {
    return formatNumber(value, code, options).text;
}

bool isDate(std::string_view code) {
    if (code.empty() || text::iequals(code, "General")) return false;
    return parseFormat(code)->sections.front().kind == Kind::Date;
}

namespace {

struct Builtin {
    int id;
    const char* code;
};
constexpr Builtin kBuiltins[] = {{0, "General"}, {1, "0"}, {2, "0.00"}, {3, "#,##0"}, {4, "#,##0.00"},
    {5, "\"$\"#,##0_);\\(\"$\"#,##0\\)"}, {6, "\"$\"#,##0_);[Red]\\(\"$\"#,##0\\)"},
    {7, "\"$\"#,##0.00_);\\(\"$\"#,##0.00\\)"}, {8, "\"$\"#,##0.00_);[Red]\\(\"$\"#,##0.00\\)"}, {9, "0%"},
    {10, "0.00%"}, {11, "0.00E+00"}, {12, "# ?/?"}, {13, "# ?\?/?\?"}, {14, "m/d/yyyy"}, {15, "d-mmm-yy"},
    {16, "d-mmm"}, {17, "mmm-yy"}, {18, "h:mm AM/PM"}, {19, "h:mm:ss AM/PM"}, {20, "h:mm"}, {21, "h:mm:ss"},
    {22, "m/d/yyyy h:mm"}, {37, "#,##0_);\\(#,##0\\)"}, {38, "#,##0_);[Red]\\(#,##0\\)"},
    {39, "#,##0.00_);\\(#,##0.00\\)"}, {40, "#,##0.00_);[Red]\\(#,##0.00\\)"},
    {41, "_(* #,##0_);_(* \\(#,##0\\);_(* \"-\"_);_(@_)"},
    {42, "_(\"$\"* #,##0_);_(\"$\"* \\(#,##0\\);_(\"$\"* \"-\"_);_(@_)"},
    {43, "_(* #,##0.00_);_(* \\(#,##0.00\\);_(* \"-\"??_);_(@_)"},
    {44, "_(\"$\"* #,##0.00_);_(\"$\"* \\(#,##0.00\\);_(\"$\"* \"-\"??_);_(@_)"}, {45, "mm:ss"}, {46, "[h]:mm:ss"},
    {47, "mm:ss.0"}, {48, "##0.0E+0"}, {49, "@"}};

}  // namespace

const char* builtinCode(int id) noexcept {
    for (const Builtin& b : kBuiltins) {
        if (b.id == id) return b.code;
    }
    return nullptr;
}

int builtinId(std::string_view code) noexcept {
    for (const Builtin& b : kBuiltins) {
        // 5-8 and 41-44 change with the currency of the viewer; writing an explicit code is safer.
        if ((b.id >= 5 && b.id <= 8) || (b.id >= 41 && b.id <= 44)) continue;
        if (code == b.code) return b.id;
    }
    return -1;
}

}  // namespace NumberFormat
}  // namespace sharpexcel
