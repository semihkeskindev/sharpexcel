// Methods of SharpExcel\Workbook.
#include <algorithm>
#include <climits>

#include "convert.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

using namespace sharpexcel;
using namespace sharpexcel_php;

namespace {

int indexOf(zend_long index) {
    if (index < 0 || index > INT_MAX) throw Exception("Index out of range: " + std::to_string(index));
    return static_cast<int>(index);
}

/// -1 and anything beyond the end: append.
int positionOf(zend_long index) noexcept { return index < 0 || index > INT_MAX ? -1 : static_cast<int>(index); }

/// A sheet of this workbook; nullptr if no handle was given.
Worksheet* sheetIn(BookObject* book, zval* sheet) {
    if (!sheet || Z_TYPE_P(sheet) != IS_OBJECT) return nullptr;
    SheetObject* const object = sheetOf(Z_OBJ_P(sheet));
    Worksheet& found = resolve(object);
    if (ownerOf(object) != book) throw Exception("The worksheet belongs to another workbook");
    return &found;
}

char singleByte(const std::string& s, const char* what) {
    if (s.size() != 1) throw Exception(std::string(what) + " must be a single-byte character");
    return s[0];
}

FileFormat formatOf(const zend_string* data, const zend_string* format) {
    const bool named = format && ZSTR_LEN(format) != 0;
    const FileFormat type = named ? IOFactory::formatFromName(viewOf(format)) : IOFactory::identifyData(viewOf(data));
    if (type == FileFormat::Unknown)
        throw ReaderException(
            named ? "Unknown file format: '" + std::string(viewOf(format)) + "'" : "Unrecognised file format");
    return type;
}

/// csv: convert => "data"
bool dataRules(const ArrayIn& options) {
    const zval* convert = options.find("convert");
    return convert && Z_TYPE_P(convert) == IS_STRING && viewOf(Z_STR_P(convert)) == "data";
}

void applyReaderOptions(Reader& reader, const ArrayIn& options, zval* filter) {
    bool dataOnly = false;
    if (options.read("dataOnly", dataOnly)) reader.setReadDataOnly(dataOnly);
    if (const zval* sheets = options.find("sheets"); sheets && Z_TYPE_P(sheets) == IS_ARRAY) {
        std::vector<std::string> names;
        zval* item;
        ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(sheets), item) { names.push_back(textOf(item)); }
        ZEND_HASH_FOREACH_END();
        reader.setLoadSheetsOnly(std::move(names));
    }
    if (const zval* limit = options.find("maxExpandedSize"); limit && Z_TYPE_P(limit) != IS_NULL) {
        const zend_long bytes = integerOf(limit);
        if (bytes <= 0) throw Exception("maxExpandedSize must be positive");
        reader.setMaxExpandedSize(static_cast<std::uint64_t>(bytes));
    }
    if (Z_TYPE_P(filter) != IS_UNDEF) {
        reader.setReadFilter([filter](std::uint32_t column, std::uint32_t row, const std::string& sheet) {
            zval arguments[3], result;
            ZVAL_LONG(&arguments[0], column);
            ZVAL_LONG(&arguments[1], row);
            setText(&arguments[2], sheet);
            call(filter, arguments, 3, &result);
            const bool wanted = zend_is_true(&result);
            protect([&] { zval_ptr_dtor(&result); });
            return wanted;
        });
    }
    if (auto* csv = dynamic_cast<CsvReader*>(&reader)) {
        std::string s;
        bool convert = true;
        if (options.read("delimiter", s) && !s.empty()) csv->setDelimiter(singleByte(s, "Delimiter"));
        if (options.read("enclosure", s)) csv->setEnclosure(s.empty() ? '\0' : singleByte(s, "Enclosure"));
        if (options.read("encoding", s)) csv->setInputEncoding(s);
        if (options.read("locale", s)) csv->setLocale(s);
        if (dataRules(options)) csv->setConvertValues(false);
        else if (options.read("convert", convert)) csv->setConvertValues(convert);
    }
}

