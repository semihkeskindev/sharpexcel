#include "formula/rewrite.hpp"

#include <algorithm>
#include <functional>
#include <vector>

#include "formula/lexer.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::formula {

namespace {

/// Produces new text for each token (nullopt: leave it alone). A formula that cannot be parsed is returned
/// unchanged.
std::string rewrite(std::string_view source, const std::function<std::optional<std::string>(const Token&)>& change) {
    std::vector<Token> tokens;
    try {
        tokens = tokenize(source);
    } catch (const CalculationException&) {
        return std::string(source);
    }
    std::string out;
    out.reserve(source.size() + 16);
    std::size_t copied = 0;
    for (const Token& token : tokens) {
        const auto replacement = change(token);
        if (!replacement) continue;
        out += source.substr(copied, token.begin - copied);
        out += *replacement;
        copied = token.end;
    }
    out += source.substr(copied);
    return out;
}

bool sameSheet(std::string_view a, std::string_view b) { return text::lower(a) == text::lower(b); }

/// Functions added in Excel 2010 and later that need the _xlfn. prefix in files (sorted).
constexpr std::string_view kFutureFunctions[] = {"ACOT", "ACOTH", "AGGREGATE", "ANCHORARRAY", "ARABIC", "ARRAYTOTEXT",
    "BASE", "BETA.DIST", "BETA.INV", "BINOM.DIST", "BINOM.DIST.RANGE", "BINOM.INV", "BITAND", "BITLSHIFT", "BITOR",
    "BITRSHIFT", "BITXOR", "BYCOL", "BYROW", "CEILING.MATH", "CEILING.PRECISE", "CHISQ.DIST", "CHISQ.DIST.RT",
    "CHISQ.INV", "CHISQ.INV.RT", "CHISQ.TEST", "CHOOSECOLS", "CHOOSEROWS", "COMBINA", "CONCAT", "CONFIDENCE.NORM",
    "CONFIDENCE.T", "COT", "COTH", "COVARIANCE.P", "COVARIANCE.S", "CSC", "CSCH", "DAYS", "DECIMAL", "DROP",
    "ENCODEURL", "ERF.PRECISE", "ERFC.PRECISE", "EXPAND", "EXPON.DIST", "F.DIST", "F.DIST.RT", "F.INV", "F.INV.RT",
    "F.TEST", "FILTER", "FILTERXML", "FLOOR.MATH", "FLOOR.PRECISE", "FORECAST.ETS", "FORECAST.ETS.CONFINT",
    "FORECAST.ETS.SEASONALITY", "FORECAST.ETS.STAT", "FORECAST.LINEAR", "FORMULATEXT", "GAMMA", "GAMMA.DIST",
    "GAMMA.INV", "GAMMALN.PRECISE", "GAUSS", "HSTACK", "HYPGEOM.DIST", "IFNA", "IFS", "IMAGE", "IMCOSH", "IMCOT",
    "IMCSC", "IMCSCH", "IMSEC", "IMSECH", "IMSINH", "IMTAN", "ISFORMULA", "ISOMITTED", "ISOWEEKNUM", "LAMBDA", "LET",
    "LOGNORM.DIST", "LOGNORM.INV", "MAKEARRAY", "MAP", "MAXIFS", "MINIFS", "MODE.MULT", "MODE.SNGL", "MUNIT",
    "NEGBINOM.DIST", "NORM.DIST", "NORM.INV", "NORM.S.DIST", "NORM.S.INV", "NUMBERVALUE", "PDURATION", "PERCENTILE.EXC",
    "PERCENTILE.INC", "PERCENTRANK.EXC", "PERCENTRANK.INC", "PERMUTATIONA", "PHI", "POISSON.DIST", "QUARTILE.EXC",
    "QUARTILE.INC", "QUERYSTRING", "RANDARRAY", "RANK.AVG", "RANK.EQ", "REDUCE", "RRI", "SCAN", "SEC", "SECH",
    "SEQUENCE", "SHEET", "SHEETS", "SINGLE", "SKEW.P", "SORT", "SORTBY", "STDEV.P", "STDEV.S", "SWITCH", "T.DIST",
    "T.DIST.2T", "T.DIST.RT", "T.INV", "T.INV.2T", "T.TEST", "TAKE", "TEXTAFTER", "TEXTBEFORE", "TEXTJOIN", "TEXTSPLIT",
    "TOCOL", "TOROW", "UNICHAR", "UNICODE", "UNIQUE", "VALUETOTEXT", "VAR.P", "VAR.S", "VSTACK", "WEBSERVICE",
    "WEIBULL.DIST", "WRAPCOLS", "WRAPROWS", "XLOOKUP", "XMATCH", "XOR", "Z.TEST"};

/// The prefix of the function in files; empty for older functions.
std::string_view prefixOf(std::string_view name) {
    if (!std::binary_search(std::begin(kFutureFunctions), std::end(kFutureFunctions), name)) return "";
    return name == "FILTER" || name == "SORT" ? "_xlfn._xlws." : "_xlfn.";
}

}  // namespace

