#include "io/ods_formula.hpp"

#include <algorithm>
#include <iterator>
#include <utility>
#include <vector>

#include "formula/lexer.hpp"
#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::ods {

namespace {

/// Functions whose Excel and ODF names differ. FDIST in ODF is the new left-tailed F.DIST; Excel's old FDIST is
/// stored as LEGACY.FDIST.
constexpr std::pair<std::string_view, std::string_view> kRenamed[] = {{"SKEW.P", "SKEWP"}, {"FORMULATEXT", "FORMULA"},
    {"BINOM.DIST.RANGE", "B"}, {"F.DIST", "FDIST"}, {"F.INV", "FINV"}, {"CHISQ.DIST", "CHISQDIST"},
    {"CHISQ.INV", "CHISQINV"}, {"FDIST", "LEGACY.FDIST"}, {"FINV", "LEGACY.FINV"}, {"CHIDIST", "LEGACY.CHIDIST"},
    {"CHIINV", "LEGACY.CHIINV"}, {"CHITEST", "LEGACY.CHITEST"}, {"TDIST", "LEGACY.TDIST"},
    {"NORMSDIST", "LEGACY.NORMSDIST"}, {"NORMSINV", "LEGACY.NORMSINV"}};

std::string exportName(const std::string& name) {
    for (const auto& [excel, odf] : kRenamed) {
        if (name == excel) return std::string(odf);
    }
    static constexpr std::string_view kPrefixed[] = {"AGGREGATE", "CHOOSECOLS", "CHOOSEROWS", "CONCAT", "DROP",
        "EXPAND", "FILTER", "HSTACK", "IFS", "LET", "MAXIFS", "MINIFS", "RANDARRAY", "SEQUENCE", "SORT", "SORTBY",
        "SWITCH", "TAKE", "TEXTAFTER", "TEXTBEFORE", "TEXTJOIN", "TEXTSPLIT", "TOCOL", "TOROW", "UNIQUE", "VSTACK",
        "WRAPCOLS", "WRAPROWS", "XLOOKUP", "XMATCH"};
    const bool dotted = name.find('.') != std::string::npos && name != "ERROR.TYPE";
    if (dotted || std::binary_search(std::begin(kPrefixed), std::end(kPrefixed), std::string_view(name)))
        return "COM.MICROSOFT." + name;
    return name;
}

std::string importName(std::string name) {
    for (const auto& [excel, odf] : kRenamed) {
        if (name == odf) return std::string(excel);
    }
    for (std::string_view prefix : {"COM.MICROSOFT.", "ORG.OPENOFFICE.", "ORG.LIBREOFFICE.", "_xlfn."}) {
        if (text::startsWith(name, prefix)) name.erase(0, prefix.size());
    }
    return name;
}

std::string referenceText(const formula::Reference& r) {
    const auto sheet = [](const std::string& name) {
        if (name.empty()) return std::string();
        return "$'" + text::replaceAll(name, "'", "''") + "'";
    };
    const auto cell = [](const formula::CellRef& c, bool end) {
        formula::CellRef full = c;
        // Whole columns/rows are written with their limits in ODF.
        if (full.row == 0) full.row = end ? kMaxRow : 1, full.absoluteRow = true;
        if (full.column == 0) full.column = end ? kMaxColumn : 1, full.absoluteColumn = true;
        return formula::cellRefToString(full);
    };
    std::string out = "[" + sheet(r.sheet) + "." + cell(r.first, false);
    if (r.isRange || !r.lastSheet.empty()) out += ":" + sheet(r.lastSheet) + "." + cell(r.last, true);
    return out + "]";
}

/// "$'Sheet 1'.A1" → sheet name and cell
void splitReference(std::string_view s, std::string& sheet, std::string& cell) {
    if (!s.empty() && s.front() == '$' && s.size() > 1 && (s[1] == '\'' || s.find('.') != std::string_view::npos))
        s.remove_prefix(1);
    std::size_t dot = std::string_view::npos;
    if (!s.empty() && s.front() == '\'') {
        std::size_t i = 1;
        while (i < s.size()) {
            if (s[i] == '\'') {
                if (i + 1 < s.size() && s[i + 1] == '\'') ++i;
                else break;
            }
            sheet += s[i++];
        }
        dot = i + 1;
    } else {
        dot = s.rfind('.');
        if (dot == std::string_view::npos) {
            cell = std::string(s);
            return;
        }
        sheet = std::string(s.substr(0, dot));
    }
    cell = dot < s.size() ? std::string(s.substr(dot + 1)) : "";
}

std::string importReference(std::string_view body) {
    if (body.find("#REF!") != std::string_view::npos) return "#REF!";
    // A ':' inside quotes is not a separator.
    std::size_t colon = std::string_view::npos;
    bool quoted = false;
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i] == '\'') quoted = !quoted;
        else if (body[i] == ':' && !quoted) colon = i;
    }
    std::string sheet1, cell1, sheet2, cell2;
    splitReference(body.substr(0, colon), sheet1, cell1);
    if (colon != std::string_view::npos) splitReference(body.substr(colon + 1), sheet2, cell2);
    formula::Reference r;
    r.sheet = sheet1;
    if (!sheet2.empty() && sheet2 != sheet1) r.lastSheet = sheet2;
    if (!formula::parseCellRef(cell1, r.first)) return "#REF!";
    r.last = r.first;
    if (colon != std::string_view::npos) {
        if (!formula::parseCellRef(cell2, r.last)) return "#REF!";
        if ((r.first.row == 0) != (r.last.row == 0) || (r.first.column == 0) != (r.last.column == 0)) return "#REF!";
        // A cell on several sheets is written as a range.
        r.isRange = r.lastSheet.empty() || r.first.row != r.last.row || r.first.column != r.last.column;
        if (r.first.row == 1 && r.last.row == kMaxRow) r.first.row = r.last.row = 0;
        else if (r.first.column == 1 && r.last.column == kMaxColumn) r.first.column = r.last.column = 0;
    }
    return r.toString();
}

}  // namespace

