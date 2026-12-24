// Worksheet: cells, styles, merges, page setup and the objects attached to the sheet.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/cell.hpp"
#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/drawing.hpp"
#include "sharpexcel/range_set.hpp"
#include "sharpexcel/style.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {

class Workbook;

// --- Row and column properties -----------------------------------------------------

class ColumnDimension {
public:
    /// Excel width units (number of "0" characters in the default font).
    ColumnDimension& setWidth(double value) {
        width = value;
        autoSize = false;
        return *this;
    }
    /// The width is calculated from the content when the file is written.
    ColumnDimension& setAutoSize(bool on = true) {
        autoSize = on;
        return *this;
    }
    ColumnDimension& setVisible(bool on) {
        visible = on;
        return *this;
    }
    ColumnDimension& setOutlineLevel(int level);
    ColumnDimension& setCollapsed(bool on = true) {
        collapsed = on;
        return *this;
    }

    double width = -1;  ///< -1: default width
    std::uint32_t styleIndex = 0;
    int outlineLevel = 0;
    bool autoSize = false;
    bool visible = true;
    bool collapsed = false;
};

class RowDimension {
public:
    /// Height in points.
    RowDimension& setRowHeight(double value) {
        height = value;
        return *this;
    }
    RowDimension& setVisible(bool on) {
        visible = on;
        return *this;
    }
    RowDimension& setOutlineLevel(int level);
    RowDimension& setCollapsed(bool on = true) {
        collapsed = on;
        return *this;
    }

    double height = -1;  ///< -1: automatic
    std::uint32_t styleIndex = 0;
    int outlineLevel = 0;
    bool visible = true;
    bool collapsed = false;
};

// --- Page setup --------------------------------------------------------------------

enum class Orientation : std::uint8_t { Default, Portrait, Landscape };

/// Common paper codes; setPaperSize accepts any Excel code.
struct PaperSize {
    static constexpr int Letter = 1, Legal = 5, A3 = 8, A4 = 9, A5 = 11, B4 = 12, B5 = 13;
};

class PageSetup {
public:
    PageSetup& setOrientation(Orientation value) {
        orientation = value;
        return *this;
    }
    PageSetup& setPaperSize(int code) {
        paperSize = code;
        return *this;
    }
    PageSetup& setScale(int percent) {
        scale = percent;
        fitToPage = false;
        return *this;
    }
    /// 0: no page limit in that direction. Example: setFitToWidth(1).setFitToHeight(0)
    PageSetup& setFitToWidth(int pages) {
        fitToWidth = pages;
        fitToPage = true;
        return *this;
    }
    PageSetup& setFitToHeight(int pages) {
        fitToHeight = pages;
        fitToPage = true;
        return *this;
    }
    PageSetup& setHorizontalCentered(bool on = true) {
        horizontalCentered = on;
        return *this;
    }
    PageSetup& setVerticalCentered(bool on = true) {
        verticalCentered = on;
        return *this;
    }
    PageSetup& setPrintArea(std::string_view ranges) {
        printArea = parseRangeList(ranges);
        return *this;
    }
    /// Rows / columns repeated at the start of every page.
    PageSetup& setRowsToRepeatAtTop(std::uint32_t first, std::uint32_t last) {
        repeatRows = {{first, last}};
        return *this;
    }
    PageSetup& setColumnsToRepeatAtLeft(std::string_view first, std::string_view last) {
        repeatColumns = {{columnIndex(first), columnIndex(last)}};
        return *this;
    }
    PageSetup& setPrintGridlines(bool on = true) {
        printGridlines = on;
        return *this;
    }
    PageSetup& setPrintHeadings(bool on = true) {
        printHeadings = on;
        return *this;
    }
    PageSetup& setFirstPageNumber(int number) {
        firstPageNumber = number;
        return *this;
    }

    Orientation orientation = Orientation::Default;
    int paperSize = 0;  ///< 0: not specified
    int scale = 100;
    bool fitToPage = false;
    int fitToWidth = 1;
    int fitToHeight = 1;
    bool horizontalCentered = false;
    bool verticalCentered = false;
    bool printGridlines = false;
    bool printHeadings = false;
    int firstPageNumber = -1;
    std::vector<CellRange> printArea;
    std::optional<std::pair<std::uint32_t, std::uint32_t>> repeatRows;
    std::optional<std::pair<std::uint32_t, std::uint32_t>> repeatColumns;
};