/// Options that are applied after reading.
void finishReading(Workbook& book, FileFormat format, const ArrayIn& options) {
    bool emptyCells = true;
    options.read("emptyCells", emptyCells);
    const bool convert = format == FileFormat::Csv && dataRules(options);
    if (!convert && emptyCells) return;
    detail::Poll poll;
    for (std::size_t i = 0; i < book.getSheetCount(); ++i) {
        Worksheet& sheet = book.getSheet(i);
        std::vector<CellAddress> empty;
        for (const auto& row : sheet.rows()) {
            for (Cell& cell : row) {
                poll();
                if (convert && cell.getValue().isString()) {
                    if (const auto number = numericText(cell.getValue().string()))
                        cell.setValueExplicit(*number, DataType::Number);
                }
                if (!emptyCells && cell.getValue().isNull()) empty.push_back(cell.getAddress());
            }
        }
        for (const CellAddress& at : empty) sheet.removeCell(at.toString());
    }
}

void applyWriterOptions(Writer& writer, const ArrayIn& options) {
    bool on = false;
    int sheet = 0;
    std::string s;
    if (options.read("calculate", on)) writer.setPreCalculateFormulas(on);
    if (auto* csv = dynamic_cast<CsvWriter*>(&writer)) {
        if (options.read("locale", s) && !s.empty()) csv->setLocale(s);
        if (options.read("delimiter", s) && !s.empty()) csv->setDelimiter(singleByte(s, "Delimiter"));
        if (options.read("enclosure", s)) csv->setEnclosure(s.empty() ? '\0' : singleByte(s, "Enclosure"));
        if (options.read("encloseAll", on)) csv->setEncloseAll(on);
        if (options.read("separatorLine", on)) csv->setSeparatorLine(on);
        if (options.read("lineEnding", s)) csv->setLineEnding(s);
        if (options.read("bom", on)) csv->setUseBom(on);
        if (options.read("encoding", s) && !s.empty()) csv->setOutputEncoding(s);
        if (options.read("decimalSeparator", s) && !s.empty())
            csv->setDecimalSeparator(singleByte(s, "Decimal separator"));
        if (options.read("formatted", on)) csv->setFormatValues(on);
        if (options.read("escapeFormulas", on)) csv->setEscapeFormulas(on);
        if (options.read("sheet", sheet)) csv->setSheetIndex(sheet);
    }
    if (auto* html = dynamic_cast<HtmlWriter*>(&writer)) {
        if (options.read("sheet", sheet)) html->setSheetIndex(sheet);
        if (options.read("fragment", on)) html->setFragment(on);
    }
}

/// An element of the options array; copied so that it can be kept in the frame of the method.
void copyOption(zval* target, HashTable* options, const char* key) {
    ZVAL_UNDEF(target);
    zval* const found = options ? zend_hash_str_find(options, key, std::strlen(key)) : nullptr;
    if (found && Z_TYPE_P(found) != IS_NULL) ZVAL_COPY_DEREF(target, found);
}

HashTable* orEmpty(HashTable* options) { return options ? options : const_cast<HashTable*>(&zend_empty_array); }

// --- Custom functions ------------------------------------------------------------------------------

/// A single value is passed as a scalar, a range as an array of rows.
void setArgument(zval* out, const CellArray& argument) {
    if (argument.rows == 1 && argument.columns == 1) return setValue(out, argument.values[0]);
    ListOut rows(out, argument.rows);
    for (std::uint32_t r = 0; r < argument.rows; ++r) {
        ListOut row(rows.slot(), argument.columns);
        for (std::uint32_t c = 0; c < argument.columns; ++c) setValue(row.slot(), argument.at(r, c));
    }
}