std::string toOpenFormula(std::string_view source) {
    using Type = formula::TokenType;
    std::string out = "of:=";
    std::size_t copied = 0;
    int braces = 0;
    std::vector<bool> calls;  // open parentheses: true for a function call
    bool afterName = false;
    std::vector<formula::Token> tokens;
    try {
        tokens = formula::tokenize(source);
    } catch (const CalculationException&) {
        return "";
    }
    for (const formula::Token& token : tokens) {
        if (token.type == Type::Unsupported || token.reference.external) return "";
        std::string replacement;
        const bool isCall = afterName;
        afterName = token.type == Type::Function;
        switch (token.type) {
            case Type::OpenParen: calls.push_back(isCall); continue;
            case Type::CloseParen:
                if (!calls.empty()) calls.pop_back();
                continue;
            case Type::Reference: replacement = referenceText(token.reference); break;
            case Type::Function: replacement = exportName(text::asciiUpper(token.text)); break;
            case Type::OpenBrace: ++braces; continue;
            case Type::CloseBrace: --braces; continue;
            case Type::Comma:
                // A comma outside a call is a union of references: (A1,B2) → (A1~B2)
                replacement = braces > 0 || (!calls.empty() && calls.back()) ? ";" : "~";
                break;
            case Type::Semicolon: replacement = "|"; break;
            case Type::Intersection: replacement = "!"; break;
            case Type::Name:
                // Boolean constants are functions in ODF, but are written bare inside arrays.
                if (braces > 0 || (!text::iequals(token.text, "TRUE") && !text::iequals(token.text, "FALSE"))) continue;
                replacement = text::asciiUpper(token.text) + "()";
                break;
            default: continue;
        }
        out += source.substr(copied, token.begin - copied);
        out += replacement;
        copied = token.end;
    }
    out += source.substr(copied);
    return out;
}

std::string fromOpenFormula(std::string_view s) {
    for (std::string_view prefix : {"of:", "oooc:", "msoxl:", "ooow:"}) {
        if (text::startsWith(s, prefix)) s.remove_prefix(prefix.size());
    }
    if (!s.empty() && s.front() == '=') s.remove_prefix(1);
    std::string out;
    int braces = 0;
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '"') {
            std::size_t end = i + 1;
            while (end < s.size() && (s[end] != '"' || (end + 1 < s.size() && s[end + 1] == '"')))
                end += s[end] == '"' ? 2u : 1u;
            end = std::min(end + 1, s.size());
            out += s.substr(i, end - i);
            i = end;
        } else if (c == '[') {
            std::size_t end = i + 1;
            bool quoted = false;
            while (end < s.size() && (s[end] != ']' || quoted)) quoted ^= s[end++] == '\'';
            out += importReference(s.substr(i + 1, end - i - 1));
            i = end + 1;
        } else if (text::startsWith(s.substr(i), "$$")) {
            i += 2;  // $$Name: optional prefix that marks a defined name
        } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_') {
            std::size_t end = i;
            while (end < s.size() &&
                (text::isDigit(s[end]) || s[end] == '.' || s[end] == '_' ||
                    static_cast<unsigned char>(s[end]) >= 0x80 || (s[end] >= 'A' && s[end] <= 'Z') ||
                    (s[end] >= 'a' && s[end] <= 'z')))
                ++end;
            const std::string word(s.substr(i, end - i));
            out += end < s.size() && s[end] == '(' ? importName(word) : word;
            if ((word == "TRUE" || word == "FALSE") && s.substr(end, 2) == "()") end += 2;  // a constant in Excel
            i = end;
        } else {
            if (c == '{') ++braces;
            if (c == '}') --braces;
            if (c == ';') out += ',';
            else if (c == '|' && braces > 0) out += ';';
            else if (c == '~') out += ',';
            else if (c == '!') out += ' ';
            else out += c;
            ++i;
        }
    }
    return out;
}

}  // namespace sharpexcel::ods