/// Margins in inches.
struct PageMargins {
    double left = 0.7;
    double right = 0.7;
    double top = 0.75;
    double bottom = 0.75;
    double header = 0.3;
    double footer = 0.3;
};

/// With Excel codes: &L left, &C center, &R right, &P page number, &N page count, &D date, &A sheet name
class HeaderFooter {
public:
    HeaderFooter& setOddHeader(std::string text) {
        oddHeader = std::move(text);
        return *this;
    }
    HeaderFooter& setOddFooter(std::string text) {
        oddFooter = std::move(text);
        return *this;
    }
    HeaderFooter& setEvenHeader(std::string text) {
        evenHeader = std::move(text);
        differentOddEven = true;
        return *this;
    }
    HeaderFooter& setEvenFooter(std::string text) {
        evenFooter = std::move(text);
        differentOddEven = true;
        return *this;
    }
    HeaderFooter& setFirstHeader(std::string text) {
        firstHeader = std::move(text);
        differentFirst = true;
        return *this;
    }
    HeaderFooter& setFirstFooter(std::string text) {
        firstFooter = std::move(text);
        differentFirst = true;
        return *this;
    }
    bool empty() const noexcept {
        return oddHeader.empty() && oddFooter.empty() && evenHeader.empty() && evenFooter.empty() &&
            firstHeader.empty() && firstFooter.empty();
    }

    std::string oddHeader, oddFooter, evenHeader, evenFooter, firstHeader, firstFooter;
    bool differentOddEven = false;
    bool differentFirst = false;
};

/// Sheet protection. The password only prevents editing; it does not encrypt the content.
class SheetProtection {
public:
    SheetProtection& setSheet(bool on = true) {
        enabled = on;
        return *this;
    }
    SheetProtection& setPassword(std::string_view password);

    // true: the user may do this while protection is on.
    bool allowFormatCells = false;
    bool allowFormatColumns = false;
    bool allowFormatRows = false;
    bool allowInsertColumns = false;
    bool allowInsertRows = false;
    bool allowInsertHyperlinks = false;
    bool allowDeleteColumns = false;
    bool allowDeleteRows = false;
    bool allowSort = false;
    bool allowAutoFilter = false;
    bool allowPivotTables = false;
    bool allowSelectLockedCells = true;
    bool allowSelectUnlockedCells = true;
    bool protectObjects = false;
    bool protectScenarios = false;

    bool enabled = false;
    std::string passwordHash;  ///< old 16-bit hash, in hexadecimal
    /// New SHA-based hash; if read from a file it is written back unchanged.
    std::string algorithmName, hashValue, saltValue;
    int spinCount = 0;
};

/// Excel's 16-bit password hash (such as "83AF").
std::string hashPassword(std::string_view password);

// --- Objects attached to cells ---------------------------------------------------------

struct Hyperlink {
    std::string url;  ///< "https://...", "mailto:..." or "sheet://'Sheet 2'!A1"
    std::string tooltip = {};
    bool isInternal() const noexcept { return url.compare(0, 8, "sheet://") == 0; }
};

struct Comment {
    std::string author;
    RichText text;
    int width = 144;  ///< pixels
    int height = 79;
    bool visible = false;
    Color fillColor = Color::rgb(255, 255, 225);

    Comment() = default;
    explicit Comment(std::string body, std::string by = {}) : author(std::move(by)), text(std::move(body)) {}
};

struct DataValidation {
    enum class Type : std::uint8_t { None, Whole, Decimal, List, Date, Time, TextLength, Custom };
    enum class Operator : std::uint8_t {
        Between,
        NotBetween,
        Equal,
        NotEqual,
        Greater,
        Less,
        GreaterOrEqual,
        LessOrEqual
    };
    enum class ErrorStyle : std::uint8_t { Stop, Warning, Information };

    Type type = Type::None;
    Operator op = Operator::Between;
    ErrorStyle errorStyle = ErrorStyle::Stop;
    std::string formula1;  ///< for a list: "\"Yes,No\"" or "$A$1:$A$5"
    std::string formula2;
    bool allowBlank = true;
    bool showDropDown = true;
    bool showInputMessage = true;
    bool showErrorMessage = true;
    std::string errorTitle;
    std::string error;
    std::string promptTitle;
    std::string prompt;

    /// Drop-down list: DataValidation::list({"Yes", "No"})
    static DataValidation list(const std::vector<std::string>& items);
    /// List that takes its options from cells: listFromRange("Settings!$A$1:$A$20")
    static DataValidation listFromRange(std::string range);
    static DataValidation whole(long long from, long long to);
    static DataValidation decimal(double from, double to);
};

