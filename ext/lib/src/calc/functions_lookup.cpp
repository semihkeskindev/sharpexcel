// Lookup and reference functions.
#include <algorithm>
#include <cmath>
#include <optional>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "core/input.hpp"
#include "formula/lexer.hpp"
#include "formula/rewrite.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

namespace {

bool sameType(const Value& a, const Value& b) noexcept { return a.type() == b.type(); }

/// One-dimensional data: one row/column of a range or array.
class Vector {
public:
    Vector(Engine& engine, const Value& source, bool vertical, std::uint32_t line) : vertical_(vertical), line_(line) {
        if (source.isReference()) {
            if (source.areas().size() != 1) fail(ErrorCode::NA);
            const Area& area = source.areas()[0];
            const CellRange used = engine.clamp(area.range);
            array_ = engine.areaArray({area.sheet, used});
            area_ = Area{area.sheet,
                vertical
                    ? CellRange(used.first.column + line, used.first.row, used.first.column + line, used.last.row)
                    : CellRange(used.first.column, used.first.row + line, used.last.column, used.first.row + line)};
        } else {
            array_ = std::make_shared<Array>(engine.toArray(source));
        }
    }
    std::uint32_t size() const noexcept { return vertical_ ? array_->rows : array_->columns; }
    const Value& operator[](std::uint32_t i) const { return vertical_ ? array_->at(i, line_) : array_->at(line_, i); }
    const std::optional<Area>& area() const noexcept { return area_; }

private:
    std::shared_ptr<const Array> array_;
    std::optional<Area> area_;
    bool vertical_;
    std::uint32_t line_;
};

/// Exact match; -1 if not found.
std::int64_t findExact(Engine& engine, const Vector& v, const Value& key, bool wildcards) {
    if (wildcards && key.isString() && detail::hasWildcard(key.string())) {
        const detail::Wildcard pattern(key.string());
        for (std::uint32_t i = 0; i < v.size(); ++i) {
            engine.poll();
            if (v[i].isString() && pattern.matches(v[i].string())) return i;
        }
        return -1;
    }
    if (v.area() && v.size() > 16) return engine.lookupIndex(*v.area()).find(key);
    for (std::uint32_t i = 0; i < v.size(); ++i) {
        engine.poll();
        if (!sameType(v[i], key)) continue;
        if (key.isNumber() ? v[i].number() == key.number() : compare(v[i], key) == 0) return i;
    }
    return -1;
}

/// Approximate match in sorted data (binary search). ascending: the last item not greater than key.
std::int64_t findSorted(const Vector& v, const Value& key, bool ascending) {
    std::int64_t low = 0, high = static_cast<std::int64_t>(v.size()) - 1, best = -1;
    while (low <= high) {
        const std::int64_t middle = (low + high) / 2;
        // Skip empty cells and cells of another type by moving forward within the range.
        std::int64_t probe = middle;
        while (probe <= high && !sameType(v[static_cast<std::uint32_t>(probe)], key)) ++probe;
        if (probe > high) {
            high = middle - 1;
            continue;
        }
        const int order = compare(v[static_cast<std::uint32_t>(probe)], key);
        if (order == 0 || (order < 0) == ascending) {
            best = probe;
            low = probe + 1;
        } else {
            high = middle - 1;
        }
    }
    return best;
}

Value lookupTable(Call& c, bool vertical) {
    const Value key = c.scalar(0);
    const int offset = c.integer(2);
    Engine& engine = c.context.engine;
    const Vector keys(engine, c[1], vertical, 0);
    const Array table = c[1].isReference() ? Array() : c.array(1);  // a single value is a 1×1 table
    std::uint32_t width = vertical ? table.columns : table.rows;
    if (c[1].isReference()) {
        const CellRange& r = c[1].areas()[0].range;
        width = vertical ? r.columnCount() : r.rowCount();
    }
    const bool approximate = !c.given(3) || c.boolean(3);
    const Value wanted = key.isEmpty() ? Value(0) : key;
    const std::int64_t at = approximate ? findSorted(keys, wanted, true) : findExact(engine, keys, wanted, true);
    // Excel searches first: a value that is not found gives #N/A even if the column number is wrong.
    if (at < 0) return ErrorCode::NA;
    if (offset < 1) return ErrorCode::Value;
    if (static_cast<std::uint32_t>(offset) > width) return ErrorCode::Ref;
    const auto position = static_cast<std::uint32_t>(at);
    const auto line = static_cast<std::uint32_t>(offset) - 1;
    if (c[1].isReference()) {
        const Area& area = c[1].areas()[0];
        const CellAddress first = area.range.first;
        const Value v = engine.cellValue(*area.sheet,
            vertical ? CellAddress{first.column + line, first.row + position}
                     : CellAddress{first.column + position, first.row + line});
        return v.isEmpty() ? Value(0) : v;
    }
    return vertical ? table.at(position, line) : table.at(line, position);
}

/// Has to be a single row or column; returns which one it is.
bool isVertical(const Value& v) {
    std::uint32_t rows = 1, columns = 1;
    if (v.isReference()) {
        if (v.areas().size() != 1) fail(ErrorCode::NA);
        rows = v.areas()[0].range.rowCount();
        columns = v.areas()[0].range.columnCount();
    } else if (v.isArray()) {
        rows = v.array().rows;
        columns = v.array().columns;
    }
    if (rows > 1 && columns > 1) fail(ErrorCode::NA);
    return columns == 1;
}

Value match(Call& c) {
    const Value key = c.scalar(0);
    const Vector v(c.context.engine, c[1], isVertical(c[1]), 0);
    const double type = c.given(2) ? c.number(2) : 1;
    const Value wanted = key.isEmpty() ? Value(0) : key;
    const std::int64_t at = type == 0 ? findExact(c.context.engine, v, wanted, true) : findSorted(v, wanted, type > 0);
    return at < 0 ? Value(ErrorCode::NA) : Value(static_cast<double>(at + 1));
}

/// XLOOKUP/XMATCH: a lookup that also works on unsorted data.
std::int64_t findExtended(Engine& engine, const Vector& v, const Value& key, int mode, int direction) {
    if (mode < -1 || mode > 2 || direction == 0 || std::abs(direction) > 2) fail(ErrorCode::Value);
    if (mode == 0 && direction > 0) return findExact(engine, v, key, false);
    std::int64_t best = -1;
    const std::uint32_t n = v.size();
    std::optional<detail::Wildcard> pattern;
    if (mode == 2 && key.isString()) pattern.emplace(key.string());
    for (std::uint32_t k = 0; k < n; ++k) {
        engine.poll();
        const std::uint32_t i = direction > 0 ? k : n - 1 - k;
        if (pattern) {
            if (v[i].isString() && pattern->matches(v[i].string())) return i;
            continue;
        }
        if (!sameType(v[i], key)) continue;
        const int order = compare(v[i], key);
        if (order == 0) return i;
        if ((mode == -1 && order < 0) || (mode == 1 && order > 0)) {
            if (best < 0) best = i;
            else {
                const int relative = compare(v[i], v[static_cast<std::uint32_t>(best)]);
                if (mode == -1 ? relative > 0 : relative < 0) best = i;
            }
        }
    }
    return best;
}

Value xlookup(Call& c) {
    const Value key = c.scalar(0);
    const bool vertical = isVertical(c[1]);
    const Vector v(c.context.engine, c[1], vertical, 0);
    const std::int64_t at =
        findExtended(c.context.engine, v, key.isEmpty() ? Value(0) : key, c.integer(4, 0), c.integer(5, 1));
    if (at < 0) return c.has(3) ? c.scalar(3) : Value(ErrorCode::NA);
    const auto i = static_cast<std::uint32_t>(at);
    if (c[2].isReference()) {
        const Area& area = c[2].areas().at(0);
        CellRange r = area.range;
        if (vertical ? i >= r.rowCount() : i >= r.columnCount()) return ErrorCode::Value;
        if (vertical) r.first.row = r.last.row = r.first.row + i;
        else r.first.column = r.last.column = r.first.column + i;
        return Value(Areas{{area.sheet, r}});
    }
    const Array a = c.array(2);
    if (vertical ? i >= a.rows : i >= a.columns) return ErrorCode::Value;
    Array out(vertical ? 1 : a.rows, vertical ? a.columns : 1);
    for (std::uint32_t k = 0; k < out.items.size(); ++k) out.items[k] = vertical ? a.at(i, k) : a.at(k, i);
    return out;
}

Value lookup(Call& c) {
    const Value key = c.scalar(0);
    Engine& engine = c.context.engine;
    const Array table = c.array(1);
    // Two-argument form: search along the longer side, return from the last row/column.
    const bool vertical = c.size() > 2 ? table.columns == 1 || table.rows > 1 : table.rows >= table.columns;
    const Vector keys(engine, c[1], vertical, 0);
    const std::int64_t at = findSorted(keys, key.isEmpty() ? Value(0) : key, true);
    if (at < 0) return ErrorCode::NA;
    const auto i = static_cast<std::uint32_t>(at);
    if (c.has(2)) {
        const Vector results(engine, c[2], isVertical(c[2]), 0);
        return i < results.size() ? results[i] : Value(ErrorCode::NA);
    }
    return vertical ? table.at(i, table.columns - 1) : table.at(table.rows - 1, i);
}

Value index(Call& c) {
    int row = c.integer(1, 0), column = c.integer(2, 0);
    const int areaNumber = c.integer(3, 1);
    if (row < 0 || column < 0 || areaNumber < 1) return ErrorCode::Value;
    std::uint32_t rows = 1, columns = 1;
    if (c[0].isReference()) {
        if (static_cast<std::size_t>(areaNumber) > c[0].areas().size()) return ErrorCode::Ref;
        const CellRange& r = c[0].areas()[static_cast<std::size_t>(areaNumber) - 1].range;
        rows = r.rowCount();
        columns = r.columnCount();
    } else if (c[0].isArray()) {
        rows = c[0].array().rows;
        columns = c[0].array().columns;
    }
    // INDEX(A1:E1, 3): in a single row the second argument is the column.
    if (c.size() == 2 && rows == 1 && columns > 1) std::swap(row, column);
    const auto r = static_cast<std::uint32_t>(row), k = static_cast<std::uint32_t>(column);
    if (r > rows || k > columns) return ErrorCode::Ref;
    if (c[0].isReference()) {
        const Area& area = c[0].areas()[static_cast<std::size_t>(areaNumber) - 1];
        CellRange out = area.range;
        if (r > 0) out.first.row = out.last.row = area.range.first.row + r - 1;
        if (k > 0) out.first.column = out.last.column = area.range.first.column + k - 1;
        return Value(Areas{{area.sheet, out}});
    }
    const Array a = c.array(0);
    if (r > 0 && k > 0) return a.at(r - 1, k - 1);
    Array out(r > 0 ? 1 : a.rows, k > 0 ? 1 : a.columns);
    for (std::uint32_t i = 0; i < out.rows; ++i) {
        for (std::uint32_t j = 0; j < out.columns; ++j) out.at(i, j) = a.at(r > 0 ? r - 1 : i, k > 0 ? k - 1 : j);
    }
    return out;
}

/// "R2C3", "R[-1]C", "RC[2]" → address
std::optional<CellAddress> parseR1C1(std::string_view s, CellAddress base) {
    std::size_t i = 0;
    std::int64_t position[2] = {base.row, base.column};
    for (int k = 0; k < 2; ++k) {
        if (i >= s.size() || (s[i] & ~0x20) != "RC"[k]) return std::nullopt;
        ++i;
        const bool relative = i < s.size() && s[i] == '[';
        if (relative) ++i;
        std::size_t end = i;
        while (end < s.size() && (text::isDigit(s[end]) || (relative && s[end] == '-'))) ++end;
        if (end > i) {
            const auto n = text::parseInteger(s.substr(i, end - i));
            if (!n) return std::nullopt;
            position[k] = relative ? position[k] + *n : *n;
        } else if (relative) {
            return std::nullopt;
        }
        i = end;
        if (relative) {
            if (i >= s.size() || s[i] != ']') return std::nullopt;
            ++i;
        }
    }
    if (i != s.size() || position[0] < 1 || position[0] > kMaxRow || position[1] < 1 || position[1] > kMaxColumn)
        return std::nullopt;
    return CellAddress{static_cast<std::uint32_t>(position[1]), static_cast<std::uint32_t>(position[0])};
}

Value indirect(Call& c) {
    const std::string text = c.text(0);
    Engine& engine = c.context.engine;
    if (c.given(1) && !c.boolean(1)) {
        const auto [sheetName, body] = splitSheetReference(text);
        const Worksheet* sheet = sheetName.empty() ? &c.context.sheet : engine.workbook().getSheetByName(sheetName);
        if (!sheet) return ErrorCode::Ref;
        const std::size_t colon = body.find(':');
        const auto a = parseR1C1(std::string_view(body).substr(0, colon), c.context.cell);
        const auto b =
            colon == std::string::npos ? a : parseR1C1(std::string_view(body).substr(colon + 1), c.context.cell);
        if (!a || !b) return ErrorCode::Ref;
        return Value(Areas{{sheet, CellRange(*a, *b)}});
    }
    formula::Node node;
    try {
        node = formula::parse(text);
    } catch (const CalculationException&) {
        return ErrorCode::Ref;
    }
    if (node.kind != formula::Node::Kind::Reference && node.kind != formula::Node::Kind::Name) return ErrorCode::Ref;
    const Value v = engine.evaluate(node, c.context);
    return v.isReference() ? v : Value(ErrorCode::Ref);
}

Value offset(Call& c) {
    const Areas& areas = c.areas(0);
    if (areas.size() != 1) return ErrorCode::Value;
    const CellRange& r = areas[0].range;
    const std::int64_t row = static_cast<std::int64_t>(r.first.row) + c.integer(1);
    const std::int64_t column = static_cast<std::int64_t>(r.first.column) + c.integer(2);
    const std::int64_t height = c.has(3) ? std::int64_t{c.integer(3)} : std::int64_t{r.rowCount()};
    const std::int64_t width = c.has(4) ? std::int64_t{c.integer(4)} : std::int64_t{r.columnCount()};
    if (height == 0 || width == 0) return ErrorCode::Ref;
    // A negative height/width extends up and to the left.
    const std::int64_t row2 = row + height + (height > 0 ? -1 : 1), column2 = column + width + (width > 0 ? -1 : 1);
    if (std::min(row, row2) < 1 || std::min(column, column2) < 1 || std::max(row, row2) > kMaxRow ||
        std::max(column, column2) > kMaxColumn)
        return ErrorCode::Ref;
    return Value(Areas{{areas[0].sheet,
        CellRange(static_cast<std::uint32_t>(column), static_cast<std::uint32_t>(row),
            static_cast<std::uint32_t>(column2), static_cast<std::uint32_t>(row2))}});
}

/// ROW and COLUMN: an array for a range, a number for a single cell.
Value position(Call& c, bool rows) {
    CellRange r(c.context.cell, c.context.cell);
    if (c.has(0)) r = c.areas(0).at(0).range;
    const std::uint32_t first = rows ? r.first.row : r.first.column;
    const std::uint32_t n = c.context.arrayMode ? (rows ? r.rowCount() : r.columnCount()) : 1;
    if (n == 1) return static_cast<double>(first);
    if (n > 100000) return ErrorCode::Num;
    Array out(rows ? n : 1, rows ? 1 : n);
    for (std::uint32_t i = 0; i < n; ++i) out.items[i] = static_cast<double>(first + i);
    return out;
}

Value cellInfo(Call& c) {
    const std::string what = text::lower(c.text(0));
    const Worksheet* sheet = &c.context.sheet;
    CellAddress at = c.context.cell;
    if (c.has(1)) {
        sheet = c.areas(1).at(0).sheet;
        at = c.areas(1)[0].range.first;
    }
    if (what == "address")
        return (sheet == &c.context.sheet ? "" : quoteSheetName(sheet->getTitle()) + "!") + at.toAbsolute();
    if (what == "row") return static_cast<double>(at.row);
    if (what == "col") return static_cast<double>(at.column);
    if (what == "contents" || what == "type") {
        const Value v = c.context.engine.cellValue(*sheet, at);
        if (what == "contents") return v.isEmpty() ? Value(0) : v;
        return v.isEmpty() ? "b" : v.isString() ? "l" : "v";
    }
    if (what == "sheet") return c.context.engine.workbook().getIndex(*sheet) + 1;
    if (what == "protect")
        return c.context.engine.workbook().getStyleByIndex(sheet->getEffectiveStyleIndex(at)).protection.locked ? 1 : 0;
    if (what == "width") {
        const auto& dimensions = sheet->getColumnDimensions();
        const auto it = dimensions.find(at.column);
        return it == dimensions.end() || it->second.width < 0 ? 8.0 : std::round(it->second.width);
    }
    return ErrorCode::Value;
}

}  // namespace

