// Methods of SharpExcel\Worksheet.
#include <algorithm>
#include <climits>

#include "convert.hpp"
#include "util/guard.hpp"

using namespace sharpexcel;
using namespace sharpexcel_php;

namespace {

std::uint32_t numberIn(zend_long value, std::uint32_t most, const char* what) {
    if (value < 1 || value > static_cast<zend_long>(most))
        throw Exception(std::string(what) + " out of range: " + std::to_string(value));
    return static_cast<std::uint32_t>(value);
}
std::uint32_t rowIn(zend_long value) { return numberIn(value, kMaxRow, "Row"); }
std::uint32_t columnIn(zend_long value) { return numberIn(value, kMaxColumn, "Column"); }

const char* typeName(DataType type) noexcept {
    switch (type) {
        case DataType::Null: return "null";
        case DataType::Number: return "n";
        case DataType::Boolean: return "b";
        case DataType::String: return "s";
        case DataType::Error: return "e";
        case DataType::RichText: return "inlineStr";
        case DataType::Formula: return "f";
    }
    return "null";
}

/// Writes a value from PHP into the cell. binder is only given for type "auto".
void store(
    Worksheet& sheet, CellAddress at, const zval* value, std::string_view type, const AdvancedValueBinder* binder) {
    // Convert first, so that an invalid value does not leave an empty cell behind.
    if (binder) {
        const bool string = Z_TYPE_P(value) == IS_STRING;
        CellValue given = string ? CellValue(viewOf(Z_STR_P(value))) : valueOf(value, "");
        binder->bind(sheet.getCell(at), std::move(given));
        return;
    }
    const CellValue given = valueOf(value, type);
    sheet.getCell(at).setValueExplicit(given, given.type());
}

std::optional<AdvancedValueBinder> binderFor(const Worksheet& sheet, std::string_view type) {
    if (!isAutomatic(type)) return std::nullopt;
    return AdvancedValueBinder(sheet.getWorkbook().getFormatOptions().language);
}

bool isScalar(const zval* value) noexcept {
    switch (Z_TYPE_P(value)) {
        case IS_NULL:
        case IS_FALSE:
        case IS_TRUE:
        case IS_LONG:
        case IS_DOUBLE:
        case IS_STRING: return true;
        default: return false;
    }
}

/// PHP's == comparison. Only scalars get here, so no user code runs.
bool looselyEqual(zval* a, zval* b) {
#if PHP_VERSION_ID >= 80000
    return zend_compare(a, b) == 0;
#else
    zval result;
    compare_function(&result, a, b);
    return Z_TYPE(result) == IS_LONG && Z_LVAL(result) == 0;
#endif
}

/// An element of toArray: rich text becomes plain text; when formatting, "General" and the text format leave
/// the value alone.
CellValue shown(const Cell& cell, bool calculate, bool format, const FormatOptions& options) {
    CellValue value = calculate ? cell.getCalculatedValue() : cell.getValue();
    if (value.isRichText()) return value.richText().plainText();
    if (format && value.isNumber()) {
        const std::string& code = cell.getStyle().numberFormat;
        if (code != "General" && code != "@") return NumberFormat::format(value, code, options).text;
    }
    return value;
}

/// Allocates Zend memory; the caller is inside protect().
void fill(zval* out, const CellValue& value, zval* empty) {
    switch (value.type()) {
        case DataType::Null:
            if (empty) {
                ZVAL_COPY(out, empty);
            } else {
                ZVAL_NULL(out);
            }
            break;
        case DataType::Number: setNumber(out, value.number()); break;
        case DataType::Boolean: ZVAL_BOOL(out, value.boolean()); break;
        case DataType::String: ZVAL_STRINGL(out, value.string().data(), value.string().size()); break;
        default: ZVAL_NULL(out); break;
    }
}

}  // namespace

#define SHARPEXCEL_SHEET                                     \
    SheetObject* const object = sheetOf(Z_OBJ_P(ZEND_THIS)); \
    BookObject* const owner = ownerOf(object)

ZEND_METHOD(SharpExcel_Worksheet, __construct) {
    if (zend_parse_parameters_none() == FAILURE) return;
    zend_throw_exception(exceptionClass, "SharpExcel\\Worksheet objects can only be obtained from a workbook", 0);
}

