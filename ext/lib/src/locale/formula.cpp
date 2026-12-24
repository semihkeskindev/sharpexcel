// Formulas in the notation of an Excel in another language ↔ the English notation stored in files.
#include <array>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>

#include "formula/lexer.hpp"
#include "locale/locale.hpp"
#include "sharpexcel/calculation.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

/// Both directions of a function table.
struct FunctionNames {
    std::unordered_map<std::string_view, std::string_view> local;  ///< "SUM" → "SUMME"
    std::unordered_map<std::string, std::string_view> english;     ///< localKey("SUMME") → "SUM"
};

const FunctionNames& functionNames(const detail::Locale& locale) {
    static std::mutex mutex;
    static std::unordered_map<const detail::Locale*, FunctionNames> tables;
    const std::lock_guard<std::mutex> lock(mutex);
    if (const auto it = tables.find(&locale); it != tables.end()) return it->second;
    FunctionNames names;
    for (std::string_view line : text::split(locale.functions, '\n')) {
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) continue;
        names.local.emplace(line.substr(0, equals), line.substr(equals + 1));
        names.english.emplace(detail::localKey(line.substr(equals + 1)), line.substr(0, equals));
    }
    return tables.emplace(&locale, std::move(names)).first->second;
}

const detail::Locale& localeOf(std::string_view language) {
    if (const detail::Locale* locale = detail::findLocale(language)) return *locale;
    throw Exception("Unknown locale: '" + std::string(language.substr(0, 40)) + "'");
}

bool isWordStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '$' ||
        static_cast<unsigned char>(c) >= 0x80;
}

/// Reads a formula from left to right and writes it in English.
class Reader {
public:
    Reader(std::string_view source, const detail::Locale& locale)
        : s_(source), locale_(locale), names_(functionNames(locale)), decimalComma_(locale.decimalSeparator == ",") {}

    std::string read() {
        while (i_ < s_.size()) {
            const char c = s_[i_];
            if (c == '"' || c == '\'') quoted(c);
            else if (c == '#') error();
            else if (text::isDigit(c) || startsWithDecimalComma()) number();
            else if (isWordStart(c)) word();
            else separator(c);
        }
        return std::move(out_);
    }

private:
    /// Text and quoted sheet names pass through unchanged; a doubled quote is an escape.
    void quoted(char quote) {
        std::size_t end = i_ + 1;
        while (end < s_.size() && (s_[end] != quote || (end + 1 < s_.size() && s_[end + 1] == quote)))
            end += s_[end] == quote ? 2 : 1;
        end = end < s_.size() ? end + 1 : s_.size();
        out_ += s_.substr(i_, end - i_);
        i_ = end;
    }

    void error() {
        for (std::size_t code = 0; code < std::size(locale_.errors); ++code) {
            if (!text::startsWith(s_.substr(i_), locale_.errors[code])) continue;
            out_ += errorText(static_cast<ErrorCode>(code));
            i_ += locale_.errors[code].size();
            return;
        }
        out_ += s_[i_++];
    }

    bool startsWithDecimalComma() const {
        return decimalComma_ && s_[i_] == ',' && i_ + 1 < s_.size() && text::isDigit(s_[i_ + 1]) &&
            (i_ == 0 || !text::isDigit(s_[i_ - 1]));
    }

    void digits() {
        while (i_ < s_.size() && text::isDigit(s_[i_])) out_ += s_[i_++];
    }

    void number() {
        digits();
        const char decimal = decimalComma_ ? ',' : '.';
        if (i_ + 1 < s_.size() && s_[i_] == decimal && text::isDigit(s_[i_ + 1])) {
            out_ += '.';
            ++i_;
            digits();
        }
        if (i_ + 1 < s_.size() && (s_[i_] == 'E' || s_[i_] == 'e') &&
            (text::isDigit(s_[i_ + 1]) || s_[i_ + 1] == '+' || s_[i_ + 1] == '-')) {
            out_ += s_[i_++];
            out_ += s_[i_++];
            digits();
        }
    }

    void word() {
        const bool dotSeparates = braces_ > 0 && locale_.arraySeparators[0] == '.';
        std::size_t end = i_;
        while (end < s_.size() &&
            (isWordStart(s_[end]) || text::isDigit(s_[end]) || (s_[end] == '.' && !dotSeparates)))
            ++end;
        const std::string_view word = s_.substr(i_, end - i_);
        i_ = end;
        const char next = end < s_.size() ? s_[end] : '\0';
        const auto it = next == '!' ? names_.english.end() : names_.english.find(detail::localKey(word));
        const std::string_view english = it == names_.english.end() ? word : it->second;
        // A name without parentheses may be a defined name, so apart from booleans only calls are translated.
        out_ += next == '(' || english == "TRUE" || english == "FALSE" ? english : word;
    }

    void separator(char c) {
        ++i_;
        if (c == '{') {
            ++braces_;
            // In Russian the columns are separated by semicolons and the rows by colons: {1;2:3;4}
            semicolonColumns_ = locale_.arraySeparators[0] == ';';
        }
        if (c == '}') --braces_;
        if (braces_ == 0) {
            out_ += c == locale_.argumentSeparator() ? ',' : c;
        } else if (c == '\\' || c == locale_.arraySeparators[0]) {
            out_ += ',';
        } else if (semicolonColumns_ && c == ':') {
            out_ += ';';
        } else {
            out_ += c;
        }
    }

    std::string_view s_;
    const detail::Locale& locale_;
    const FunctionNames& names_;
    const bool decimalComma_;
    std::size_t i_ = 0;
    int braces_ = 0;
    bool semicolonColumns_ = false;
    std::string out_;
};

}  // namespace

std::string Calculation::translateToEnglish(std::string_view formula, std::string_view locale) {
    return Reader(formula, localeOf(locale)).read();
}

std::string Calculation::translateToLocale(std::string_view source, std::string_view language) {
    using Type = formula::TokenType;
    const detail::Locale& locale = localeOf(language);
    const FunctionNames& names = functionNames(locale);
    std::string out;
    std::size_t copied = 0;
    int braces = 0;
    for (const formula::Token& token : formula::tokenize(source)) {
        std::string replacement;
        switch (token.type) {
            case Type::Number:
                replacement = text::replaceAll(
                    std::string(source.substr(token.begin, token.end - token.begin)), ".", locale.decimalSeparator);
                break;
            case Type::Name:
                if (!text::iequals(token.text, "TRUE") && !text::iequals(token.text, "FALSE")) continue;
                replacement = std::string(locale.booleans[text::iequals(token.text, "TRUE")]);
                break;
            case Type::Function: {
                const auto it = names.local.find(text::asciiUpper(token.text));
                if (it == names.local.end()) continue;
                replacement = std::string(it->second);
                break;
            }
            case Type::Error: replacement = std::string(locale.errors[static_cast<std::size_t>(token.error)]); break;
            case Type::OpenBrace: ++braces; continue;
            case Type::CloseBrace: --braces; continue;
            case Type::Comma: replacement = braces > 0 ? locale.arraySeparators[0] : locale.argumentSeparator(); break;
            case Type::Semicolon:
                if (braces == 0) continue;
                replacement = locale.arraySeparators[1];
                break;
            default: continue;
        }
        out += source.substr(copied, token.begin - copied);
        out += replacement;
        copied = token.end;
    }
    return out += source.substr(copied);
}

std::vector<std::string> Calculation::getLocales() {
    std::vector<std::string> codes;
    for (const detail::Locale* locale : detail::allLocales()) codes.emplace_back(locale->code);
    return codes;
}

}  // namespace sharpexcel