CellValue callFunction(BookObject* object, std::size_t slot, const std::vector<CellArray>& arguments) {
    struct Arguments {
        std::vector<zval> items;
        explicit Arguments(std::size_t count) : items(count) {
            for (zval& item : items) ZVAL_NULL(&item);
        }
        ~Arguments() {
            for (zval& item : items) zval_ptr_dtor(&item);  // only the arrays we created
        }
    } values(arguments.size());
    for (std::size_t i = 0; i < arguments.size(); ++i) setArgument(&values.items[i], arguments[i]);
    zval result;
    {
        std::vector<zval> given = values.items;
        for (zval& item : values.items) ZVAL_NULL(&item);  // call() owns it now
        call(&require(object).callables[slot], given.data(), static_cast<std::uint32_t>(given.size()), &result);
    }
    CellValue value;
    bool scalar = true;
    switch (Z_TYPE(result)) {
        case IS_NULL:
        case IS_UNDEF: break;
        case IS_TRUE: value = true; break;
        case IS_FALSE: value = false; break;
        case IS_LONG:
        case IS_DOUBLE: value = numberOf(&result); break;
        case IS_STRING: {
            const std::string_view s = viewOf(Z_STR(result));
            if (const auto code = !s.empty() && s[0] == '#' ? parseErrorText(s) : std::nullopt) value = *code;
            else value = s;
            break;
        }
        default: scalar = false;
    }
    protect([&] { zval_ptr_dtor(&result); });  // if it is an object, its destructor may run PHP code
    if (EG(exception)) throw PhpException();
    if (!scalar) throw CalculationException("Custom functions must return a scalar value");
    return value;
}

}  // namespace

#define SHARPEXCEL_BOOK BookObject* const object = bookOf(Z_OBJ_P(ZEND_THIS))

ZEND_METHOD(SharpExcel_Workbook, __construct) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(nullptr, object, Use::Change, [&] {
        if (object->book) throw Exception("The workbook has already been constructed");
        object->book = new Book(std::make_unique<Workbook>());
    });
}

ZEND_METHOD(SharpExcel_Workbook, setExceptionClasses) {
    SHARPEXCEL_BOOK;
    HashTable* classes;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "h", &classes) == FAILURE) return;
    static const char* const kNames[kFailures] = {"general", "reader", "writer", "calculation", "memory"};
    zend_class_entry* found[kFailures] = {};
    for (std::size_t i = 0; i < kFailures; ++i) {
        zval* const name = zend_hash_str_find_deref(classes, kNames[i], std::strlen(kNames[i]));
        if (!name || Z_TYPE_P(name) == IS_NULL) continue;
        zend_class_entry* const type =
            Z_TYPE_P(name) == IS_STRING ? zend_lookup_class(Z_STR_P(name)) : nullptr;  // autoloading may run PHP code
        if (EG(exception)) return;
        if (!type || !instanceof_function(type, exceptionClass) ||
            (type->ce_flags & (ZEND_ACC_EXPLICIT_ABSTRACT_CLASS | ZEND_ACC_IMPLICIT_ABSTRACT_CLASS))) {
            zend_throw_exception(
                exceptionClass, "Exception classes must be concrete subclasses of SharpExcel\\Exception", 0);
            return;
        }
        found[i] = type;
    }
    std::memcpy(object->exceptions, found, sizeof found);
}

ZEND_METHOD(SharpExcel_Workbook, fromString) {
    zend_string *data, *format = nullptr;
    HashTable* options = nullptr;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|Sh", &data, &format, &options) == FAILURE) return;
    zval filter;
    copyOption(&filter, options, "filter");
    if (Z_TYPE(filter) != IS_UNDEF && !zend_is_callable(&filter, 0, nullptr)) {
        zval_ptr_dtor(&filter);
        zend_throw_exception(exceptionClass, "The filter option must be a valid callback", 0);
        return;
    }
    run(return_value, nullptr, Use::Read, [&] {
        const FileFormat type = formatOf(data, format);
        const std::unique_ptr<Reader> reader = IOFactory::createReader(type);
        const ArrayIn how(orEmpty(options));
        applyReaderOptions(*reader, how, &filter);
        auto book = std::make_unique<Book>(reader->loadFromMemory(viewOf(data)));
        finishReading(*book->workbook, type, how);
        protect([&] { object_init_ex(return_value, workbookClass); });
        bookOf(Z_OBJ_P(return_value))->book = book.release();
    });
    zval_ptr_dtor(&filter);
}