std::optional<std::uint32_t> StructuralEdit::moved(std::uint32_t position) const noexcept {
    const std::uint32_t limit = rows ? kMaxRow : kMaxColumn;
    if (position < at) return position;
    if (insert) return position > limit - std::min(count, limit) ? std::nullopt : std::optional(position + count);
    if (position - at < count) return std::nullopt;
    return position - count;
}

std::optional<CellAddress> StructuralEdit::moved(CellAddress cell) const noexcept {
    const auto position = moved(rows ? cell.row : cell.column);
    if (!position) return std::nullopt;
    (rows ? cell.row : cell.column) = *position;
    return cell;
}

std::optional<CellRange> StructuralEdit::moved(const CellRange& range) const noexcept {
    // A range that covers whole rows/columns is not affected by operations in that direction.
    if (rows ? range.isWholeColumns() : range.isWholeRows()) return range;
    CellRange out = range;
    std::uint32_t& first = rows ? out.first.row : out.first.column;
    std::uint32_t& last = rows ? out.last.row : out.last.column;
    const std::uint32_t limit = rows ? kMaxRow : kMaxColumn;
    if (insert) {
        const auto start = moved(first);
        if (!start) return std::nullopt;
        first = *start;
        last = moved(last).value_or(limit);
        return out;
    }
    const std::uint32_t end = at + count - 1;
    if (first >= at && last <= end) return std::nullopt;
    if (first >= at) first = first <= end ? at : first - count;
    if (last >= at) last = last <= end ? at - 1 : last - count;
    return out;
}

std::string applyEdit(std::string_view formula, std::string_view ownSheet, const StructuralEdit& edit) {
    return rewrite(formula, [&](const Token& token) -> std::optional<std::string> {
        if (token.type != TokenType::Reference) return std::nullopt;
        const Reference& ref = token.reference;
        if (ref.external || !ref.lastSheet.empty()) return std::nullopt;
        if (!sameSheet(ref.sheet.empty() ? ownSheet : std::string_view(ref.sheet), edit.sheet)) return std::nullopt;
        const CellRange before = ref.range();
        const auto after = edit.moved(before);
        if (!after) return ref.sheet.empty() ? "#REF!" : quoteSheetName(ref.sheet) + "!#REF!";
        if (*after == before) return std::nullopt;
        Reference changed = ref;
        // In ranges written backwards, such as $B2:A$1, keep the identity of the end points.
        const bool columnsSwapped = ref.first.column > ref.last.column;
        const bool rowsSwapped = ref.first.row > ref.last.row;
        if (ref.first.column != 0) {
            changed.first.column = columnsSwapped ? after->last.column : after->first.column;
            changed.last.column = columnsSwapped ? after->first.column : after->last.column;
        }
        if (ref.first.row != 0) {
            changed.first.row = rowsSwapped ? after->last.row : after->first.row;
            changed.last.row = rowsSwapped ? after->first.row : after->last.row;
        }
        return changed.toString();
    });
}

