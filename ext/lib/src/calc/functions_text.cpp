// Text functions. Positions and lengths are in characters, not bytes.
#include <algorithm>
#include <cmath>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "core/input.hpp"
#include "sharpexcel/number_format.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

namespace {

std::u32string wide(const Call& c, std::size_t i) { return text::toUtf32(c.text(i)); }

std::string narrow(std::u32string_view s) { return text::fromUtf32(s); }

std::size_t count(const Call& c, std::size_t i, int fallback) {
    const int n = c.given(i) ? c.integer(i) : fallback;
    if (n < 0) fail(ErrorCode::Value);
    return static_cast<std::size_t>(n);
}

std::size_t startPosition(const Call& c, std::size_t i, int fallback) {
    const int n = c.given(i) ? c.integer(i) : fallback;
    if (n < 1) fail(ErrorCode::Value);
    return static_cast<std::size_t>(n) - 1;
}

Value left(Call& c) { return narrow(std::u32string_view(wide(c, 0)).substr(0, count(c, 1, 1))); }

Value right(Call& c) {
    const std::u32string s = wide(c, 0);
    const std::size_t n = std::min(count(c, 1, 1), s.size());
    return narrow(std::u32string_view(s).substr(s.size() - n));
}

Value middle(Call& c) {
    const std::u32string s = wide(c, 0);
    const std::size_t from = startPosition(c, 1, 1), n = count(c, 2, 0);
    return from >= s.size() ? std::string() : narrow(std::u32string_view(s).substr(from, n));
}

Value lengthOf(Call& c) { return text::length(c.text(0)); }

Value find(Call& c) {
    const std::u32string needle = wide(c, 0), s = wide(c, 1);
    const std::size_t from = startPosition(c, 2, 1);
    if (from > s.size()) return ErrorCode::Value;
    const std::size_t at = s.find(needle, from);
    return at == std::u32string::npos ? Value(ErrorCode::Value) : Value(at + 1);
}

/// Case-insensitive; * and ? are wildcards.
Value search(Call& c) {
    const std::string needle = c.text(0), s = c.text(1);
    const std::size_t from = startPosition(c, 2, 1);
    if (from > text::length(s)) return ErrorCode::Value;
    if (needle.empty()) return from + 1;
    const std::size_t at = detail::Wildcard(needle).search(s, from);
    return at == detail::Wildcard::npos ? Value(ErrorCode::Value) : Value(at + 1);
}

/// Gives up as soon as the joined parts exceed the limit instead of collecting the whole result in memory
/// first.
class Joiner {
public:
    void add(std::string_view piece) {
        out_ += piece;
        if (out_.size() > kMaxText && (out_.size() > 4 * kMaxText || isTooLong(out_))) fail(ErrorCode::Value);
    }
    std::string take() { return std::move(out_); }

private:
    std::string out_;
};

std::string substituted(const std::string& s, const std::string& from, const std::string& to) {
    Joiner out;
    std::size_t copied = 0;
    for (std::size_t at = s.find(from); at != std::string::npos; at = s.find(from, copied)) {
        out.add(std::string_view(s).substr(copied, at - copied));
        out.add(to);
        copied = at + from.size();
    }
    out.add(std::string_view(s).substr(copied));
    return out.take();
}

Value replace(Call& c) {
    std::u32string s = wide(c, 0);
    const std::size_t from = std::min(startPosition(c, 1, 1), s.size());
    s.replace(from, std::min(count(c, 2, 0), s.size() - from), wide(c, 3));
    return narrow(s);
}

std::string grouped(double v, int decimals, bool commas) {
    std::string code = commas ? "#,##0" : "0";
    if (decimals > 0) code += "." + std::string(static_cast<std::size_t>(decimals), '0');
    return NumberFormat::toText(v, code);
}

/// TEXTBEFORE / TEXTAFTER
Value around(Call& c, bool before) {
    const std::u32string s = wide(c, 0);
    const int instance = c.integer(2, 1);
    const bool ignoreCase = c.integer(3, 0) != 0, matchEnd = c.integer(4, 0) != 0;
    if (instance == 0) return ErrorCode::Value;
    const auto fold = [&](std::u32string v) {
        if (ignoreCase) std::transform(v.begin(), v.end(), v.begin(), text::toLower);
        return v;
    };
    std::vector<std::u32string> delimiters;  // whichever of an array such as {"a";"b"} comes first
    const Array given = c.array(1);
    for (const Value& v : given.items) {
        if (v.isError()) return v;
        std::u32string d = text::toUtf32(toText(v));
        if (d.empty()) return before == (instance > 0) ? std::string() : narrow(s);
        delimiters.push_back(fold(std::move(d)));
    }
    const std::u32string haystack = fold(s);
    std::vector<std::size_t> next(delimiters.size(), 0);
    std::vector<std::pair<std::size_t, std::size_t>> found;  // position and length of the delimiter
    detail::Poll poll;
    for (std::size_t from = 0;;) {
        std::size_t at = std::u32string::npos, length = 0;
        for (std::size_t i = 0; i < delimiters.size(); ++i) {
            poll(8);
            // The next position of each delimiter is kept, so the text is not scanned again for every
            // delimiter.
            if (next[i] != std::u32string::npos && (next[i] < from || from == 0))
                next[i] = haystack.find(delimiters[i], from);
            if (next[i] < at || (next[i] == at && at != std::u32string::npos && delimiters[i].size() > length)) {
                at = next[i];
                length = delimiters[i].size();
            }
        }
        if (at == std::u32string::npos) break;
        found.emplace_back(at, length);
        from = at + length;
    }
    const auto wanted = static_cast<std::size_t>(std::abs(instance));
    if (wanted <= found.size()) {
        const auto [at, length] = instance > 0 ? found[wanted - 1] : found[found.size() - wanted];
        return narrow(before ? s.substr(0, at) : s.substr(at + length));
    }
    if (matchEnd && wanted == found.size() + 1) return (instance > 0) == before ? narrow(s) : std::string();
    return c.has(5) ? c.scalar(5) : Value(ErrorCode::NA);
}

}  // namespace

