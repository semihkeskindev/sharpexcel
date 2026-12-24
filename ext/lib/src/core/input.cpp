#include "core/input.hpp"

#include <algorithm>
#include <vector>

#include "locale/locale.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel::detail {

namespace {

/// Understood in every language; currencies written in letters ("kr", "zł") belong to a locale.
constexpr std::string_view kCurrencySymbols[] = {"$", "€", "£", "¥", "₺", "₽", "₹", "₩", "₪", "₴"};

struct PlainNumber {
    double value;
    int decimals;
    bool grouped;
    bool scientific;
};

/// Unsigned number written with the given separators. Thousands groups must have three digits.
std::optional<PlainNumber> parseGrouped(std::string_view s, const FormatOptions& options) {
    if (s.empty()) return std::nullopt;
    std::string plain;
    PlainNumber result{0, 0, false, false};
    std::size_t i = 0;
    int run = 0;  // digits read since the last separator
    bool point = false;
    while (i < s.size()) {
        const char c = s[i];
        if (text::isDigit(c)) {
            plain += c;
            ++run;
            if (point) ++result.decimals;
            ++i;
        } else if (!point && text::startsWith(s.substr(i), options.decimalSeparator)) {
            if (result.grouped && run != 3) return std::nullopt;
            plain += '.';
            point = true;
            i += options.decimalSeparator.size();
        } else if (!point && !options.thousandsSeparator.empty() &&
            text::startsWith(s.substr(i), options.thousandsSeparator)) {
            if (result.grouped ? run != 3 : (run < 1 || run > 3)) return std::nullopt;
            result.grouped = true;
            run = 0;
            i += options.thousandsSeparator.size();
        } else if ((c == 'e' || c == 'E') && !plain.empty()) {
            plain += s.substr(i);
            result.scientific = true;
            break;
        } else {
            return std::nullopt;
        }
    }
    if (result.grouped && !point && run != 3) return std::nullopt;
    const auto value = text::parseNumber(plain);
    if (!value) return std::nullopt;
    result.value = *value;
    return result;
}

std::string numericFormat(const PlainNumber& n) {
    std::string code = n.grouped ? "#,##0" : "0";
    if (n.decimals > 0) code += "." + std::string(static_cast<std::size_t>(std::min(n.decimals, 15)), '0');
    return code;
}

}  // namespace

std::optional<bool> parseBoolean(std::string_view text, std::string_view language) {
    if (text.empty() || text.size() > 24) return std::nullopt;
    if (text::iequals(text, "true")) return true;
    if (text::iequals(text, "false")) return false;
    if (text::startsWith(language, "en")) return std::nullopt;
    const Locale& locale = localeOrEnglish(language);
    const std::string key = localKey(text);
    for (bool value : {false, true}) {
        if (key == localKey(locale.booleans[value])) return value;
    }
    return std::nullopt;
}

std::optional<ParsedInput> parseInput(std::string_view input, const FormatOptions& options, bool dates) {
    std::string_view s = text::trim(input);
    if (s.empty() || s.size() > 100) return std::nullopt;

    // The most common case: a plain number.
    const bool pointDecimal = options.decimalSeparator == ".";
    if (pointDecimal) {
        if (const auto value = text::parseNumber(s)) {
            const bool scientific = s.find_first_of("eE") != std::string_view::npos;
            return ParsedInput{*value, scientific ? "0.00E+00" : ""};
        }
    }

    std::string_view body = s;
    bool negative = false;
    if (body.size() > 2 && body.front() == '(' && body.back() == ')') {
        negative = true;
        body = text::trim(body.substr(1, body.size() - 2));
    }
    std::string prefix, suffix;
    bool percent = false;
    const auto takeSign = [&] {
        if (!body.empty() && (body.front() == '-' || body.front() == '+')) {
            if (body.front() == '-') negative = !negative;
            body = text::trim(body.substr(1));
        }
    };
    takeSign();
    const auto takeCurrency = [&](std::string_view symbol) {
        if (symbol.empty() || !prefix.empty() || !suffix.empty()) return;
        if (text::startsWith(body, symbol)) {
            prefix = std::string(symbol);
            body = text::trim(body.substr(symbol.size()));
            takeSign();
        } else if (text::endsWith(body, symbol)) {
            suffix = std::string(symbol);
            body = text::trim(body.substr(0, body.size() - symbol.size()));
        }
    };
    takeCurrency(localeOrEnglish(options.language).currency);
    for (std::string_view symbol : kCurrencySymbols) takeCurrency(symbol);
    if (prefix.empty() && suffix.empty() && !body.empty() && (body.back() == '%' || body.front() == '%')) {
        percent = true;
        body = text::trim(body.back() == '%' ? body.substr(0, body.size() - 1) : body.substr(1));
    }
    if (const auto n = parseGrouped(body, options)) {
        ParsedInput result;
        result.value = negative ? -n->value : n->value;
        if (percent) {
            result.value /= 100;
            result.format = n->decimals > 0 ? "0.00%" : "0%";
        } else if (!prefix.empty()) {
            result.format = "\"" + prefix + "\"#,##0" + (n->decimals > 0 ? ".00" : "");
        } else if (!suffix.empty()) {
            result.format = std::string("#,##0") + (n->decimals > 0 ? ".00" : "") + "\\ \"" + suffix + "\"";
        } else if (n->scientific) {
            result.format = "0.00E+00";
        } else if (n->grouped) {
            result.format = numericFormat(*n);
        }
        return result;
    }
    if (!prefix.empty() || !suffix.empty() || percent) return std::nullopt;

    // "1 3/4"
    const std::size_t space = body.find(' ');
    const std::size_t slash = body.find('/');
    if (space != std::string_view::npos && slash != std::string_view::npos && slash > space) {
        const auto whole = text::parseInteger(body.substr(0, space));
        const auto top = text::parseInteger(text::trim(body.substr(space + 1, slash - space - 1)));
        const auto bottom = text::parseInteger(body.substr(slash + 1));
        if (whole && top && bottom && *bottom > 0 && *top >= 0 && *whole >= 0) {
            const double value = static_cast<double>(*whole) + static_cast<double>(*top) / static_cast<double>(*bottom);
            return ParsedInput{negative ? -value : value, *bottom < 10 ? "# ?/?" : "# ?\?/?\?"};
        }
    }

    if (dates && !negative) {
        const bool dayFirst = options.language != "en";
        if (const auto serial = Date::parse(s, dayFirst, options.date1904, options.language)) {
            std::string format;
            const bool hasTime = s.find(':') != std::string_view::npos;
            const bool hasDate = *serial >= 1 && s.find_first_of("-/. ,") != std::string_view::npos;
            if (hasDate) {
                bool named = false;
                for (char c : s)
                    named |= !text::isDigit(c) && std::string_view("-/.: T,Z").find(c) == std::string_view::npos;
                if (named) format = "d mmm yyyy";
                else if (s.find_first_not_of("0123456789") == 4) format = "yyyy-mm-dd";
                else if (s.find('/') != std::string_view::npos) format = dayFirst ? "dd/mm/yyyy" : "m/d/yyyy";
                else if (s.find('.') != std::string_view::npos) format = "dd.mm.yyyy";
                else format = "dd-mm-yyyy";
            }
            if (hasTime || format.empty()) {
                if (!format.empty()) format += ' ';
                format += std::count(s.begin(), s.end(), ':') > 1 ? "hh:mm:ss" : "hh:mm";
            }
            return ParsedInput{*serial, format};
        }
    }
    // "1.5" with a decimal comma: cannot be a thousands separator, so take it as a decimal.
    if (!pointDecimal) {
        if (const auto value = text::parseNumber(s)) return ParsedInput{*value, ""};
    }
    return std::nullopt;
}