ZEND_METHOD(SharpExcel_Workbook, toString) {
    SHARPEXCEL_BOOK;
    zend_string* format;
    HashTable* options = nullptr;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|h", &format, &options) == FAILURE) return;
    run(return_value, object, Use::Change, [&] {
        const Busy busy(object);
        const FileFormat type = IOFactory::formatFromName(viewOf(format));
        if (type == FileFormat::Unknown)
            throw WriterException("Unknown file format: '" + std::string(viewOf(format)) + "'");
        const std::unique_ptr<Writer> writer = IOFactory::createWriter(*require(object).workbook, type);
        applyWriterOptions(*writer, ArrayIn(orEmpty(options)));
        setText(return_value, writer->saveToMemory());
    });
}

ZEND_METHOD(SharpExcel_Workbook, identify) {
    zend_string* data;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &data) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        static constexpr std::string_view kNames[] = {"", "Xlsx", "Xls", "Ods", "Csv", "Html"};
        setText(return_value, kNames[static_cast<std::size_t>(IOFactory::identifyData(viewOf(data)))]);
    });
}

ZEND_METHOD(SharpExcel_Workbook, sheetNames) {
    zend_string *data, *format = nullptr;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|S", &data, &format) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        const std::vector<std::string> names =
            IOFactory::createReader(formatOf(data, format))->listWorksheetNamesFromMemory(viewOf(data));
        ListOut list(return_value, names.size());
        for (const std::string& name : names) list.text(name);
    });
}

// --- Sheets -------------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Workbook, getSheetCount) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, object, Use::Read,
        [&] { ZVAL_LONG(return_value, static_cast<zend_long>(require(object).workbook->getSheetCount())); });
}

ZEND_METHOD(SharpExcel_Workbook, getSheet) {
    SHARPEXCEL_BOOK;
    zend_long index;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &index) == FAILURE) return;
    run(return_value, object, Use::Read,
        [&] { makeSheet(return_value, object, require(object).workbook->getSheet(indexOf(index))); });
}

ZEND_METHOD(SharpExcel_Workbook, findSheet) {
    SHARPEXCEL_BOOK;
    zend_string* title;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &title) == FAILURE) return;
    run(return_value, object, Use::Read, [&] {
        if (Worksheet* sheet = require(object).workbook->getSheetByName(viewOf(title)))
            makeSheet(return_value, object, *sheet);
    });
}

ZEND_METHOD(SharpExcel_Workbook, createSheet) {
    SHARPEXCEL_BOOK;
    zend_string* title = nullptr;
    zend_long index = -1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "|Sl", &title, &index) == FAILURE) return;
    run(return_value, object, Use::Change, [&] {
        Workbook& book = *require(object).workbook;
        makeSheet(return_value, object,
            book.createSheet(title ? std::string(viewOf(title)) : std::string(), positionOf(index)));
    });
}

ZEND_METHOD(SharpExcel_Workbook, copySheet) {
    SHARPEXCEL_BOOK;
    zval* source;
    zend_string* title = nullptr;
    zend_long index = -1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "O|Sl", &source, worksheetClass, &title, &index) == FAILURE) return;
    run(return_value, object, Use::Change, [&] {
        const Worksheet& from = resolve(sheetOf(Z_OBJ_P(source)));
        Workbook& book = *require(object).workbook;
        makeSheet(return_value, object,
            book.copySheet(from, title ? std::string(viewOf(title)) : std::string(), positionOf(index)));
    });
}

