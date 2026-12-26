// Constants and name ↔ enumeration tables shared by the OOXML reader and writer.
#pragma once

#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/style.hpp"
#include "sharpexcel/worksheet.hpp"

namespace sharpexcel::ooxml {

inline constexpr char kMain[] = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
inline constexpr char kRelationships[] = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
inline constexpr char kPackageRelationships[] = "http://schemas.openxmlformats.org/package/2006/relationships";
inline constexpr char kDrawing[] = "http://schemas.openxmlformats.org/drawingml/2006/spreadsheetDrawing";
inline constexpr char kDrawingMain[] = "http://schemas.openxmlformats.org/drawingml/2006/main";
/// The files that Excel saves as "Strict Open XML Spreadsheet" have namespaces of their own.
inline constexpr char kStrict[] = "http://purl.oclc.org/ooxml/";
inline constexpr char kChart[] = "http://schemas.openxmlformats.org/drawingml/2006/chart";

/// Enumeration value = position in the array.
template <class E, std::size_t N>
E fromName(const std::string_view (&names)[N], std::string_view name, E fallback) noexcept {
    for (std::size_t i = 0; i < N; ++i) {
        if (names[i] == name) return static_cast<E>(i);
    }
    return fallback;
}
template <class E, std::size_t N>
std::string_view toName(const std::string_view (&names)[N], E value) noexcept {
    const auto i = static_cast<std::size_t>(value);
    return i < N ? names[i] : names[0];
}

inline constexpr std::string_view kUnderlines[] = {"none", "single", "double", "singleAccounting", "doubleAccounting"};
inline constexpr std::string_view kBorderStyles[] = {"none", "thin", "medium", "dashed", "dotted", "thick", "double",
    "hair", "mediumDashed", "dashDot", "mediumDashDot", "dashDotDot", "mediumDashDotDot", "slantDashDot"};
inline constexpr std::string_view kPatterns[] = {"none", "solid", "mediumGray", "darkGray", "lightGray",
    "darkHorizontal", "darkVertical", "darkDown", "darkUp", "darkGrid", "darkTrellis", "lightHorizontal",
    "lightVertical", "lightDown", "lightUp", "lightGrid", "lightTrellis", "gray125", "gray0625"};
inline constexpr std::string_view kHorizontal[] = {
    "general", "left", "center", "right", "fill", "justify", "centerContinuous", "distributed"};
inline constexpr std::string_view kVertical[] = {"top", "center", "bottom", "justify", "distributed"};
inline constexpr std::string_view kValidationTypes[] = {
    "none", "whole", "decimal", "list", "date", "time", "textLength", "custom"};
inline constexpr std::string_view kOperators[] = {
    "between", "notBetween", "equal", "notEqual", "greaterThan", "lessThan", "greaterThanOrEqual", "lessThanOrEqual"};
inline constexpr std::string_view kErrorStyles[] = {"stop", "warning", "information"};
inline constexpr std::string_view kRuleTypes[] = {"cellIs", "expression", "containsText", "notContainsText",
    "beginsWith", "endsWith", "containsBlanks", "notContainsBlanks", "containsErrors", "notContainsErrors",
    "duplicateValues", "uniqueValues", "top10", "aboveAverage", "colorScale", "dataBar", "iconSet"};
inline constexpr std::string_view kViewModes[] = {"normal", "pageBreakPreview", "pageLayout"};
inline constexpr std::string_view kStates[] = {"visible", "hidden", "veryHidden"};
inline constexpr std::string_view kOrientations[] = {"default", "portrait", "landscape"};

/// Protection flags. In the XML "1" means forbidden; here true means allowed.
struct ProtectionFlag {
    std::string_view name;
    bool SheetProtection::* allow;
    bool lockedByDefault;
};
inline constexpr ProtectionFlag kProtectionFlags[] = {
    {"formatCells", &SheetProtection::allowFormatCells, true},
    {"formatColumns", &SheetProtection::allowFormatColumns, true},
    {"formatRows", &SheetProtection::allowFormatRows, true},
    {"insertColumns", &SheetProtection::allowInsertColumns, true},
    {"insertRows", &SheetProtection::allowInsertRows, true},
    {"insertHyperlinks", &SheetProtection::allowInsertHyperlinks, true},
    {"deleteColumns", &SheetProtection::allowDeleteColumns, true},
    {"deleteRows", &SheetProtection::allowDeleteRows, true},
    {"selectLockedCells", &SheetProtection::allowSelectLockedCells, false},
    {"sort", &SheetProtection::allowSort, true},
    {"autoFilter", &SheetProtection::allowAutoFilter, true},
    {"pivotTables", &SheetProtection::allowPivotTables, true},
    {"selectUnlockedCells", &SheetProtection::allowSelectUnlockedCells, false},
};

struct Relationship {
    std::string id;
    std::string type;  ///< last part of the type: "worksheet", "hyperlink"...
    std::string target;
    bool external = false;
};

/// Encodes / decodes control characters in text as _x000D_.
std::string escapeText(std::string_view s);
std::string unescapeText(std::string_view s);

/// The ref and sqref attributes do not accept "A:A" or "1:3"; a whole column is written as "A1:A1048576".
std::string refText(const CellRange& range);
std::string refText(const std::vector<CellRange>& ranges);

/// The formula Excel expects for conditional formatting rules that test for text.
std::string ruleFormula(const ConditionalRule& rule, CellAddress first);

}  // namespace sharpexcel::ooxml