struct ConditionalRule {
    enum class Type : std::uint8_t {
        CellIs,
        Expression,
        ContainsText,
        NotContainsText,
        BeginsWith,
        EndsWith,
        ContainsBlanks,
        NotContainsBlanks,
        ContainsErrors,
        NotContainsErrors,
        DuplicateValues,
        UniqueValues,
        Top10,
        AboveAverage,
        ColorScale,
        DataBar,
        IconSet
    };
    using Operator = DataValidation::Operator;

    /// Threshold of a color scale, data bar or icon set: "min", "max", "num", "percent", "percentile",
    /// "formula"
    struct Threshold {
        std::string type;
        std::string value = {};
    };

    Type type = Type::Expression;
    Operator op = Operator::Equal;
    std::vector<std::string> formulas;
    std::string text;
    DifferentialStyle style;
    bool stopIfTrue = false;
    int priority = 0;  ///< 0: insertion order
    // Top10 / AboveAverage
    int rank = 10;
    bool percent = false;
    bool bottom = false;
    bool aboveAverage = true;
    bool equalAverage = false;
    // ColorScale / DataBar / IconSet
    std::vector<Threshold> thresholds;
    std::vector<Color> colors;
    std::string iconSet = "3TrafficLights1";
    bool showValue = true;
    bool reverseIcons = false;

    static ConditionalRule cellIs(Operator op, std::string formula, DifferentialStyle style);
    static ConditionalRule between(std::string low, std::string high, DifferentialStyle style);
    static ConditionalRule expression(std::string formula, DifferentialStyle style);
    static ConditionalRule containsText(std::string text, DifferentialStyle style);
    static ConditionalRule colorScale(Color low, Color high);
    static ConditionalRule colorScale(Color low, Color middle, Color high);
    static ConditionalRule dataBar(Color color);
    static ConditionalRule icons(std::string iconSet);
};

struct ConditionalFormat {
    std::vector<CellRange> ranges;
    std::vector<ConditionalRule> rules;
};

class AutoFilter {
public:
    struct Condition {
        DataValidation::Operator op = DataValidation::Operator::Equal;
        std::string value;  ///< * and ? can be used as wildcards when testing for equality
    };
    /// All values of a year, month, day... Fields that are not given (-1) match anything.
    struct DateGroup {
        int year = 0, month = -1, day = -1, hour = -1, minute = -1, second = -1;
    };
    /// First or last N rows of the ranking (or N percent).
    struct Top {
        double count = 10;
        bool percent = false;
        bool bottom = false;
    };
    /// Only one of these is in effect at a time: top, dynamic, conditions or the list of values.
    struct Column {
        std::vector<std::string> values;    ///< list of visible values
        std::vector<DateGroup> dateGroups;  ///< date groups in addition to the list of values
        bool includeBlank = false;
        std::vector<Condition> conditions;  ///< at most two conditions
        bool matchAll = false;              ///< the two conditions are combined with AND
        /// "today", "thisMonth", "lastYear", "M3", "Q1", "aboveAverage"... (ECMA-376 ST_DynamicFilterType)
        std::string dynamic;
        std::optional<Top> top;
        bool active() const noexcept {
            return !values.empty() || !dateGroups.empty() || includeBlank || !conditions.empty() || !dynamic.empty() ||
                top;
        }
    };

    CellRange range;
    std::map<std::uint32_t, Column> columns;  ///< key: column number on the sheet

    Column& column(std::string_view letters) { return columns[columnIndex(letters)]; }
};

struct ProtectedRange {
    std::string name;
    std::vector<CellRange> ranges;
    std::string passwordHash = {};
};

enum class SheetState : std::uint8_t { Visible, Hidden, VeryHidden };
enum class SheetViewMode : std::uint8_t { Normal, PageBreakPreview, PageLayout };

// --- Worksheet ------------------------------------------------------------------------------

class Worksheet {
public:
    /// Do not construct directly; use Workbook::createSheet.
    Worksheet(Workbook& workbook, std::string title);
    Worksheet(const Worksheet&) = delete;
    Worksheet& operator=(const Worksheet&) = delete;

    Workbook& getWorkbook() const noexcept { return *workbook_; }
    const std::string& getTitle() const noexcept { return title_; }
    /// At most 31 characters; must not contain \ / ? * : [ ]. Formulas that refer to the sheet are updated,
    /// unless updateReferences is false.
    Worksheet& setTitle(const std::string& title, bool updateReferences = true);

