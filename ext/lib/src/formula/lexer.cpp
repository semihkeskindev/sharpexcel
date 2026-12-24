#include "formula/lexer.hpp"

#include <algorithm>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::formula {

namespace {

bool isLetter(char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool isHigh(char c) noexcept { return static_cast<unsigned char>(c) >= 0x80; }
bool isSpace(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

bool isIdentifierStart(char c) noexcept {
    return isLetter(c) || isHigh(c) || c == '_' || c == '\\' || c == '$';
}
bool isIdentifierPart(char c) noexcept {
    return isIdentifierStart(c) || text::isDigit(c) || c == '.' || c == '?';
}

class Lexer {
public:
    explicit Lexer(std::string_view s) : s_(s) {}

    std::vector<Token> run() {
        if (!s_.empty() && s_[0] == '=') ++i_;
        while (i_ < s_.size()) step();
        return std::move(tokens_);
    }

private:
    [[noreturn]] void fail(const std::string& message) const {
        throw CalculationException("Formula error at position " + std::to_string(i_ + 1) + ": " + message +
                                   " in '" + std::string(s_.substr(0, 200)) + "'");
    }

    char at(std::size_t i) const noexcept { return i < s_.size() ? s_[i] : '\0'; }

    std::size_t identifierEnd(std::size_t from) const noexcept {
        while (from < s_.size() && isIdentifierPart(s_[from])) ++from;
        return from;
    }

    Token& push(TokenType type, std::size_t begin, std::size_t end) {
        Token token;
        token.type = type;
        token.begin = begin;
        token.end = end;
        tokens_.push_back(std::move(token));
        i_ = end;
        return tokens_.back();
    }

    void step() {
        const char c = s_[i_];
        if (isSpace(c)) return space();
        if (c == '"') return stringLiteral();
        if (text::isDigit(c) || (c == '.' && text::isDigit(at(i_ + 1)))) {
            if (rowRange(i_, {})) return;
            return number();
        }
        if (c == '#') return error(i_);
        if (isIdentifierStart(c) || c == '\'' || c == '[') return identifier();
        switch (c) {
            case '(': push(TokenType::OpenParen, i_, i_ + 1); return;
            case ')': push(TokenType::CloseParen, i_, i_ + 1); return;
            case '{': push(TokenType::OpenBrace, i_, i_ + 1); return;
            case '}': push(TokenType::CloseBrace, i_, i_ + 1); return;
            case ',': push(TokenType::Comma, i_, i_ + 1); return;
            case ';': push(TokenType::Semicolon, i_, i_ + 1); return;
            case '@': ++i_; return;  // implicit intersection sign; already the default behavior
            case '<':
                if (at(i_ + 1) == '=' || at(i_ + 1) == '>') return operatorToken(2);
                return operatorToken(1);
            case '>': return operatorToken(at(i_ + 1) == '=' ? 2 : 1);
            case '+': case '-': case '*': case '/': case '^': case '&': case '=': case '%': case ':':
                return operatorToken(1);
            default: fail(std::string("unexpected character '") + c + "'");
        }
    }

    void operatorToken(std::size_t length) {
        const std::size_t begin = i_;
        push(TokenType::Operator, begin, begin + length).text = std::string(s_.substr(begin, length));
    }

    /// A space between two references is the intersection operator; other spaces are insignificant.
    void space() {
        const std::size_t begin = i_;
        while (i_ < s_.size() && isSpace(s_[i_])) ++i_;
        if (tokens_.empty()) return;
        const TokenType previous = tokens_.back().type;
        const bool afterReference = previous == TokenType::Reference || previous == TokenType::Name ||
                                    previous == TokenType::CloseParen;
        const char next = at(i_);
        if (afterReference && next != '\0' && (isIdentifierStart(next) || next == '\'' || next == '('))
            push(TokenType::Intersection, begin, i_);
    }

    void stringLiteral() {
        const std::size_t begin = i_;
        std::string value;
        std::size_t i = i_ + 1;
        while (true) {
            const std::size_t quote = s_.find('"', i);
            if (quote == std::string_view::npos) fail("unterminated string");
            value += s_.substr(i, quote - i);
            if (at(quote + 1) != '"') {
                push(TokenType::String, begin, quote + 1).text = std::move(value);
                return;
            }
            value += '"';
            i = quote + 2;
        }
    }

    void number() {
        const std::size_t begin = i_;
        std::size_t i = i_;
        while (text::isDigit(at(i))) ++i;
        if (at(i) == '.') {
            ++i;
            while (text::isDigit(at(i))) ++i;
        }
        if (at(i) == 'e' || at(i) == 'E') {
            std::size_t e = i + 1;
            if (at(e) == '+' || at(e) == '-') ++e;
            if (text::isDigit(at(e))) {
                while (text::isDigit(at(e))) ++e;
                i = e;
            }
        }
        const auto value = text::parseNumber(s_.substr(begin, i - begin));
        if (!value || isIdentifierPart(at(i))) fail("invalid number");
        push(TokenType::Number, begin, i).number = *value;
    }

    void error(std::size_t begin) {
        static constexpr std::string_view kKnown[] = {"#NULL!", "#DIV/0!", "#VALUE!", "#REF!", "#NAME?",
                                                      "#NUM!", "#N/A"};
        for (std::string_view name : kKnown) {
            if (!text::iequals(s_.substr(i_, name.size()), name)) continue;
            std::size_t end = i_ + name.size();
            const ErrorCode code = *parseErrorText(name);
            // Reference to a deleted sheet: #REF!A1
            if (code == ErrorCode::Ref && isIdentifierStart(at(end))) {
                end = identifierEnd(end);
                if (at(end) == ':') end = identifierEnd(end + 1);
            }
            push(TokenType::Error, begin, end).error = code;
            return;
        }
        // newer errors such as #SPILL!, #CALC!, #GETTING_DATA
        std::size_t end = i_ + 1;
        while (isLetter(at(end)) || at(end) == '_' || at(end) == '/') ++end;
        if (at(end) == '!' || at(end) == '?') ++end;
        if (end == i_ + 1) fail("unexpected '#'");
        push(TokenType::Error, begin, end).error = ErrorCode::NA;
    }

    /// "2:5" or "$2:$5"
    bool rowRange(std::size_t begin, Reference reference) {
        std::size_t i = i_;
        CellRef parts[2];
        for (int k = 0; k < 2; ++k) {
            const std::size_t start = i;
            if (at(i) == '$') ++i;
            const std::size_t digits = i;
            while (text::isDigit(at(i))) ++i;
            if (i == digits || i - digits > 7) return false;
            if (!parseCellRef(s_.substr(start, i - start), parts[k])) return false;
            if (k == 0) {
                if (at(i) != ':') return false;
                ++i;
            }
        }
        if (isIdentifierPart(at(i))) return false;
        reference.isRange = true;
        reference.first = parts[0];
        reference.last = parts[1];
        push(TokenType::Reference, begin, i).reference = std::move(reference);
        return true;
    }

    /// Reads the prefix 'Sheet Name'! or [1]Sheet!; i_ ends up after the exclamation mark.
    bool sheetPrefix(Reference& reference) {
        std::string name;
        std::size_t i = i_;
        if (at(i) == '\'') {
            ++i;
            while (true) {
                const std::size_t quote = s_.find('\'', i);
                if (quote == std::string_view::npos) fail("unterminated sheet name");
                name += s_.substr(i, quote - i);
                i = quote + 1;
                if (at(i) != '\'') break;
                name += '\'';
                ++i;
            }
            if (at(i) != '!') fail("expected '!' after sheet name");
        } else if (at(i) == '[') {
            const std::size_t close = s_.find(']', i);
            if (close == std::string_view::npos) fail("unterminated '['");
            const std::size_t end = identifierEnd(close + 1);
            if (at(end) != '!') return false;
            name = std::string(s_.substr(i, end - i));
            i = end;
        } else {
            std::size_t end = identifierEnd(i);
            if (at(end) == ':') {
                const std::size_t second = identifierEnd(end + 1);
                if (at(second) == '!' && second > end + 1) end = second;
            }
            if (at(end) != '!' || end == i) return false;
            name = std::string(s_.substr(i, end - i));
            i = end;
        }
        if (name.find('[') != std::string::npos) reference.external = true;
        const std::size_t colon = reference.external ? std::string::npos : name.find(':');
        if (colon != std::string::npos) {
            reference.lastSheet = name.substr(colon + 1);
            name.resize(colon);
        }
        reference.sheet = std::move(name);
        i_ = i + 1;
        return true;
    }

    void identifier() {
        const std::size_t begin = i_;
        Reference reference;
        const bool hasSheet = sheetPrefix(reference);
        if (hasSheet && at(i_) == '#') return error(begin);
        if ((text::isDigit(at(i_)) || at(i_) == '$') && rowRange(begin, reference)) return;

        const std::size_t end = identifierEnd(i_);
        if (end == i_) {
            if (at(i_) == '[') return structured(begin, i_);
            fail("expected a reference");
        }
        const std::string_view word = s_.substr(i_, end - i_);
        if (at(end) == '(' && !hasSheet) {
            push(TokenType::Function, begin, end).text = std::string(word);
            return;
        }
        if (at(end) == '[') return structured(begin, end);

        CellRef cell;
        if (parseCellRef(word, cell) && cell.column != 0) {
            CellRef second;
            std::size_t secondEnd = end;
            if (at(end) == ':') {
                secondEnd = identifierEnd(end + 1);
                const std::string_view other = s_.substr(end + 1, secondEnd - end - 1);
                const bool matches = parseCellRef(other, second) && second.column != 0 &&
                                     (second.row == 0) == (cell.row == 0) && at(secondEnd) != '(' &&
                                     at(secondEnd) != '!';
                if (!matches) secondEnd = end;
            }
            if (secondEnd > end || cell.row != 0) {
                reference.first = cell;
                reference.last = secondEnd > end ? second : cell;
                reference.isRange = secondEnd > end;
                if (at(secondEnd) == '#') {
                    push(TokenType::Unsupported, begin, secondEnd + 1).text =
                        std::string(s_.substr(begin, secondEnd + 1 - begin));
                    return;
                }
                push(TokenType::Reference, begin, secondEnd).reference = std::move(reference);
                return;
            }
        }
        if (word.find('$') != std::string_view::npos) fail("invalid reference '" + std::string(word) + "'");
        Token& token = push(TokenType::Name, begin, end);
        token.text = std::string(word);
        token.reference = std::move(reference);
    }

    /// Table1[[#Data],[Amount]] — skipped by balancing the square brackets.
    void structured(std::size_t begin, std::size_t bracket) {
        int depth = 0;
        std::size_t i = bracket;
        while (i < s_.size()) {
            if (s_[i] == '\'') {
                i += 2;
                continue;
            }
            if (s_[i] == '[') ++depth;
            if (s_[i] == ']' && --depth == 0) {
                push(TokenType::Unsupported, begin, i + 1).text = std::string(s_.substr(begin, i + 1 - begin));
                return;
            }
            ++i;
        }
        fail("unterminated '['");
    }

    std::string_view s_;
    std::size_t i_ = 0;
    std::vector<Token> tokens_;
};

}  // namespace

bool parseCellRef(std::string_view text, CellRef& out) noexcept {
    CellRef ref;
    std::size_t i = 0;
    const auto more = [&] { return i < text.size(); };
    bool dollar = false;
    if (more() && text[i] == '$') dollar = true, ++i;
    const std::size_t letters = i;
    while (more() && isLetter(text[i])) {
        ref.column = ref.column * 26 + static_cast<std::uint32_t>((text[i] & ~0x20) - 'A' + 1);
        if (ref.column > kMaxColumn) return false;
        ++i;
    }
    if (i > letters) {
        ref.absoluteColumn = dollar;
        dollar = false;
        if (more() && text[i] == '$') dollar = true, ++i;
    }
    const std::size_t digits = i;
    while (more() && text::isDigit(text[i])) {
        ref.row = ref.row * 10 + static_cast<std::uint32_t>(text[i] - '0');
        if (ref.row > kMaxRow) return false;
        ++i;
    }
    if (i != text.size()) return false;
    if (i > digits) {
        if (ref.row == 0) return false;
        ref.absoluteRow = dollar;
    } else if (dollar || ref.column == 0) {
        return false;
    }
    out = ref;
    return true;
}

std::string cellRefToString(const CellRef& ref) {
    std::string out;
    if (ref.column != 0) {
        if (ref.absoluteColumn) out += '$';
        out += columnLetter(ref.column);
    }
    if (ref.row != 0) {
        if (ref.absoluteRow) out += '$';
        out += std::to_string(ref.row);
    }
    return out;
}

CellRange Reference::range() const {
    if (first.row == 0) return CellRange(first.column, 1, last.column, kMaxRow);
    if (first.column == 0) return CellRange(1, first.row, kMaxColumn, last.row);
    return CellRange(first.column, first.row, last.column, last.row);
}

std::string Reference::toString() const {
    std::string out;
    if (!sheet.empty()) {
        if (!lastSheet.empty()) {
            const std::string a = quoteSheetName(sheet);
            const std::string b = quoteSheetName(lastSheet);
            const bool quoted = a.front() == '\'' || b.front() == '\'';
            if (quoted) {
                out = "'" + text::replaceAll(sheet, "'", "''") + ":" + text::replaceAll(lastSheet, "'", "''") + "'";
            } else {
                out = sheet + ":" + lastSheet;
            }
        } else {
            out = quoteSheetName(sheet);
        }
        out += '!';
    }
    out += cellRefToString(first);
    if (isRange) out += ":" + cellRefToString(last);
    return out;
}

std::vector<Token> tokenize(std::string_view formula) { return Lexer(formula).run(); }

}  // namespace sharpexcel::formula
