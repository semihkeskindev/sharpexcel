#include "io/ooxml.hpp"

#include "util/text.hpp"

namespace sharpexcel::ooxml {

namespace {

int hexValue(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/// Returns the code point if s has the pattern _xHHHH_ at position at; -1 otherwise.
int escapeAt(std::string_view s, std::size_t at) noexcept {
    if (at + 7 > s.size() || s[at] != '_' || s[at + 1] != 'x' || s[at + 6] != '_') return -1;
    int value = 0;
    for (std::size_t k = 2; k < 6; ++k) {
        const int digit = hexValue(s[at + k]);
        if (digit < 0) return -1;
        value = value * 16 + digit;
    }
    return value;
}

}  // namespace

std::string escapeText(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x20 && c != '\n' && c != '\t') {
            out += "_x" + text::hex(c, 4) + "_";
        } else {
            // Keep text in which the user really typed "_x000D_" as it is.
            if (c == '_' && escapeAt(s, i) >= 0) out += "_x005F";
            out += s[i];
        }
    }
    return out;
}

std::string unescapeText(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const int code = s[i] == '_' ? escapeAt(s, i) : -1;
        if (code >= 0) {
            text::appendUtf8(out, static_cast<char32_t>(code));
            i += 7;
        } else {
            out += s[i++];
        }
    }
    return out;
}

std::string refText(const CellRange& range) {
    return range.isSingleCell() ? range.first.toString() : range.first.toString() + ":" + range.last.toString();
}

std::string refText(const std::vector<CellRange>& ranges) {
    std::string out;
    for (const CellRange& r : ranges) out += (out.empty() ? "" : " ") + refText(r);
    return out;
}

std::string ruleFormula(const ConditionalRule& rule, CellAddress first) {
    using Type = ConditionalRule::Type;
    const std::string cell = first.toString();
    const std::string quoted = "\"" + text::replaceAll(rule.text, "\"", "\"\"") + "\"";
    switch (rule.type) {
        case Type::ContainsText: return "NOT(ISERROR(SEARCH(" + quoted + "," + cell + ")))";
        case Type::NotContainsText: return "ISERROR(SEARCH(" + quoted + "," + cell + "))";
        case Type::BeginsWith: return "LEFT(" + cell + ",LEN(" + quoted + "))=" + quoted;
        case Type::EndsWith: return "RIGHT(" + cell + ",LEN(" + quoted + "))=" + quoted;
        case Type::ContainsBlanks: return "LEN(TRIM(" + cell + "))=0";
        case Type::NotContainsBlanks: return "LEN(TRIM(" + cell + "))>0";
        case Type::ContainsErrors: return "ISERROR(" + cell + ")";
        case Type::NotContainsErrors: return "NOT(ISERROR(" + cell + "))";
        default: return "";
    }
}

}  // namespace sharpexcel::ooxml