    // Cells. getCell creates the cell if it does not exist, findCell does not.
    Cell& getCell(std::string_view coordinate) { return getCell(CellAddress::parse(coordinate)); }
    Cell& getCell(std::uint32_t column, std::uint32_t row) { return getCell(CellAddress{column, row}); }
    Cell& getCell(CellAddress address);
    const Cell* findCell(CellAddress address) const noexcept { return cells_.find(address.column, address.row); }
    const Cell* findCell(std::string_view coordinate) const { return findCell(CellAddress::parse(coordinate)); }
    bool cellExists(std::string_view coordinate) const { return findCell(coordinate) != nullptr; }
    void removeCell(std::string_view coordinate);

    Worksheet& setCellValue(std::string_view coordinate, CellValue value);
    Worksheet& setCellValue(std::uint32_t column, std::uint32_t row, CellValue value);
    Worksheet& setCellValueExplicit(std::string_view coordinate, const CellValue& value, DataType type);
    /// Array formula whose result spreads over several cells: setArrayFormula("C1:C3", "=A1:A3*B1:B3")
    Worksheet& setArrayFormula(std::string_view range, std::string formula);

    /// Writes two-dimensional data starting at the start cell. Null values are skipped.
    Worksheet& fromArray(const std::vector<std::vector<CellValue>>& rows, std::string_view start = "A1");
    /// calculate: results of formulas; format: text of the cells as shown on screen
    CellArray rangeToArray(std::string_view range, bool calculate = true, bool format = false) const;
    CellArray toArray(bool calculate = true, bool format = false) const;

    /// Visits non-empty rows in order, and the non-empty cells within each row:
    /// for (const auto& row : sheet.rows()) for (const Cell& cell : row) ...
    class RowView;
    class RowRange;
    RowRange rows() const;
    /// Only the rows between the given ones (both included).
    RowRange rows(std::uint32_t first, std::uint32_t last) const;
    std::size_t getCellCount() const noexcept { return cells_.size(); }

    std::uint32_t getHighestRow() const noexcept;
    std::uint32_t getHighestColumnIndex() const noexcept;
    std::string getHighestColumn() const { return columnLetter(getHighestColumnIndex()); }
    /// The last row that has a cell in this column; 1 if there is none.
    std::uint32_t getHighestRow(std::uint32_t column) const noexcept;
    /// The last column that has a cell in this row; 1 if there is none.
    std::uint32_t getHighestColumnIndex(std::uint32_t row) const noexcept;
    /// Range that covers the content; "A1" if the sheet is empty.
    CellRange calculateWorksheetDimension() const;

    // Styles
    StyleEditor getStyle(std::string_view ranges);
    StyleEditor getStyle(std::uint32_t column, std::uint32_t row);
    StyleEditor getStyle(std::vector<CellRange> ranges);
    Worksheet& duplicateStyle(const Style& style, std::string_view ranges);
    /// Falls back to the row's style if there is no cell, and then to the column's.
    std::uint32_t getEffectiveStyleIndex(CellAddress address) const;

    // Rows and columns
    ColumnDimension& getColumnDimension(std::string_view letters) { return columnDimensions_[columnIndex(letters)]; }
    ColumnDimension& getColumnDimension(std::uint32_t column);
    /// Call it again to hide or show the row later: SUBTOTAL and AGGREGATE are only calculated again after a call.
    RowDimension& getRowDimension(std::uint32_t row);
    const std::map<std::uint32_t, ColumnDimension>& getColumnDimensions() const noexcept { return columnDimensions_; }
    const std::map<std::uint32_t, RowDimension>& getRowDimensions() const noexcept { return rowDimensions_; }
    /// Estimates the width of autoSize columns from their content (writers call this themselves).
    void calculateColumnWidths();
    double defaultColumnWidth = -1;
    double defaultRowHeight = -1;

    // Structural changes: formulas, merges, names and objects move together.
    Worksheet& insertNewRowBefore(std::uint32_t row, std::uint32_t count = 1);
    Worksheet& insertNewColumnBefore(std::string_view column, std::uint32_t count = 1);
    Worksheet& removeRow(std::uint32_t row, std::uint32_t count = 1);
    Worksheet& removeColumn(std::string_view column, std::uint32_t count = 1);