ZEND_METHOD(SharpExcel_Worksheet, getWorkbook) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        if (!owner) resolve(object);
        ZVAL_COPY(return_value, &object->owner);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, isAttached) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    ZVAL_FALSE(return_value);
    if (owner && owner->book) ZVAL_BOOL(return_value, owner->book->sheets.count(object->number) != 0);
}

ZEND_METHOD(SharpExcel_Worksheet, getIndex) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ZVAL_LONG(return_value, static_cast<zend_long>(sheet.getWorkbook().getIndex(sheet)));
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getTitle) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] { setText(return_value, resolve(object).getTitle()); });
}

ZEND_METHOD(SharpExcel_Worksheet, setTitle) {
    SHARPEXCEL_SHEET;
    zend_string* title;
    sharpexcel_bool updateReferences = true;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|b", &title, &updateReferences) == FAILURE) return;
    run(return_value, owner, Use::Change,
        [&] { resolve(object).setTitle(std::string(viewOf(title)), updateReferences); });
}

// --- Cells -----------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Worksheet, setValue) {
    SHARPEXCEL_SHEET;
    zend_string *cell, *type = nullptr;
    zval* value;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sz|S", &cell, &value, &type) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        const std::string_view kind = type ? viewOf(type) : std::string_view();
        const auto binder = binderFor(sheet, kind);
        ZVAL_DEREF(value);
        store(sheet, CellAddress::parse(viewOf(cell)), value, kind, binder ? &*binder : nullptr);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getValue) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        if (const Cell* found = sheet.findCell(viewOf(cell)))
            sharpexcel_php::setValue(return_value, found->getValue(), &sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getCalculatedValue) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const Busy busy(owner);
        const Worksheet& sheet = resolve(object);
        if (const Cell* found = sheet.findCell(viewOf(cell)))
            sharpexcel_php::setValue(return_value, found->getCalculatedValue(), &sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getCachedValue) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        if (const Cell* found = sheet.findCell(viewOf(cell)))
            sharpexcel_php::setValue(return_value, found->getOldCalculatedValue(), &sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setCachedValue) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    zval* value;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sz", &cell, &value) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        const CellAddress at = CellAddress::parse(viewOf(cell));
        if (!sheet.findCell(at)) throw Exception(at.toString() + " does not contain a formula");
        ZVAL_DEREF(value);
        const CellValue given = Z_TYPE_P(value) == IS_STRING ? CellValue(viewOf(Z_STR_P(value))) : valueOf(value, "");
        Formula::Result result;
        if (given.isNumber()) result = given.number();
        else if (given.isBoolean()) result = given.boolean();
        else if (given.isString()) {
            if (const auto code = parseErrorText(given.string())) result = *code;
            else result = given.string();
        }
        sheet.getCell(at).setOldCalculatedValue(std::move(result));
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getFormattedValue) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const Busy busy(owner);
        const Cell* found = resolve(object).findCell(viewOf(cell));
        setText(return_value, found ? found->getFormattedValue() : std::string());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getType) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Cell* found = resolve(object).findCell(viewOf(cell));
        setText(return_value, typeName(found ? found->getDataType() : DataType::Null));
    });
}

ZEND_METHOD(SharpExcel_Worksheet, hasCell) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read,
        [&] { ZVAL_BOOL(return_value, resolve(object).findCell(viewOf(cell)) != nullptr); });
}

ZEND_METHOD(SharpExcel_Worksheet, removeCell) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] { resolve(object).removeCell(viewOf(cell)); });
}

ZEND_METHOD(SharpExcel_Worksheet, setArrayFormula) {
    SHARPEXCEL_SHEET;
    zend_string *range, *formula;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "SS", &range, &formula) == FAILURE) return;
    run(return_value, owner, Use::Change,
        [&] { resolve(object).setArrayFormula(viewOf(range), std::string(viewOf(formula))); });
}

