// Interprets Excel number format codes: "#,##0.00", "dd.mm.yyyy", "[Red]-0;0"...
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "sharpexcel/style.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {

/// Separators for formatted text and the language of month and day names.
struct FormatOptions {
    std::string decimalSeparator = ".";
    std::string thousandsSeparator = ",";
    std::string language = "en";  ///< en, tr, de, fr, es, it
    bool date1904 = false;
    /// Values are written the way PHP converts them to strings: numbers with the General format are not
    /// squeezed into 11 characters (8690123456789 shows as "8.69012E+12" in Excel), TRUE becomes "1" and FALSE
    /// "". For compatibility with PHPExcel.
    bool phpStyle = false;

    /// "de" → decimal comma, thousands dot, German month names
    static FormatOptions forLanguage(std::string_view language);
};

namespace NumberFormat {

inline constexpr char General[] = "General";
inline constexpr char Text[] = "@";
inline constexpr char Number[] = "0";
inline constexpr char Number00[] = "0.00";
inline constexpr char Comma[] = "#,##0";
inline constexpr char Comma00[] = "#,##0.00";
inline constexpr char Percent[] = "0%";
inline constexpr char Percent00[] = "0.00%";
inline constexpr char Scientific[] = "0.00E+00";
inline constexpr char CurrencyTry[] = "#,##0.00\\ \"₺\"";
inline constexpr char CurrencyUsd[] = "\"$\"#,##0.00";
inline constexpr char CurrencyEur[] = "#,##0.00\\ \"€\"";
inline constexpr char DateDmy[] = "dd.mm.yyyy";
inline constexpr char DateYmd[] = "yyyy-mm-dd";
/// Excel's built-in format 14: it changes with the regional settings of the viewer.
inline constexpr char DateSystem[] = "m/d/yyyy";
inline constexpr char DateLongTurkish[] = "[$-41F]d mmmm yyyy";
inline constexpr char Time[] = "h:mm";
inline constexpr char TimeSeconds[] = "h:mm:ss";
inline constexpr char DateTimeDmy[] = "dd.mm.yyyy hh:mm";
inline constexpr char Duration[] = "[h]:mm:ss";

struct Result {
    std::string text;
    std::optional<Color> color;  ///< if the code contains a color such as [Red]
};

Result format(const CellValue& value, std::string_view code, const FormatOptions& options = {});
std::string toText(double value, std::string_view code, const FormatOptions& options = {});

/// Does the code show a date or a time?
bool isDate(std::string_view code);

/// Table of built-in formats. Returns nullptr for an unknown number and -1 for an unknown code.
const char* builtinCode(int id) noexcept;
int builtinId(std::string_view code) noexcept;

}  // namespace NumberFormat
}  // namespace sharpexcel