    /// The values of all cells but the top left one are removed (as in Excel).
    Worksheet& mergeCells(std::string_view range);
    Worksheet& unmergeCells(std::string_view range);
    const std::vector<CellRange>& getMergedCells() const noexcept { return merges_; }
    /// The merged range that contains the cell, or nullptr. Valid until the merges change.
    const CellRange* getMergedRange(CellAddress address) const;

    /// Freezes the rows above and the columns to the left of the given cell.
    Worksheet& freezePane(std::string_view topLeftCell);
    Worksheet& unfreezePane() {
        freezePane_.reset();
        return *this;
    }
    const std::optional<CellAddress>& getFreezePane() const noexcept { return freezePane_; }

    // Attached objects
    Worksheet& setHyperlink(std::string_view coordinate, Hyperlink link);
    const std::map<CellAddress, Hyperlink>& getHyperlinks() const noexcept { return hyperlinks_; }
    Comment& getComment(std::string_view coordinate) { return comments_[CellAddress::parse(coordinate)]; }
    void removeComment(std::string_view coordinate) { comments_.erase(CellAddress::parse(coordinate)); }
    std::map<CellAddress, Comment>& getComments() noexcept { return comments_; }
    const std::map<CellAddress, Comment>& getComments() const noexcept { return comments_; }

    Worksheet& addDataValidation(std::string_view ranges, DataValidation validation);
    std::vector<std::pair<std::vector<CellRange>, DataValidation>>& getDataValidations() noexcept {
        return validations_;
    }
    const std::vector<std::pair<std::vector<CellRange>, DataValidation>>& getDataValidations() const noexcept {
        return validations_;
    }

    Worksheet& addConditionalRule(std::string_view ranges, ConditionalRule rule);
    std::vector<ConditionalFormat>& getConditionalFormats() noexcept { return conditionalFormats_; }
    const std::vector<ConditionalFormat>& getConditionalFormats() const noexcept { return conditionalFormats_; }

    AutoFilter& setAutoFilter(std::string_view range);
    std::optional<AutoFilter>& getAutoFilter() noexcept;
    const std::optional<AutoFilter>& getAutoFilter() const noexcept { return autoFilter_; }
    /// Hides the rows that do not match the filter (Excel does not do this by itself on opening).
    void applyAutoFilter();

    Drawing& addDrawing(Drawing drawing);
    std::deque<Drawing>& getDrawings() noexcept { return drawings_; }
    const std::deque<Drawing>& getDrawings() const noexcept { return drawings_; }
    Chart& addChart(Chart chart);
    std::deque<Chart>& getCharts() noexcept { return charts_; }
    const std::deque<Chart>& getCharts() const noexcept { return charts_; }

    Worksheet& addRowBreak(std::uint32_t afterRow);
    Worksheet& addColumnBreak(std::string_view afterColumn);

    PageSetup& getPageSetup() noexcept { return pageSetup_; }
    const PageSetup& getPageSetup() const noexcept { return pageSetup_; }
    PageMargins& getPageMargins() noexcept { return pageMargins_; }
    const PageMargins& getPageMargins() const noexcept { return pageMargins_; }
    HeaderFooter& getHeaderFooter() noexcept { return headerFooter_; }
    const HeaderFooter& getHeaderFooter() const noexcept { return headerFooter_; }
    SheetProtection& getProtection() noexcept { return protection_; }
    const SheetProtection& getProtection() const noexcept { return protection_; }

    // View
    Worksheet& setSheetState(SheetState state);
    SheetState getSheetState() const noexcept { return state_; }
    Worksheet& setSelectedCells(std::string_view range) {
        selection = CellRange::parse(range);
        return *this;
    }
    Worksheet& setShowGridlines(bool on) {
        showGridlines = on;
        return *this;
    }

    std::optional<Color> tabColor;
    CellRange selection;
    bool showGridlines = true;
    bool showHeadings = true;
    bool showZeros = true;
    bool rightToLeft = false;
    int zoomScale = 100;
    SheetViewMode viewMode = SheetViewMode::Normal;
    bool summaryBelow = true;  ///< is the summary row of a group below its details
    bool summaryRight = true;
    std::vector<ProtectedRange> protectedRanges;
    std::vector<std::uint32_t> rowBreaks;
    std::vector<std::uint32_t> columnBreaks;

    /// Areas of the array formulas whose results spread over several cells.
    const std::vector<CellRange>& getArrayFormulaRanges() const noexcept { return arrayRanges_.items(); }
    /// The area the cell belongs to, or nullptr.
    const CellRange* getArrayFormulaRange(CellAddress address) const noexcept;

private:
    friend class Workbook;
    friend class Cell;
    friend struct detail::Access;