ZEND_METHOD(SharpExcel_Workbook, removeSheet) {
    SHARPEXCEL_BOOK;
    zend_long index;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &index) == FAILURE) return;
    run(return_value, object, Use::Change, [&] {
        Book& book = require(object);
        const Worksheet& sheet = book.workbook->getSheet(indexOf(index));
        if (book.workbook->getSheetCount() > 1)
            book.forget(sheet);  // the last one cannot be deleted; the exception is thrown below
        book.workbook->removeSheetByIndex(indexOf(index));
    });
}

ZEND_METHOD(SharpExcel_Workbook, moveSheet) {
    SHARPEXCEL_BOOK;
    zend_long from, to;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "ll", &from, &to) == FAILURE) return;
    run(return_value, object, Use::Change, [&] { require(object).workbook->moveSheet(indexOf(from), indexOf(to)); });
}

ZEND_METHOD(SharpExcel_Workbook, getActiveSheetIndex) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, object, Use::Read,
        [&] { ZVAL_LONG(return_value, static_cast<zend_long>(require(object).workbook->getActiveSheetIndex())); });
}

ZEND_METHOD(SharpExcel_Workbook, setActiveSheetIndex) {
    SHARPEXCEL_BOOK;
    zend_long index;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &index) == FAILURE) return;
    run(return_value, object, Use::Change, [&] { require(object).workbook->setActiveSheetIndex(indexOf(index)); });
}

// --- Names and settings ------------------------------------------------------------------------------------

namespace {
void setName(ArrayOut out, const DefinedName& name, const Workbook& book) {
    out.text("name", name.name);
    out.text("formula", name.formula);
    if (name.scope) out.integer("scope", static_cast<zend_long>(book.getIndex(*name.scope)));
    else out.null("scope");
    out.boolean("hidden", name.hidden);
    out.text("comment", name.comment);
}
}  // namespace

ZEND_METHOD(SharpExcel_Workbook, getNames) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, object, Use::Read, [&] {
        const Workbook& book = *require(object).workbook;
        ListOut names(return_value, book.getDefinedNames().size());
        for (const DefinedName& name : book.getDefinedNames()) setName(names.array(5), name, book);
    });
}

ZEND_METHOD(SharpExcel_Workbook, getName) {
    SHARPEXCEL_BOOK;
    zend_string* name;
    zval* scope = nullptr;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|O!", &name, &scope, worksheetClass) == FAILURE) return;
    run(return_value, object, Use::Read, [&] {
        const Workbook& book = *require(object).workbook;
        const DefinedName* found = book.getDefinedName(viewOf(name), sheetIn(object, scope));
        if (found) setName(ArrayOut(return_value, 5), *found, book);
    });
}

ZEND_METHOD(SharpExcel_Workbook, setName) {
    SHARPEXCEL_BOOK;
    zend_string *name, *formula, *comment = nullptr;
    zval* scope = nullptr;
    sharpexcel_bool hidden = 0;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "SS|O!bS", &name, &formula, &scope, worksheetClass, &hidden, &comment) ==
        FAILURE)
        return;
    run(return_value, object, Use::Change, [&] {
        DefinedName added{std::string(viewOf(name)), std::string(viewOf(formula)), sheetIn(object, scope), hidden != 0};
        if (comment) added.comment = viewOf(comment);
        require(object).workbook->addDefinedName(std::move(added));
    });
}

ZEND_METHOD(SharpExcel_Workbook, removeName) {
    SHARPEXCEL_BOOK;
    zend_string* name;
    zval* scope = nullptr;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|O!", &name, &scope, worksheetClass) == FAILURE) return;
    run(return_value, object, Use::Change,
        [&] { require(object).workbook->removeDefinedName(viewOf(name), sheetIn(object, scope)); });
}