ZEND_METHOD(SharpExcel_Worksheet, getArrayRange) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        const CellAddress at = CellAddress::parse(viewOf(cell));
        const CellRange* range = sheet.getArrayFormulaRange(at);
        const Cell* found = range ? nullptr : sheet.findCell(at);
        if (range) setText(return_value, range->toString());
        else if (found && found->isFormula() && found->getValue().formula().arrayRange)
            setText(return_value, found->getValue().formula().arrayRange->toString());
        else setText(return_value, "");
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getCells) {
    SHARPEXCEL_SHEET;
    zend_long row = 0, column = 0;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "|ll", &row, &column) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        const std::uint32_t first = row == 0 ? 1 : rowIn(row), last = row == 0 ? kMaxRow : first;
        const std::uint32_t only = column == 0 ? 0 : columnIn(column);
        ListOut list(return_value, row == 0 && column == 0 ? sheet.getCellCount() : 0);
        for (const auto& line : sheet.rows(first, last)) {
            for (auto it = only ? line.from(only) : line.begin(); it != line.end(); ++it) {
                if (only && it->getColumn() != only) break;
                list.text(it->getCoordinate());
            }
        }
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getDimension) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const CellRange range = resolve(object).calculateWorksheetDimension();
        ListOut list(return_value, 4);
        for (const std::uint32_t v : {range.first.column, range.first.row, range.last.column, range.last.row})
            ZVAL_LONG(list.slot(), v);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getHighestRow) {
    SHARPEXCEL_SHEET;
    zend_long column;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &column) == FAILURE) return;
    run(return_value, owner, Use::Read,
        [&] { ZVAL_LONG(return_value, resolve(object).getHighestRow(columnIn(column))); });
}

ZEND_METHOD(SharpExcel_Worksheet, getHighestColumn) {
    SHARPEXCEL_SHEET;
    zend_long row;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &row) == FAILURE) return;
    run(return_value, owner, Use::Read,
        [&] { ZVAL_LONG(return_value, resolve(object).getHighestColumnIndex(rowIn(row))); });
}

ZEND_METHOD(SharpExcel_Worksheet, fromArray) {
    SHARPEXCEL_SHEET;
    HashTable* rows;
    zend_string *cell = nullptr, *type = nullptr;
    zval* nullValue = nullptr;
    sharpexcel_bool strict = 0;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "h|SzbS", &rows, &cell, &nullValue, &strict, &type) == FAILURE) return;
    zval nothing;
    ZVAL_NULL(&nothing);
    if (!nullValue) nullValue = &nothing;
    ZVAL_DEREF(nullValue);
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        const std::string_view kind = type ? viewOf(type) : std::string_view();
        const auto binder = binderFor(sheet, kind);
        CellAddress at = cell ? CellAddress::parse(viewOf(cell)) : CellAddress{};
        const std::uint32_t firstColumn = at.column;
        const bool comparable = isScalar(nullValue);
        ListOut skipped(return_value);

        const auto writeRow = [&](HashTable* items) {
            at.column = firstColumn;
            zval* item;
            ZEND_HASH_FOREACH_VAL(items, item) {
                ZVAL_DEREF(item);
                if (isScalar(item)) {
                    const bool empty =
                        comparable && (strict ? zend_is_identical(item, nullValue) : looselyEqual(item, nullValue));
                    if (!empty) store(sheet, at, item, kind, binder ? &*binder : nullptr);
                } else {
                    ListOut entry(skipped.slot(), 2);
                    entry.text(at.toString());
                    ZVAL_COPY(entry.slot(), item);
                }
                ++at.column;
            }
            ZEND_HASH_FOREACH_END();
            ++at.row;
        };
        // Like PHPExcel, treat the data as a single row if the last element is not an array.
        HashPosition position;
        zend_hash_internal_pointer_end_ex(rows, &position);
        zval* last = zend_hash_get_current_data_ex(rows, &position);
        if (!last) return;
        ZVAL_DEREF(last);
        if (Z_TYPE_P(last) != IS_ARRAY) return writeRow(rows);
        zval* row;
        ZEND_HASH_FOREACH_VAL(rows, row) {
            ZVAL_DEREF(row);
            if (Z_TYPE_P(row) == IS_ARRAY) writeRow(Z_ARRVAL_P(row));
            else ++at.row;
        }
        ZEND_HASH_FOREACH_END();
    });
}