    void touch() noexcept;
    void restructure(bool rows, std::uint32_t at, std::uint32_t count, bool insert);
    void modifyStyles(const std::vector<CellRange>& ranges, const std::function<void(Style&, unsigned edges)>& change);
    detail::RangeSet& mergeIndex() const;
    void copyFrom(const Worksheet& source);

    class RangeStyleTarget;

    Workbook* workbook_;
    std::string title_;
    SheetState state_ = SheetState::Visible;
    detail::CellStore cells_;
    std::map<std::uint32_t, ColumnDimension> columnDimensions_;
    std::map<std::uint32_t, RowDimension> rowDimensions_;
    std::vector<CellRange> merges_;
    mutable detail::RangeSet mergeIndex_;   ///< the same ranges; built when they are first searched
    mutable bool mergeIndexReady_ = false;  ///< false after merges_ has been changed without the index
    detail::RangeSet arrayRanges_;
    std::optional<CellAddress> freezePane_;
    std::map<CellAddress, Hyperlink> hyperlinks_;
    std::map<CellAddress, Comment> comments_;
    std::vector<std::pair<std::vector<CellRange>, DataValidation>> validations_;
    std::vector<ConditionalFormat> conditionalFormats_;
    std::optional<AutoFilter> autoFilter_;
    std::deque<Drawing> drawings_;
    std::deque<Chart> charts_;
    PageSetup pageSetup_;
    PageMargins pageMargins_;
    HeaderFooter headerFooter_;
    SheetProtection protection_;
};

/// The non-empty cells of a row.
class Worksheet::RowView {
public:
    class iterator {
    public:
        explicit iterator(const detail::CellStore::Slot* slot) noexcept : slot_(slot) {}
        Cell& operator*() const noexcept { return *slot_->cell; }
        Cell* operator->() const noexcept { return slot_->cell; }
        iterator& operator++() noexcept {
            ++slot_;
            return *this;
        }
        bool operator!=(const iterator& other) const noexcept { return slot_ != other.slot_; }
        bool operator==(const iterator& other) const noexcept { return slot_ == other.slot_; }

    private:
        const detail::CellStore::Slot* slot_;
    };

    RowView(std::uint32_t index, const detail::CellStore::Row& row) noexcept : index_(index), row_(&row) {}
    std::uint32_t getRowIndex() const noexcept { return index_; }
    std::size_t size() const noexcept { return row_->size(); }
    iterator begin() const noexcept { return iterator(row_->data()); }
    iterator end() const noexcept { return iterator(row_->data() + row_->size()); }
    /// The first non-empty cell starting at the given column.
    iterator from(std::uint32_t column) const noexcept {
        const auto slot = std::lower_bound(
            row_->begin(), row_->end(), column, [](const auto& s, std::uint32_t c) { return s.column < c; });
        return iterator(row_->data() + (slot - row_->begin()));
    }

private:
    std::uint32_t index_;
    const detail::CellStore::Row* row_;
};

class Worksheet::RowRange {
public:
    class iterator {
    public:
        explicit iterator(detail::CellStore::Rows::const_iterator it) noexcept : it_(it) {}
        RowView operator*() const noexcept { return RowView(it_->first, it_->second); }
        iterator& operator++() noexcept {
            ++it_;
            return *this;
        }
        bool operator!=(const iterator& other) const noexcept { return it_ != other.it_; }
        bool operator==(const iterator& other) const noexcept { return it_ == other.it_; }

    private:
        detail::CellStore::Rows::const_iterator it_;
    };

    RowRange(detail::CellStore::Rows::const_iterator first, detail::CellStore::Rows::const_iterator last) noexcept
        : first_(first), last_(last) {}
    iterator begin() const noexcept { return iterator(first_); }
    iterator end() const noexcept { return iterator(last_); }

private:
    detail::CellStore::Rows::const_iterator first_;
    detail::CellStore::Rows::const_iterator last_;
};

inline Worksheet::RowRange Worksheet::rows() const { return {cells_.rows().begin(), cells_.rows().end()}; }

inline Worksheet::RowRange Worksheet::rows(std::uint32_t first, std::uint32_t last) const {
    return {cells_.rows().lower_bound(first), cells_.rows().upper_bound(last)};
}

}  // namespace sharpexcel
