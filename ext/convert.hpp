// PHP values ↔ C++ structures. Array keys and option values are those of PHPExcel.
#pragma once

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "runtime.hpp"

namespace sharpexcel_php {

// --- Single values ----------------------------------------------------------------------------

inline std::string_view viewOf(const zend_string* s) noexcept { return {ZSTR_VAL(s), ZSTR_LEN(s)}; }

// They accept scalars only; they never run PHP code such as an object's __toString.
std::string textOf(const zval* value);
double numberOf(const zval* value);
zend_long integerOf(const zval* value);
bool truthOf(const zval* value);

/// Writes whole numbers as int and others as float.
void setNumber(zval* out, double value);

/// Creates a Zend string; Bailout if there is not enough memory.
void setText(zval* out, std::string_view text);
/// Cell value → PHP: int or float for a number, text such as "#N/A" for an error, "=..." for a formula, a list
/// of runs for rich text (with fonts only if book is given).
void setValue(zval* out, const sharpexcel::CellValue& value, const sharpexcel::Workbook* book = nullptr);
/// A value from PHP with an explicit type ("s", "n"...). If the type is empty, PHPExcel's default rules apply;
/// "data" means the same rules except that text such as "=..." does not become a formula (for data from
/// untrusted sources).
sharpexcel::CellValue valueOf(const zval* value, std::string_view type);
/// The value of the text if it is a number by the default rule ("007" and numbers longer than 19 digits are
/// not).
std::optional<double> numericText(std::string_view s);
/// Type "auto": also recognizes dates, percentages and booleans according to the locale.
bool isAutomatic(std::string_view type) noexcept;

// --- Arrays ---------------------------------------------------------------------------------------

class ListOut;

/// Writes a PHP array with keys. Nested arrays are attached to their place before they are filled, so if an
/// exception interrupts the work all of them are released together with the return value. While a nested array
/// is being filled, no new elements may be added to its parent (its address could change).
class ArrayOut {
public:
    explicit ArrayOut(zval* out, std::uint32_t size = 8);
    void text(const char* key, std::string_view value);
    void number(const char* key, double value);
    void integer(const char* key, zend_long value);
    void boolean(const char* key, bool value);
    void null(const char* key) { slot(key); }
    /// An element to be filled later; initially null.
    zval* slot(const char* key);
    zval* slot(zend_ulong index);
    ArrayOut array(const char* key, std::uint32_t size = 8) { return ArrayOut(slot(key), size); }
    ListOut list(const char* key, std::size_t size = 0);

private:
    zval* out_;
};

/// Writes a PHP list.
class ListOut {
public:
    explicit ListOut(zval* out, std::size_t size = 0);
    void text(std::string_view value) { setText(slot(), value); }
    zval* slot();
    ArrayOut array(std::uint32_t size = 8) { return ArrayOut(slot(), size); }

private:
    zval* out_;
};

inline ListOut ArrayOut::list(const char* key, std::size_t size) { return ListOut(slot(key), size); }

/// Reads from a PHP array; returns true only for keys that were given.
class ArrayIn {
public:
    explicit ArrayIn(const zval* array, const char* what = "value");
    explicit ArrayIn(HashTable* table) : table_(table) {}
    zval* find(const char* key) const;
    /// Reads the value if it was given and is not null.
    bool read(const char* key, std::string& target) const;
    bool read(const char* key, bool& target) const;
    bool read(const char* key, int& target) const;
    bool read(const char* key, double& target) const;
    HashTable* table() const noexcept { return table_; }

private:
    HashTable* table_;
};

// --- Structures ----------------------------------------------------------------------------------------

void setColor(ArrayOut& out, const char* key, const sharpexcel::Color& color, const sharpexcel::Workbook& book);
void setFont(zval* out, const sharpexcel::Font& font, const sharpexcel::Workbook& book);
void setStyle(zval* out, const sharpexcel::Style& style, const sharpexcel::Workbook& book);
void applyFont(sharpexcel::Font& font, const zval* values);
/// Applies the properties given in the array to the style; edges tells which edges of the range the cell is on.
void applyStyle(sharpexcel::Style& style, const zval* values, unsigned edges);
sharpexcel::DifferentialStyle differentialOf(const zval* values);

void setRichText(zval* out, const sharpexcel::RichText& text, const sharpexcel::Workbook* book);
sharpexcel::RichText richTextOf(const zval* runs);

/// Sheet settings: reads and writes them by group name.
void getSheetSettings(zval* out, sharpexcel::Worksheet& sheet, std::string_view group);
void setSheetSettings(sharpexcel::Worksheet& sheet, std::string_view group, const zval* values);
void getBookSettings(zval* out, sharpexcel::Workbook& book, std::string_view group);
void setBookSettings(sharpexcel::Workbook& book, std::string_view group, const zval* values);

void setRowInfo(zval* out, const sharpexcel::RowDimension& row);
void applyRowInfo(sharpexcel::RowDimension& row, const zval* values, const sharpexcel::Workbook& book);
void setColumnInfo(zval* out, const sharpexcel::ColumnDimension& column);
void applyColumnInfo(sharpexcel::ColumnDimension& column, const zval* values, const sharpexcel::Workbook& book);

void setComment(zval* out, const sharpexcel::Comment& comment, const sharpexcel::Workbook& book);
sharpexcel::Comment commentOf(const zval* values);
void setValidation(
    zval* out, const std::vector<sharpexcel::CellRange>& ranges, const sharpexcel::DataValidation& validation);
sharpexcel::DataValidation validationOf(const zval* values);
void setConditional(zval* out, const sharpexcel::ConditionalFormat& format, const sharpexcel::Workbook& book);
sharpexcel::ConditionalFormat conditionalOf(const zval* values);
void setFilter(zval* out, const sharpexcel::AutoFilter& filter);
void applyFilter(sharpexcel::Worksheet& sheet, const zval* values);
void setDrawing(zval* out, const sharpexcel::Drawing& drawing);
sharpexcel::Drawing drawingOf(const zval* values);
void setChart(zval* out, const sharpexcel::Chart& chart, const sharpexcel::Workbook& book);
sharpexcel::Chart chartOf(const zval* values);

/// "A1:B2 D4" or "A1:B2,D4"
std::vector<sharpexcel::CellRange> rangesOf(std::string_view text);
sharpexcel::FormatOptions formatOptionsOf(const zval* values, sharpexcel::FormatOptions options);

}  // namespace sharpexcel_php
