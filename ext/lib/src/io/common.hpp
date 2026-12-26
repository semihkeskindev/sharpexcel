// Helpers shared by the readers and writers.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/workbook.hpp"
#include "util/guard.hpp"

namespace sharpexcel::io {

/// Adds the sheets of the file, reusing the empty first sheet of the new workbook.
class SheetSet {
public:
    SheetSet(Workbook& workbook, detail::Budget& budget) : workbook_(workbook), budget_(budget) {}
    /// Fixes invalid or repeated names produced by other programs.
    Worksheet& add(const std::string& name);
    bool empty() const noexcept { return count_ == 0; }

private:
    Workbook& workbook_;
    detail::Budget& budget_;
    std::size_t count_ = 0;
    std::map<std::string, int> repeated_;  ///< repeated name → last number given
};

/// The format code and the font name are copied into every style record of the file. Those far beyond Excel's
/// limits (255 and 31 characters) are not used, so that they cannot inflate memory.
std::string usableFormat(std::string code);
std::string usableFontName(std::string name);

/// Excel reports a file as damaged if some texts in it are longer than its own dialogs allow.
inline constexpr std::size_t kMaxFontName = 31;
inline constexpr std::size_t kMaxFormatCode = 255;
inline constexpr std::size_t kMaxMessageTitle = 32;  ///< of data validation
inline constexpr std::size_t kMaxMessage = 255;      ///< of data validation, and the tooltip of a link
inline constexpr std::size_t kMaxHeader = 255;
inline constexpr std::size_t kMaxUrl = 2079;
/// At most `size` characters from the beginning, counted like Excel does (UTF-16 units).
std::string limited(const std::string& text, std::size_t size);
/// The same for a header or footer, without leaving half of a code such as &"Arial,Bold" at the end.
std::string limitedHeader(const std::string& text);

/// The type of a picture is detected from its bytes. The extension in the file is not trusted: it ends up in
/// the data: address of HTML output and in part names inside xlsx.
std::string imageExtension(std::string_view data, std::string_view path);

/// Applies the merges in the file to the sheet without touching cell values. Single-cell ranges and ranges that
/// overlap are skipped (Excel removes them too when repairing).
void setMerges(Worksheet& sheet, std::vector<CellRange> ranges);
/// Areas covered by array formulas.
void setArrays(Worksheet& sheet, std::vector<CellRange> ranges);
/// Sets the state without the "last visible sheet" check; whatever the file says.
void setState(Worksheet& sheet, SheetState state);

/// Print_Area, Print_Titles: "'Sheet 1'!$A$1:$D$20,'Sheet 1'!$F$1:$G$5"
void applyBuiltinName(std::string_view name, const std::string& formula, Worksheet& sheet);

/// A formula with an unclosed parenthesis or quote makes Excel report a damaged file. Instead of producing such
/// a file, throws WriterException naming the cell.
void requireBalanced(const Cell& cell);

/// Encrypted OOXML files are wrapped in an OLE container; give an understandable error.
void rejectEncrypted(std::string_view data);

}  // namespace sharpexcel::io