std::string shiftReferences(std::string_view formula, std::int64_t columns, std::int64_t rows) {
    if (columns == 0 && rows == 0) return std::string(formula);
    return rewrite(formula, [&](const Token& token) -> std::optional<std::string> {
        if (token.type != TokenType::Reference) return std::nullopt;
        Reference ref = token.reference;
        bool valid = true;
        for (CellRef* cell : {&ref.first, &ref.last}) {
            if (cell->column != 0 && !cell->absoluteColumn) {
                const std::int64_t column = static_cast<std::int64_t>(cell->column) + columns;
                if (column < 1 || column > kMaxColumn) valid = false;
                else cell->column = static_cast<std::uint32_t>(column);
            }
            if (cell->row != 0 && !cell->absoluteRow) {
                const std::int64_t row = static_cast<std::int64_t>(cell->row) + rows;
                if (row < 1 || row > kMaxRow) valid = false;
                else cell->row = static_cast<std::uint32_t>(row);
            }
        }
        if (!valid) return "#REF!";
        return ref.toString();
    });
}

std::string renameSheet(std::string_view formula, std::string_view from, std::string_view to) {
    if (formula.find('!') == std::string_view::npos) return std::string(formula);
    return rewrite(formula, [&](const Token& token) -> std::optional<std::string> {
        const bool isName = token.type == TokenType::Name && !token.reference.sheet.empty();
        if ((token.type != TokenType::Reference && !isName) || token.reference.external) return std::nullopt;
        Reference ref = token.reference;
        bool changed = false;
        for (std::string* sheet : {&ref.sheet, &ref.lastSheet}) {
            if (!sheet->empty() && sameSheet(*sheet, from)) {
                *sheet = std::string(to);
                changed = true;
            }
        }
        if (!changed) return std::nullopt;
        return isName ? quoteSheetName(ref.sheet) + "!" + token.text : ref.toString();
    });
}

std::string removeSheet(std::string_view formula, std::string_view name) {
    if (formula.find('!') == std::string_view::npos) return std::string(formula);
    return rewrite(formula, [&](const Token& token) -> std::optional<std::string> {
        if (token.type != TokenType::Reference && token.type != TokenType::Name) return std::nullopt;
        const Reference& ref = token.reference;
        if (ref.external || ref.sheet.empty()) return std::nullopt;
        if (sameSheet(ref.sheet, name) || (!ref.lastSheet.empty() && sameSheet(ref.lastSheet, name))) return "#REF!";
        return std::nullopt;
    });
}

std::string addFunctionPrefixes(std::string_view formula) {
    if (formula.find('(') == std::string_view::npos) return std::string(formula);
    return rewrite(formula, [](const Token& token) -> std::optional<std::string> {
        if (token.type != TokenType::Function) return std::nullopt;
        const std::string name = text::asciiUpper(token.text);
        const std::string_view prefix = prefixOf(name);
        return prefix.empty() ? std::nullopt : std::optional(std::string(prefix) + name);
    });
}

std::string stripFunctionPrefixes(std::string_view formula) {
    if (formula.find("_xl") == std::string_view::npos) return std::string(formula);
    return rewrite(formula, [](const Token& token) -> std::optional<std::string> {
        if (token.type != TokenType::Function || !text::startsWith(token.text, "_xl")) return std::nullopt;
        std::string_view name = token.text;
        for (std::string_view prefix : {"_xlfn.", "_xlws."}) {
            if (text::startsWith(name, prefix)) name.remove_prefix(prefix.size());
        }
        // The prefix of a new function we do not know is preserved; otherwise it would be lost when writing
        // back.
        if (prefixOf(name).empty()) return std::nullopt;
        return std::string(name);
    });
}

int externalLinkOf(std::string_view formula) {
    if (formula.find('[') == std::string_view::npos) return 0;
    int highest = 0;
    rewrite(formula, [&](const Token& token) -> std::optional<std::string> {
        if (!token.reference.external) return std::nullopt;
        // "[2]Sheet1" → 2; "[Book.xlsx]Sheet1" is a notation that does not occur in files.
        const std::string& sheet = token.reference.sheet;
        const std::size_t open = sheet.find('['), close = sheet.find(']');
        const auto index = text::parseInteger(std::string_view(sheet).substr(open + 1, close - open - 1));
        highest = std::max(highest, index && *index > 0 && *index < 100000 ? static_cast<int>(*index) : 1000000);
        return std::nullopt;
    });
    return highest;
}

// --- Table references --------------------------------------------------------------------

namespace {

/// The selection in Table1[[#Headers],[Month]:[Amount]].
struct Selector {
    bool all = false, headers = false, data = false, totals = false, thisRow = false;
    std::string first, last;  ///< column names; all columns if empty