ZEND_METHOD(SharpExcel_Workbook, get) {
    SHARPEXCEL_BOOK;
    zend_string* group;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &group) == FAILURE) return;
    run(return_value, object, Use::Read,
        [&] { getBookSettings(return_value, *require(object).workbook, viewOf(group)); });
}

ZEND_METHOD(SharpExcel_Workbook, set) {
    SHARPEXCEL_BOOK;
    zend_string* group;
    zval* values;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sa", &group, &values) == FAILURE) return;
    run(return_value, object, Use::Change, [&] { setBookSettings(*require(object).workbook, viewOf(group), values); });
}

// --- Styles
// ----------------------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Workbook, getDefaultStyle) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, object, Use::Read, [&] {
        const Workbook& book = *require(object).workbook;
        setStyle(return_value, book.getStyleByIndex(0), book);
    });
}

ZEND_METHOD(SharpExcel_Workbook, applyDefaultStyle) {
    SHARPEXCEL_BOOK;
    zval* style;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "a", &style) == FAILURE) return;
    run(return_value, object, Use::Change, [&] {
        Workbook& book = *require(object).workbook;
        Style changed = book.getStyleByIndex(0);
        applyStyle(changed, style, 15);
        book.getDefaultStyle().apply(changed);
        book.touch();
    });
}

ZEND_METHOD(SharpExcel_Workbook, getStyleCount) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, object, Use::Read,
        [&] { ZVAL_LONG(return_value, static_cast<zend_long>(require(object).workbook->getStyleCount())); });
}

ZEND_METHOD(SharpExcel_Workbook, getStyleByIndex) {
    SHARPEXCEL_BOOK;
    zend_long index;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "l", &index) == FAILURE) return;
    run(return_value, object, Use::Read, [&] {
        const Workbook& book = *require(object).workbook;
        setStyle(return_value, book.getStyleByIndex(static_cast<std::uint32_t>(indexOf(index))), book);
    });
}

// --- Calculation
// ----------------------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Workbook, calculate) {
    SHARPEXCEL_BOOK;
    zend_string *formula, *cell = nullptr;
    zval* sheet = nullptr;
    sharpexcel_bool asArray = 0;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S|O!Sb", &formula, &sheet, worksheetClass, &cell, &asArray) == FAILURE)
        return;
    run(return_value, object, Use::Change, [&] {
        const Busy busy(object);
        Workbook& book = *require(object).workbook;
        const Worksheet* where = sheetIn(object, sheet);
        if (!where) where = &book.getActiveSheet();
        const CellAddress at = cell ? CellAddress::parse(viewOf(cell)) : CellAddress{};
        if (!asArray) return setValue(return_value, book.getCalculation().calculate(viewOf(formula), *where, at));
        const CellArray result = book.getCalculation().calculateArray(viewOf(formula), *where, at);
        requireArraySpace(result.rows, result.columns, false);
        ListOut rows(return_value, result.rows);
        for (std::uint32_t r = 0; r < result.rows; ++r) {
            ListOut row(rows.slot(), result.columns);
            for (std::uint32_t c = 0; c < result.columns; ++c) setValue(row.slot(), result.at(r, c));
        }
    });
}

ZEND_METHOD(SharpExcel_Workbook, clearCalculationCache) {
    SHARPEXCEL_BOOK;
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, object, Use::Change, [&] { require(object).workbook->getCalculation().clearCache(); });
}