ZEND_METHOD(SharpExcel_Worksheet, toArray) {
    SHARPEXCEL_SHEET;
    zend_string* rangeText;
    zval* nullValue = nullptr;
    sharpexcel_bool calculate = 1, format = 1, cellKeys = 0;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|zbbb", &rangeText, &nullValue, &calculate, &format, &cellKeys) ==
        FAILURE)
        return;
    if (nullValue) ZVAL_DEREF(nullValue);
    run(return_value, owner, Use::Change, [&] {
        const Busy busy(owner);
        const Worksheet& sheet = resolve(object);
        CellRange range = CellRange::parse(viewOf(rangeText));
        if (range.isWholeColumns()) range.last.row = std::max(sheet.getHighestRow(), 1u);
        if (range.isWholeRows()) range.last.column = std::max(sheet.getHighestColumnIndex(), 1u);
        const std::uint32_t width = range.columnCount();
        const FormatOptions& options = sheet.getWorkbook().getFormatOptions();

        requireArraySpace(range.rowCount(), width, cellKeys != 0);

        std::vector<std::string> letters;
        if (cellKeys) {
            for (std::uint32_t c = 0; c < width; ++c) letters.push_back(columnLetter(range.first.column + c));
        }
        ArrayOut rows(return_value, range.rowCount());
        std::vector<CellValue> line(width);
        const HashTable* firstRow = nullptr;  // the column letters ("A", "B"...) are strings shared by all rows
        detail::Poll poll;
        const auto filled = sheet.rows(range.first.row, range.last.row);
        auto next = filled.begin();
        for (std::uint32_t r = 0; r < range.rowCount(); ++r) {
            const std::uint32_t number = range.first.row + r;
            poll(width);
            std::fill(line.begin(), line.end(), CellValue());
            if (next != filled.end() && (*next).getRowIndex() == number) {
                const auto cells = *next;
                for (auto it = cells.from(range.first.column);
                    it != cells.end() && it->getColumn() <= range.last.column; ++it) {
                    CellValue value = shown(*it, calculate != 0, format != 0, options);
                    // Formulas and errors are passed to PHP as text.
                    line[it->getColumn() - range.first.column] = value.isFormula() || value.isError()
                        ? CellValue(std::string(value.toString()))
                        : std::move(value);
                }
                ++next;
            }
            zval* const out = rows.slot(static_cast<zend_ulong>(cellKeys ? number : r));
            protect([&] {
                array_init_size(out, width);
                HashTable* const table = Z_ARRVAL_P(out);
                for (std::uint32_t c = 0; c < width; ++c) {
                    zval item;
                    fill(&item, line[c], nullValue);
                    if (!cellKeys) zend_hash_next_index_insert_new(table, &item);
                    else if (firstRow) zend_hash_add_new(table, firstRow->arData[c].key, &item);
                    else zend_hash_str_add_new(table, letters[c].data(), letters[c].size(), &item);
                }
                if (cellKeys && !firstRow) firstRow = table;
            });
        }
    });
}

// --- Styles --------------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Worksheet, getStyle) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        const Workbook& book = sheet.getWorkbook();
        sharpexcel_php::setStyle(
            return_value, book.getStyleByIndex(sheet.getEffectiveStyleIndex(CellAddress::parse(viewOf(cell)))), book);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, applyStyle) {
    SHARPEXCEL_SHEET;
    zend_string* ranges;
    zval* style;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sa", &ranges, &style) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        Style checked;
        sharpexcel_php::applyStyle(checked, style, 15);  // detect an invalid value before any cell is changed
        sheet.getStyle(rangesOf(viewOf(ranges))).modifyWithEdges([&](Style& s, unsigned edges) {
            sharpexcel_php::applyStyle(s, style, edges);
        });
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setStyle) {
    SHARPEXCEL_SHEET;
    zend_string* ranges;
    zval* style;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sa", &ranges, &style) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        const Style base = sheet.getWorkbook().getStyleByIndex(0);
        Style checked;
        sharpexcel_php::applyStyle(checked, style, 15);
        sheet.getStyle(rangesOf(viewOf(ranges))).modifyWithEdges([&](Style& s, unsigned edges) {
            s = base;
            sharpexcel_php::applyStyle(s, style, edges);
        });
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getStyleIndex) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read,
        [&] { ZVAL_LONG(return_value, resolve(object).getEffectiveStyleIndex(CellAddress::parse(viewOf(cell)))); });
}

ZEND_METHOD(SharpExcel_Worksheet, setStyleIndex) {
    SHARPEXCEL_SHEET;
    zend_string* ranges;
    zend_long index;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sl", &ranges, &index) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        if (index < 0 || index > INT_MAX) throw Exception("Style index out of range: " + std::to_string(index));
        const Style style = sheet.getWorkbook().getStyleByIndex(static_cast<std::uint32_t>(index));
        sheet.getStyle(rangesOf(viewOf(ranges))).apply(style);
    });
}