std::vector<FunctionInfo> lookupFunctions() {
    return {
        {"ADDRESS", 2, 5, "V",
            [](Call& c) -> Value {
                const int row = c.integer(0), column = c.integer(1), kind = c.integer(2, 1);
                if (row < 1 || row > static_cast<int>(kMaxRow) || column < 1 || column > static_cast<int>(kMaxColumn) ||
                    kind < 1 || kind > 4)
                    return ErrorCode::Value;
                const bool fixedRow = kind == 1 || kind == 2, fixedColumn = kind == 1 || kind == 3;
                std::string out;
                if (c.has(4)) out = quoteSheetName(c.text(4)) + "!";
                if (c.boolean(3, true)) {
                    out += (fixedColumn ? "$" : "") + columnLetter(static_cast<std::uint32_t>(column)) +
                        (fixedRow ? "$" : "") + std::to_string(row);
                } else {
                    out += fixedRow ? "R" + std::to_string(row) : "R[" + std::to_string(row) + "]";
                    out += fixedColumn ? "C" + std::to_string(column) : "C[" + std::to_string(column) + "]";
                }
                return out;
            }},
        {"AREAS", 1, 1, "R", [](Call& c) -> Value { return c.areas(0).size(); }},
        {"CELL", 1, 2, "VR", cellInfo},
        {"CHOOSE", 2, -1, "V",
            [](Call& c) -> Value {
                const Value which = c.evaluateScalar(0);
                if (which.isError()) return which;
                const double i = std::trunc(toNumber(which));
                if (i < 1 || i >= static_cast<double>(c.node.children.size())) return ErrorCode::Value;
                const Value v = c.evaluate(static_cast<std::size_t>(i));
                return v.isMissing() ? Value(0) : v;
            },
            FunctionInfo::Lazy},
        {"COLUMN", 0, 1, "R", [](Call& c) -> Value { return position(c, false); }},
        {"ROW", 0, 1, "R", [](Call& c) -> Value { return position(c, true); }},
        {"COLUMNS", 1, 1, "R",
            [](Call& c) -> Value {
                return static_cast<double>(
                    c[0].isReference() ? c.areas(0).at(0).range.columnCount() : c.array(0).columns);
            }},
        {"ROWS", 1, 1, "R",
            [](Call& c) -> Value {
                return static_cast<double>(c[0].isReference() ? c.areas(0).at(0).range.rowCount() : c.array(0).rows);
            }},
        {"FORMULATEXT", 1, 1, "R",
            [](Call& c) -> Value {
                const Area& area = c.areas(0).at(0);
                c.context.engine.noteRead(area.range.first);
                const Cell* cell = area.sheet->findCell(area.range.first);
                return cell && cell->isFormula() ? Value(cell->getValue().toString()) : Value(ErrorCode::NA);
            }},
        {"HLOOKUP", 3, 4, "VRVV", [](Call& c) -> Value { return lookupTable(c, false); }},
        {"VLOOKUP", 3, 4, "VRVV", [](Call& c) -> Value { return lookupTable(c, true); }},
        {"LOOKUP", 2, 3, "VRR", lookup},
        {"MATCH", 2, 3, "VRV", match},
        {"XMATCH", 2, 4, "VRVV",
            [](Call& c) -> Value {
                const Value key = c.scalar(0);
                const Vector v(c.context.engine, c[1], isVertical(c[1]), 0);
                const std::int64_t at =
                    findExtended(c.context.engine, v, key.isEmpty() ? Value(0) : key, c.integer(2, 0), c.integer(3, 1));
                return at < 0 ? Value(ErrorCode::NA) : Value(static_cast<double>(at + 1));
            }},
        {"XLOOKUP", 3, 6, "VRRVVV", xlookup},
        {"INDEX", 2, 4, "RVVV", index},
        {"SINGLE", 1, 1, "V", [](Call& c) -> Value { return c.scalar(0); }},  // =@A1:A5
        {"ANCHORARRAY", 1, 1, "R",
            [](Call& c) -> Value {  // =A1#
                Area area = c.areas(0)[0];
                const CellRange* spill = area.sheet->getArrayFormulaRange(area.range.first);
                if (!spill) return ErrorCode::Ref;
                area.range = *spill;
                return Value(Areas{area});
            }},
        {"INDIRECT", 1, 2, "V", indirect},
        {"OFFSET", 3, 5, "RVVVV", offset},
        {"TRANSPOSE", 1, 1, "A",
            [](Call& c) -> Value {
                const Array a = c.array(0);
                Array out(a.columns, a.rows);
                for (std::uint32_t r = 0; r < a.rows; ++r) {
                    for (std::uint32_t k = 0; k < a.columns; ++k) out.at(k, r) = a.at(r, k);
                }
                return out;
            }},
        {"HYPERLINK", 1, 2, "V", [](Call& c) -> Value { return c.has(1) ? c.scalar(1) : Value(c.text(0)); }},
    };
}

}  // namespace sharpexcel::calc