    bool add(std::string_view raw) {
        std::string item;
        for (std::size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '\'' && i + 1 < raw.size()) ++i;  // escape for special characters
            item += raw[i];
        }
        if (!raw.empty() && raw.front() == '#') {
            const std::string name = text::lower(item);
            if (name == "#all") all = true;
            else if (name == "#headers") headers = true;
            else if (name == "#data") data = true;
            else if (name == "#totals") totals = true;
            else if (name == "#this row") thisRow = true;
            else return false;
            return true;
        }
        if (first.empty()) first = item;
        last = item;
        return true;
    }

    bool parse(std::string_view inner) {
        inner = text::trim(inner);
        if (!inner.empty() && inner.front() == '@') {
            thisRow = true;
            inner.remove_prefix(1);
        }
        if (inner.empty()) return true;
        if (inner.front() != '[') return add(inner);
        std::size_t i = 0;
        while (i < inner.size()) {
            if (inner[i] == ' ' || inner[i] == ',' || inner[i] == ':') {
                ++i;
                continue;
            }
            if (inner[i] != '[') return false;
            const std::size_t start = ++i;
            while (i < inner.size() && inner[i] != ']') i += inner[i] == '\'' ? 2u : 1u;
            if (i >= inner.size() || !add(inner.substr(start, i - start))) return false;
            ++i;
        }
        return true;
    }
};

std::string resolveTable(
    const Table& table, const Selector& s, std::string_view ownSheet, const std::optional<CellAddress>& cell) {
    const auto columnOf = [&](const std::string& name) -> std::uint32_t {
        const auto it = table.columns.find(text::lower(name));
        return it == table.columns.end() ? 0 : table.range.first.column + it->second;
    };
    CellRange r = table.range;
    if (!s.first.empty()) {
        const std::uint32_t first = columnOf(s.first), last = columnOf(s.last);
        if (first == 0 || last == 0 || last > table.range.last.column) return "#REF!";
        r.first.column = std::min(first, last);
        r.last.column = std::max(first, last);
    }
    const std::uint32_t top = table.range.first.row, bottom = table.range.last.row;
    if (s.thisRow) {
        if (!cell || cell->row < top || cell->row > bottom) return "#VALUE!";
        r.first.row = r.last.row = cell->row;
    } else if (!s.all) {
        const bool data = s.data || (!s.headers && !s.totals);
        if ((s.headers && !data && table.headerRows == 0) || (s.totals && !data && table.totalsRows == 0))
            return "#REF!";
        if (!s.headers) r.first.row = data ? top + table.headerRows : bottom - table.totalsRows + 1;
        if (!s.totals) r.last.row = data ? bottom - table.totalsRows : top + table.headerRows - 1;
        if (r.first.row > r.last.row) return "#REF!";
    }
    const auto text = [&](CellAddress a) {
        return "$" + columnLetter(a.column) + (s.thisRow ? "" : "$") + std::to_string(a.row);
    };
    std::string out = sameSheet(table.sheet, ownSheet) ? "" : quoteSheetName(table.sheet) + "!";
    out += text(r.first);
    if (!r.isSingleCell()) out += ":" + text(r.last);
    return out;
}

}  // namespace

void TableSet::add(Table table) {
    std::string key = text::lower(table.name);
    tables_.emplace(std::move(key), std::move(table));
}

const Table* TableSet::find(std::string_view name) const {
    const auto it = tables_.find(text::lower(name));
    return it == tables_.end() ? nullptr : &it->second;
}

std::string resolveTables(std::string_view formula, const TableSet& tables, std::string_view ownSheet,
    const std::optional<CellAddress>& cell) {
    if (tables.empty() || formula.find('[') == std::string_view::npos) return std::string(formula);
    return rewrite(formula, [&](const Token& token) -> std::optional<std::string> {
        if (token.type != TokenType::Unsupported || token.text.empty() || token.text.back() != ']') return std::nullopt;
        const std::size_t bracket = token.text.find('[');
        const Table* table = tables.find(std::string_view(token.text).substr(0, bracket));
        Selector selector;
        if (!table ||
            !selector.parse(std::string_view(token.text).substr(bracket + 1, token.text.size() - bracket - 2)))
            return std::nullopt;
        return resolveTable(*table, selector, ownSheet, cell);
    });
}

}  // namespace sharpexcel::formula