// --- Rows and columns ---------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Worksheet, getRows) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ArrayOut rows(return_value);
        for (const auto& [index, row] : sheet.getRowDimensions())
            setRowInfo(rows.slot(static_cast<zend_ulong>(index)), row);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getRow) {
    SHARPEXCEL_SHEET;
    zend_long row;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &row) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& rows = resolve(object).getRowDimensions();
        const auto found = rows.find(rowIn(row));
        setRowInfo(return_value, found == rows.end() ? RowDimension() : found->second);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setRow) {
    SHARPEXCEL_SHEET;
    zend_long row;
    zval* values;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "la", &row, &values) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        applyRowInfo(sheet.getRowDimension(rowIn(row)), values, sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getColumns) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ArrayOut columns(return_value);
        for (const auto& [index, column] : sheet.getColumnDimensions())
            setColumnInfo(columns.slot(static_cast<zend_ulong>(index)), column);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getColumn) {
    SHARPEXCEL_SHEET;
    zend_long column;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &column) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& columns = resolve(object).getColumnDimensions();
        const auto found = columns.find(columnIn(column));
        setColumnInfo(return_value, found == columns.end() ? ColumnDimension() : found->second);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setColumn) {
    SHARPEXCEL_SHEET;
    zend_long column;
    zval* values;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "la", &column, &values) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        applyColumnInfo(sheet.getColumnDimension(columnIn(column)), values, sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, calculateColumnWidths) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const Busy busy(owner);
        resolve(object).calculateColumnWidths();
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getMerges) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& merges = resolve(object).getMergedCells();
        ListOut list(return_value, merges.size());
        for (const CellRange& range : merges) list.text(range.toString());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getMerge) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const CellRange* range = resolve(object).getMergedRange(CellAddress::parse(viewOf(cell)));
        setText(return_value, range ? range->toString() : std::string());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, merge) {
    SHARPEXCEL_SHEET;
    zend_string* range;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &range) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] { resolve(object).mergeCells(viewOf(range)); });
}

ZEND_METHOD(SharpExcel_Worksheet, unmerge) {
    SHARPEXCEL_SHEET;
    zend_string* range;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &range) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] { resolve(object).unmergeCells(viewOf(range)); });
}

// --- Settings and attached objects
// --------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Worksheet, get) {
    SHARPEXCEL_SHEET;
    zend_string* group;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &group) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] { getSheetSettings(return_value, resolve(object), viewOf(group)); });
}

ZEND_METHOD(SharpExcel_Worksheet, set) {
    SHARPEXCEL_SHEET;
    zend_string* group;
    zval* values;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sa", &group, &values) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] { setSheetSettings(resolve(object), viewOf(group), values); });
}

namespace {
void setLink(ArrayOut out, const Hyperlink& link) {
    out.text("url", link.url);
    out.text("tooltip", link.tooltip);
}
}  // namespace

ZEND_METHOD(SharpExcel_Worksheet, getHyperlinks) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ArrayOut links(return_value);
        for (const auto& [cell, link] : sheet.getHyperlinks()) setLink(links.array(cell.toString().c_str(), 2), link);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getHyperlink) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &cell) == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& links = resolve(object).getHyperlinks();
        const auto found = links.find(CellAddress::parse(viewOf(cell)));
        if (found != links.end()) setLink(ArrayOut(return_value, 2), found->second);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setHyperlink) {
    SHARPEXCEL_SHEET;
    zend_string *cell, *url, *tooltip = nullptr;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "SS|S", &cell, &url, &tooltip) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        resolve(object).setHyperlink(
            viewOf(cell), {std::string(viewOf(url)), tooltip ? std::string(viewOf(tooltip)) : std::string()});
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getComments) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ArrayOut comments(return_value);
        for (const auto& [cell, comment] : sheet.getComments())
            sharpexcel_php::setComment(comments.slot(cell.toString().c_str()), comment, sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setComment) {
    SHARPEXCEL_SHEET;
    zend_string* cell;
    zval* comment;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sa!", &cell, &comment) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        Worksheet& sheet = resolve(object);
        const CellAddress at = CellAddress::parse(viewOf(cell));
        if (comment) sheet.getComments()[at] = commentOf(comment);
        else sheet.getComments().erase(at);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getValidations) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& validations = resolve(object).getDataValidations();
        ListOut list(return_value, validations.size());
        for (const auto& [ranges, validation] : validations) setValidation(list.slot(), ranges, validation);
    });
}