std::vector<FunctionInfo> textFunctions() {
    return {
        {"CHAR", 1, 1, "V",
            [](Call& c) -> Value {
                const int code = c.integer(0);
                if (code < 1 || code > 255) return ErrorCode::Value;
                return text::decode(std::string(1, static_cast<char>(code)), 1252);
            }},
        {"CODE", 1, 1, "V",
            [](Call& c) -> Value {
                const std::string s = c.text(0);
                if (s.empty()) return ErrorCode::Value;
                std::size_t end = 0;
                text::decodeUtf8(s, end);
                return static_cast<int>(static_cast<unsigned char>(text::encode(s.substr(0, end), 1252)[0]));
            }},
        {"UNICHAR", 1, 1, "V",
            [](Call& c) -> Value {
                const int code = c.integer(0);
                if (code < 1 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return ErrorCode::Value;
                std::string s;
                text::appendUtf8(s, static_cast<char32_t>(code));
                return s;
            }},
        {"UNICODE", 1, 1, "V",
            [](Call& c) -> Value {
                const std::u32string s = wide(c, 0);
                return s.empty() ? Value(ErrorCode::Value) : Value(static_cast<double>(s[0]));
            }},
        {"CLEAN", 1, 1, "V",
            [](Call& c) -> Value {
                std::string s = c.text(0);
                s.erase(std::remove_if(s.begin(), s.end(), [](char ch) { return static_cast<unsigned char>(ch) < 32; }),
                    s.end());
                return s;
            }},
        {"TRIM", 1, 1, "V",
            [](Call& c) -> Value {
                std::string out;
                for (char ch : c.text(0)) {
                    if (ch != ' ' || (!out.empty() && out.back() != ' ')) out += ch;
                }
                if (!out.empty() && out.back() == ' ') out.pop_back();
                return out;
            }},
        {"CONCATENATE", 1, -1, "V",
            [](Call& c) -> Value {
                Joiner out;
                for (std::size_t i = 0; i < c.size(); ++i) out.add(c.text(i));
                return out.take();
            }},
        {"CONCAT", 1, -1, "R",
            [](Call& c) -> Value {
                Joiner out;
                for (std::size_t i = 0; i < c.size(); ++i) {
                    if (c.has(i)) c.forEach(i, [&](const Value& v, bool) { out.add(toText(v)); });
                }
                return out.take();
            }},
        {"TEXTJOIN", 3, -1, "VVR",
            [](Call& c) -> Value {
                const std::string separator = c.text(0);
                const bool skipEmpty = c.boolean(1);
                Joiner out;
                bool first = true;
                for (std::size_t i = 2; i < c.size(); ++i) {
                    for (const Value& v : c.array(i).items) {
                        const std::string s = toText(v);
                        if (s.empty() && skipEmpty) continue;
                        if (!first) out.add(separator);
                        out.add(s);
                        first = false;
                    }
                }
                return out.take();
            }},
        {"DOLLAR", 1, 2, "V",
            [](Call& c) -> Value {
                const int decimals = c.given(1) ? c.integer(1) : 2;
                if (decimals > 127) return ErrorCode::Value;
                const double v = text::roundDecimal(c.number(0), decimals);
                const std::string s = "$" + grouped(std::fabs(v), decimals, true);
                return v < 0 ? "(" + s + ")" : s;
            }},
        {"FIXED", 1, 3, "V",
            [](Call& c) -> Value {
                const int decimals = c.given(1) ? c.integer(1) : 2;
                if (decimals > 127) return ErrorCode::Value;
                return grouped(text::roundDecimal(c.number(0), decimals), decimals, !c.boolean(2, false));
            }},
        {"EXACT", 2, 2, "V", [](Call& c) -> Value { return c.text(0) == c.text(1); }},
        {"FIND", 2, 3, "V", find},
        {"FINDB", 2, 3, "V", find},
        {"SEARCH", 2, 3, "V", search},
        {"SEARCHB", 2, 3, "V", search},
        {"LEFT", 1, 2, "V", left},
        {"LEFTB", 1, 2, "V", left},
        {"RIGHT", 1, 2, "V", right},
        {"RIGHTB", 1, 2, "V", right},
        {"MID", 3, 3, "V", middle},
        {"MIDB", 3, 3, "V", middle},
        {"LEN", 1, 1, "V", lengthOf},
        {"LENB", 1, 1, "V", lengthOf},
        {"LOWER", 1, 1, "V", [](Call& c) -> Value { return text::lower(c.text(0)); }},
        {"UPPER", 1, 1, "V", [](Call& c) -> Value { return text::upper(c.text(0)); }},
        {"PROPER", 1, 1, "V", [](Call& c) -> Value { return text::proper(c.text(0)); }},
        {"REPLACE", 4, 4, "V", replace},
        {"REPLACEB", 4, 4, "V", replace},
        {"SUBSTITUTE", 3, 4, "V",
            [](Call& c) -> Value {
                const std::string s = c.text(0), from = c.text(1), to = c.text(2);
                if (from.empty()) return s;
                if (!c.given(3)) return substituted(s, from, to);
                int instance = c.integer(3);
                if (instance < 1) return ErrorCode::Value;
                std::size_t at = s.find(from);
                while (at != std::string::npos && --instance > 0) at = s.find(from, at + from.size());
                if (at == std::string::npos) return s;
                return s.substr(0, at) + to + s.substr(at + from.size());
            }},
        {"REPT", 2, 2, "V",
            [](Call& c) -> Value {
                const std::string s = c.text(0);
                const std::size_t n = count(c, 1, 0);
                if (s.empty()) return s;
                if (n > kMaxText / text::length(s)) return ErrorCode::Value;
                std::string out;
                for (std::size_t i = 0; i < n; ++i) out += s;
                return out;
            }},
        {"T", 1, 1, "R",
            [](Call& c) -> Value {
                const Value v = c.scalar(0);
                return v.isString() || v.isError() ? v : Value("");
            }},
        {"TEXT", 2, 2, "V",
            [](Call& c) -> Value {
                Value v = c.scalar(0);
                if (v.isString()) {
                    static const FormatOptions kDefaults;
                    if (const auto parsed = detail::parseInput(v.string(), kDefaults)) v = parsed->value;
                }
                if (v.isEmpty()) v = 0;
                const std::string code = c.text(1);
                if (code.empty()) return "";
                const std::string out =
                    NumberFormat::format(toCellValue(v), code, c.context.engine.workbook().getFormatOptions()).text;
                return text::startsWith(out, "########") ? Value(ErrorCode::Value) : Value(out);
            }},
        {"VALUE", 1, 1, "V",
            [](Call& c) -> Value {
                const Value v = c.scalar(0);
                if (v.isBoolean()) return ErrorCode::Value;
                if (v.isString()) {
                    // The workbook's locale goes first: "1.234,5" is one thousand two hundred thirty-four and a
                    // half in German.
                    if (const auto parsed =
                            detail::parseInput(v.string(), c.context.engine.workbook().getFormatOptions()))
                        return parsed->value;
                }
                return toNumber(v);
            }},
        {"NUMBERVALUE", 1, 3, "V",
            [](Call& c) -> Value {
                const std::string point = c.text(1, "."), group = c.text(2, ",");
                if (point.empty() || (c.has(2) && group.empty())) return ErrorCode::Value;
                std::string s;
                for (char ch : c.text(0)) {
                    if (static_cast<unsigned char>(ch) > ' ') s += ch;
                }
                double scale = 1;
                while (!s.empty() && s.back() == '%') {
                    s.pop_back();
                    scale /= 100;
                }
                if (s.empty()) return 0;
                const std::size_t at = s.find(point[0]);
                std::string whole = text::replaceAll(s.substr(0, at), group.substr(0, 1), "");
                if (at != std::string::npos) whole += "." + s.substr(at + 1);
                const auto n = text::parseNumber(whole);
                return n ? Value(*n * scale) : Value(ErrorCode::Value);
            }},
        {"TEXTBEFORE", 2, 6, "VRV", [](Call& c) -> Value { return around(c, true); }},
        {"TEXTAFTER", 2, 6, "VRV", [](Call& c) -> Value { return around(c, false); }},
    };
}

}  // namespace sharpexcel::calc