ZEND_METHOD(SharpExcel_Workbook, registerFunction) {
    SHARPEXCEL_BOOK;
    zend_string* name;
    zval* callable;
    zend_long least = 0, most = -1;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "Sz|ll", &name, &callable, &least, &most) == FAILURE) return;
    if (!zend_is_callable(callable, 0, nullptr)) {
        zend_throw_exception(exceptionClass, "SharpExcel\\Workbook::registerFunction() expects a valid callback", 0);
        return;
    }
    zval replaced;
    ZVAL_UNDEF(&replaced);
    run(return_value, object, Use::Change, [&] {
        Book& book = require(object);
        const std::string_view given = viewOf(name);
        const auto letter = [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' ||
                static_cast<unsigned char>(c) >= 0x80;
        };
        const auto part = [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '.'; };
        if (given.empty() || given.size() > 255 || !letter(given[0]) || !std::all_of(given.begin(), given.end(), part))
            throw Exception("Invalid function name: '" + std::string(given) + "'");
        if (least < 0 || least > 255 || most < -1 || most > 255 || (most != -1 && most < least))
            throw Exception("Invalid number of arguments");
        const std::string key = text::upper(given);
        const auto known = book.functions.find(key);
        const std::size_t slot = known != book.functions.end() ? known->second : book.callables.size();
        book.callables.reserve(slot + 1);
        book.workbook->getCalculation().registerFunction(std::string(given), static_cast<int>(least),
            static_cast<int>(most),
            [object, slot](const std::vector<CellArray>& arguments) { return callFunction(object, slot, arguments); });
        if (known != book.functions.end()) {
            ZVAL_COPY_VALUE(&replaced, &book.callables[slot]);
            ZVAL_COPY(&book.callables[slot], callable);
        } else {
            book.callables.emplace_back();
            ZVAL_COPY(&book.callables.back(), callable);
            book.functions.emplace(key, slot);
        }
    });
    zval_ptr_dtor(&replaced);
}

// --- Operations without a workbook
// --------------------------------------------------------------------------------------

ZEND_METHOD(SharpExcel_Workbook, getFunctionNames) {
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        const std::vector<std::string> names = Calculation::getFunctionNames();
        ListOut list(return_value, names.size());
        for (const std::string& name : names) list.text(name);
    });
}

ZEND_METHOD(SharpExcel_Workbook, getFunctionArguments) {
    zend_string* name;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &name) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        const auto counts = Calculation::getFunctionArguments(viewOf(name));
        if (!counts) return;
        ListOut list(return_value, 2);
        ZVAL_LONG(list.slot(), counts->first);
        ZVAL_LONG(list.slot(), counts->second);
    });
}

ZEND_METHOD(SharpExcel_Workbook, translateFormula) {
    zend_string *formula, *locale;
    sharpexcel_bool toEnglish = 0;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "SS|b", &formula, &locale, &toEnglish) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        const auto translate = toEnglish ? Calculation::translateToEnglish : Calculation::translateToLocale;
        setText(return_value, translate(viewOf(formula), viewOf(locale)));
    });
}

ZEND_METHOD(SharpExcel_Workbook, getLocales) {
    if (zend_parse_parameters_none() == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        const std::vector<std::string> locales = Calculation::getLocales();
        ListOut list(return_value, locales.size());
        for (const std::string& code : locales) list.text(code);
    });
}

ZEND_METHOD(SharpExcel_Workbook, formatValue) {
    zval *value, *options = nullptr;
    zend_string* code;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "zS|a", &value, &code, &options) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] {
        ZVAL_DEREF(value);
        const CellValue cell = Z_TYPE_P(value) == IS_STRING ? CellValue(viewOf(Z_STR_P(value))) : valueOf(value, "");
        const FormatOptions how = options ? formatOptionsOf(options, {}) : FormatOptions();
        setText(return_value, NumberFormat::format(cell, viewOf(code), how).text);
    });
}

ZEND_METHOD(SharpExcel_Workbook, isDateFormat) {
    zend_string* code;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &code) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] { ZVAL_BOOL(return_value, NumberFormat::isDate(viewOf(code))); });
}

ZEND_METHOD(SharpExcel_Workbook, hashPassword) {
    zend_string* password;
    if (zend_parse_parameters(ZEND_NUM_ARGS(), "S", &password) == FAILURE) return;
    run(return_value, nullptr, Use::Read, [&] { setText(return_value, sharpexcel::hashPassword(viewOf(password))); });
}