namespace {
/// The new list replaces the old one only after all of it has been converted.
template <class List, class F>
void replaceAll(List& target, HashTable* items, F&& convert) {
    List converted;
    zval* item;
    ZEND_HASH_FOREACH_VAL(items, item) {
        ZVAL_DEREF(item);
        converted.push_back(convert(static_cast<const zval*>(item)));
    }
    ZEND_HASH_FOREACH_END();
    target = std::move(converted);
}
}  // namespace

ZEND_METHOD(SharpExcel_Worksheet, setValidations) {
    SHARPEXCEL_SHEET;
    HashTable* list;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "h", &list) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        replaceAll(resolve(object).getDataValidations(), list, [](const zval* item) {
            std::string ranges;
            ArrayIn(item, "validation").read("ranges", ranges);
            return std::make_pair(rangesOf(ranges), validationOf(item));
        });
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getConditionals) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ListOut list(return_value, sheet.getConditionalFormats().size());
        for (const ConditionalFormat& format : sheet.getConditionalFormats())
            setConditional(list.slot(), format, sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setConditionals) {
    SHARPEXCEL_SHEET;
    HashTable* list;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "h", &list) == FAILURE) return;
    run(return_value, owner, Use::Change,
        [&] { replaceAll(resolve(object).getConditionalFormats(), list, conditionalOf); });
}

ZEND_METHOD(SharpExcel_Worksheet, getAutoFilter) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& filter = resolve(object).getAutoFilter();
        if (filter) setFilter(return_value, *filter);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setAutoFilter) {
    SHARPEXCEL_SHEET;
    zval* filter;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "a!", &filter) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        if (filter) applyFilter(resolve(object), filter);
        else resolve(object).getAutoFilter().reset();
    });
}

ZEND_METHOD(SharpExcel_Worksheet, applyAutoFilter) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const Busy busy(owner);
        resolve(object).applyAutoFilter();
    });
}

ZEND_METHOD(SharpExcel_Worksheet, getDrawings) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const auto& drawings = resolve(object).getDrawings();
        ListOut list(return_value, drawings.size());
        for (const Drawing& drawing : drawings) setDrawing(list.slot(), drawing);
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setDrawings) {
    SHARPEXCEL_SHEET;
    HashTable* list;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "h", &list) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] { replaceAll(resolve(object).getDrawings(), list, drawingOf); });
}

ZEND_METHOD(SharpExcel_Worksheet, getCharts) {
    SHARPEXCEL_SHEET;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, owner, Use::Read, [&] {
        const Worksheet& sheet = resolve(object);
        ListOut list(return_value, sheet.getCharts().size());
        for (const Chart& chart : sheet.getCharts()) setChart(list.slot(), chart, sheet.getWorkbook());
    });
}

ZEND_METHOD(SharpExcel_Worksheet, setCharts) {
    SHARPEXCEL_SHEET;
    HashTable* list;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "h", &list) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] { replaceAll(resolve(object).getCharts(), list, chartOf); });
}

// --- Structural changes
// ---------------------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Worksheet, insertRows) {
    SHARPEXCEL_SHEET;
    zend_long before, count = 1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l|l", &before, &count) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const auto at = rowIn(before);
        resolve(object).insertNewRowBefore(at, numberIn(count, kMaxRow, "Row count"));
    });
}

ZEND_METHOD(SharpExcel_Worksheet, removeRows) {
    SHARPEXCEL_SHEET;
    zend_long first, count = 1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l|l", &first, &count) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const auto at = rowIn(first);
        resolve(object).removeRow(at, numberIn(count, kMaxRow, "Row count"));
    });
}

ZEND_METHOD(SharpExcel_Worksheet, insertColumns) {
    SHARPEXCEL_SHEET;
    zend_long before, count = 1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l|l", &before, &count) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const std::string at = columnLetter(columnIn(before));
        resolve(object).insertNewColumnBefore(at, numberIn(count, kMaxColumn, "Column count"));
    });
}

ZEND_METHOD(SharpExcel_Worksheet, removeColumns) {
    SHARPEXCEL_SHEET;
    zend_long first, count = 1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l|l", &first, &count) == FAILURE) return;
    run(return_value, owner, Use::Change, [&] {
        const std::string at = columnLetter(columnIn(first));
        resolve(object).removeColumn(at, numberIn(count, kMaxColumn, "Column count"));
    });
}