bool looksLikeCode(std::string_view text) noexcept {
    // "01.02.2026" and "09:30" start with zero too; only those made up entirely of digits are identifiers.
    if (!std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; })) return false;
    return text.size() > 15 || (text.size() > 1 && text[0] == '0');
}

bool hasWildcard(std::string_view pattern) noexcept { return pattern.find_first_of("*?~") != std::string_view::npos; }

Wildcard::Wildcard(std::string_view pattern) {
    parts_.emplace_back();
    for (std::size_t i = 0; i < pattern.size();) {
        char32_t c = text::decodeUtf8(pattern, i);
        if (c == '~' && i < pattern.size() && (pattern[i] == '*' || pattern[i] == '?' || pattern[i] == '~')) {
            parts_.back() += text::decodeUtf8(pattern, i);
        } else if (c == '*') {
            parts_.emplace_back();
        } else {
            parts_.back() += c == '?' ? kAny : text::toLower(c);
        }
    }
}

std::u32string Wildcard::fold(std::string_view text) {
    std::u32string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) out += text::toLower(text::decodeUtf8(text, i));
    return out;
}

bool Wildcard::fits(const std::u32string& part, const std::u32string& text, std::size_t at) noexcept {
    for (std::size_t k = 0; k < part.size(); ++k) {
        if (part[k] != kAny && part[k] != text[at + k]) return false;
    }
    return true;
}

std::size_t Wildcard::locate(const std::u32string& part, const std::u32string& text, std::size_t from) {
    Poll poll;
    for (std::size_t at = from; at + part.size() <= text.size(); ++at) {
        poll(1 + part.size() / 16);
        if (fits(part, text, at)) return at;
    }
    return npos;
}

bool Wildcard::matches(std::string_view value) const {
    const std::u32string text = fold(value);
    const std::u32string& first = parts_.front();
    const std::u32string& last = parts_.back();
    if (parts_.size() == 1) return first.size() == text.size() && fits(first, text, 0);
    // The first and last parts are fixed in place; the ones in between take the first position where they are
    // found, in order.
    if (text.size() < first.size() + last.size() || !fits(first, text, 0) ||
        !fits(last, text, text.size() - last.size()))
        return false;
    std::size_t at = first.size();
    for (std::size_t i = 1; i + 1 < parts_.size(); ++i) {
        at = locate(parts_[i], text, at);
        if (at == npos) return false;
        at += parts_[i].size();
    }
    return at <= text.size() - last.size();
}

std::size_t Wildcard::search(std::string_view value, std::size_t from) const {
    const std::u32string text = fold(value);
    if (from > text.size()) return npos;
    const std::size_t start = locate(parts_.front(), text, from);
    std::size_t at = start;
    for (std::size_t i = 1; i < parts_.size() && at != npos; ++i) {
        // If the remaining parts are not found from here, they will not be found further to the right either.
        at = locate(parts_[i], text, at + parts_[i - 1].size());
    }
    return at == npos ? npos : start;
}

}  // namespace sharpexcel::detail
