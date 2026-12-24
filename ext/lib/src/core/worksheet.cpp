#include "sharpexcel/worksheet.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>

#include "core/input.hpp"
#include "core/text_width.hpp"
#include "formula/rewrite.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/workbook.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

void checkAddress(CellAddress a) {
    if (a.column < 1 || a.column > kMaxColumn || a.row < 1 || a.row > kMaxRow)
        throw Exception(
            "Cell address out of range: column " + std::to_string(a.column) + ", row " + std::to_string(a.row));
}

int checkedLevel(int level) {
    if (level < 0 || level > 7) throw Exception("Outline level must be between 0 and 7");
    return level;
}

}  // namespace

ColumnDimension& ColumnDimension::setOutlineLevel(int level) {
    outlineLevel = checkedLevel(level);
    return *this;
}

RowDimension& RowDimension::setOutlineLevel(int level) {
    outlineLevel = checkedLevel(level);
    return *this;
}

// --- Protection --------------------------------------------------------------------

std::string hashPassword(std::string_view password) {
    if (password.empty()) return "";
    unsigned hash = 0;
    unsigned position = 0;
    for (char c : password) {
        ++position;
        // Rotate the character left by its position within a 15-bit field.
        const unsigned shift = position % 15;
        const unsigned value = static_cast<unsigned char>(c);
        hash ^= ((value << shift) & 0x7FFF) | (value >> (15 - shift));
    }
    hash ^= static_cast<unsigned>(password.size());
    hash ^= 0xCE4B;
    return text::hex(hash, 4);
}

SheetProtection& SheetProtection::setPassword(std::string_view password) {
    passwordHash = hashPassword(password);
    algorithmName.clear();
    hashValue.clear();
    saltValue.clear();
    enabled = true;
    return *this;
}

// --- Shortcuts for validation and conditional formatting --------------------------------

DataValidation DataValidation::list(const std::vector<std::string>& items) {
    std::string joined;
    for (const std::string& item : items) {
        if (item.find(',') != std::string::npos)
            throw Exception("List items cannot contain commas; use a cell range instead: '" + item + "'");
        if (!joined.empty()) joined += ',';
        joined += item;
    }
    if (text::toUtf16(joined).size() > 255)
        throw Exception("Inline validation lists are limited to 255 characters; use a cell range instead");
    DataValidation v;
    v.type = Type::List;
    v.formula1 = "\"" + text::replaceAll(joined, "\"", "\"\"") + "\"";
    return v;
}

DataValidation DataValidation::listFromRange(std::string range) {
    DataValidation v;
    v.type = Type::List;
    v.formula1 = std::move(range);
    if (!v.formula1.empty() && v.formula1.front() == '=') v.formula1.erase(0, 1);
    return v;
}

DataValidation DataValidation::whole(long long from, long long to) {
    DataValidation v;
    v.type = Type::Whole;
    v.formula1 = std::to_string(from);
    v.formula2 = std::to_string(to);
    return v;
}

DataValidation DataValidation::decimal(double from, double to) {
    DataValidation v;
    v.type = Type::Decimal;
    v.formula1 = text::numberToString(from);
    v.formula2 = text::numberToString(to);
    return v;
}

ConditionalRule ConditionalRule::cellIs(Operator op, std::string formula, DifferentialStyle style) {
    ConditionalRule r;
    r.type = Type::CellIs;
    r.op = op;
    r.formulas = {std::move(formula)};
    r.style = std::move(style);
    return r;
}

ConditionalRule ConditionalRule::between(std::string low, std::string high, DifferentialStyle style) {
    ConditionalRule r = cellIs(Operator::Between, std::move(low), std::move(style));
    r.formulas.push_back(std::move(high));
    return r;
}

ConditionalRule ConditionalRule::expression(std::string formula, DifferentialStyle style) {
    ConditionalRule r;
    r.type = Type::Expression;
    if (!formula.empty() && formula.front() == '=') formula.erase(0, 1);
    r.formulas = {std::move(formula)};
    r.style = std::move(style);
    return r;
}

ConditionalRule ConditionalRule::containsText(std::string text, DifferentialStyle style) {
    ConditionalRule r;
    r.type = Type::ContainsText;
    r.text = std::move(text);
    r.style = std::move(style);
    return r;
}

ConditionalRule ConditionalRule::colorScale(Color low, Color high) {
    ConditionalRule r;
    r.type = Type::ColorScale;
    r.thresholds = {{"min"}, {"max"}};
    r.colors = {low, high};
    return r;
}

ConditionalRule ConditionalRule::colorScale(Color low, Color middle, Color high) {
    ConditionalRule r;
    r.type = Type::ColorScale;
    r.thresholds = {{"min"}, {"percentile", "50"}, {"max"}};
    r.colors = {low, middle, high};
    return r;
}

ConditionalRule ConditionalRule::dataBar(Color color) {
    ConditionalRule r;
    r.type = Type::DataBar;
    r.thresholds = {{"min"}, {"max"}};
    r.colors = {color};
    return r;
}

ConditionalRule ConditionalRule::icons(std::string iconSet) {
    ConditionalRule r;
    r.type = Type::IconSet;
    const int count = !iconSet.empty() && iconSet[0] >= '3' && iconSet[0] <= '5' ? iconSet[0] - '0' : 0;
    if (count == 0) throw Exception("Unknown icon set: '" + iconSet + "'");
    for (int i = 0; i < count; ++i) r.thresholds.push_back({"percent", std::to_string(i * 100 / count)});
    r.iconSet = std::move(iconSet);
    return r;
}

// --- Worksheet ---------------------------------------------------------------------------

Worksheet::Worksheet(Workbook& workbook, std::string title) : workbook_(&workbook), title_(std::move(title)) {}

void Worksheet::touch() noexcept { workbook_->touch(); }

Worksheet& Worksheet::setTitle(const std::string& title, bool updateReferences) {
    if (title == title_) return *this;
    if (title.empty() || text::toUtf16(title).size() > 31)
        throw Exception("Sheet title must be 1-31 characters: '" + title + "'");
    if (title.find_first_of("\\/?*:[]") != std::string::npos)
        throw Exception("Sheet title contains an invalid character (\\ / ? * : [ ]): '" + title + "'");
    if (title.front() == '\'' || title.back() == '\'')
        throw Exception("Sheet title cannot start or end with an apostrophe: '" + title + "'");
    const Worksheet* other = workbook_->getSheetByName(title);
    if (other && other != this) throw Exception("Sheet title already in use: '" + title + "'");
    const std::string old = title_;
    if (old.empty()) {  // new sheet: no formula refers to it and it has not been added to the workbook yet
        title_ = title;
        return *this;
    }
    if (!other) workbook_->titles_.emplace(Workbook::titleKey(title), this);
    title_ = title;
    if (Workbook::titleKey(old) != Workbook::titleKey(title)) workbook_->titles_.erase(Workbook::titleKey(old));
    if (updateReferences)
        workbook_->rewriteFormulas(
            [&](const std::string& formula, const Worksheet*) { return formula::renameSheet(formula, old, title); });
    touch();
    return *this;
}

Cell& Worksheet::getCell(CellAddress address) {
    if (Cell* cell = cells_.find(address.column, address.row)) return *cell;
    checkAddress(address);
    return cells_.obtain(*this, address.column, address.row, getEffectiveStyleIndex(address));
}

void Worksheet::removeCell(std::string_view coordinate) {
    const CellAddress a = CellAddress::parse(coordinate);
    cells_.erase(a.column, a.row);
    touch();
}

Worksheet& Worksheet::setCellValue(std::string_view coordinate, CellValue value) {
    getCell(coordinate).setValue(std::move(value));
    return *this;
}

Worksheet& Worksheet::setCellValue(std::uint32_t column, std::uint32_t row, CellValue value) {
    getCell(column, row).setValue(std::move(value));
    return *this;
}

Worksheet& Worksheet::setCellValueExplicit(std::string_view coordinate, const CellValue& value, DataType type) {
    getCell(coordinate).setValueExplicit(value, type);
    return *this;
}

const CellRange* Worksheet::getArrayFormulaRange(CellAddress address) const noexcept {
    return arrayRanges_.find(address);
}

Worksheet& Worksheet::setArrayFormula(std::string_view rangeText, std::string expression) {
    const CellRange range = CellRange::parse(rangeText);
    if (range.isWholeColumns() || range.isWholeRows() || range.cellCount() > 1000000)
        throw Exception("Array formula range is too large: '" + std::string(rangeText) + "'");
    if (const CellRange* other = arrayRanges_.overlapping(range); other && *other != range)
        throw Exception("Array formula overlaps another array formula: '" + std::string(rangeText) + "'");
    for (std::uint32_t row = range.first.row; row <= range.last.row; ++row) {
        for (std::uint32_t column = range.first.column; column <= range.last.column; ++column)
            getCell(column, row).value_ = CellValue();
    }
    Formula formula(std::move(expression));
    formula.arrayRange = range;
    getCell(range.first).setValueExplicit(CellValue(std::move(formula)), DataType::Formula);
    if (!range.isSingleCell()) arrayRanges_.add(range);
    return *this;
}

Worksheet& Worksheet::fromArray(const std::vector<std::vector<CellValue>>& rows, std::string_view start) {
    const CellAddress origin = CellAddress::parse(start);
    std::uint32_t row = origin.row;
    for (const auto& values : rows) {
        std::uint32_t column = origin.column;
        for (const CellValue& value : values) {
            if (!value.isNull()) setCellValue(column, row, value);
            ++column;
        }
        ++row;
    }
    return *this;
}

CellArray Worksheet::rangeToArray(std::string_view rangeText, bool calculate, bool format) const {
    CellRange range = CellRange::parse(rangeText);
    // Limit whole columns/rows to the used area.
    if (range.isWholeColumns()) range.last.row = std::max<std::uint32_t>(getHighestRow(), 1);
    if (range.isWholeRows()) range.last.column = std::max<std::uint32_t>(getHighestColumnIndex(), 1);
    if (range.cellCount() > 50000000) throw Exception("Range is too large to copy into an array: " + range.toString());
    CellArray out(range.rowCount(), range.columnCount());
    const auto& rows = cells_.rows();
    for (auto it = rows.lower_bound(range.first.row); it != rows.end() && it->first <= range.last.row; ++it) {
        for (const auto& slot : it->second) {
            if (slot.column < range.first.column || slot.column > range.last.column) continue;
            CellValue& target = out.at(it->first - range.first.row, slot.column - range.first.column);
            if (format) target = slot.cell->getFormattedValue();
            else target = calculate ? slot.cell->getCalculatedValue() : slot.cell->getValue();
        }
    }
    return out;
}

CellArray Worksheet::toArray(bool calculate, bool format) const {
    CellRange range = calculateWorksheetDimension();
    range.first = {1, 1};
    return rangeToArray(range.toString(), calculate, format);
}

std::uint32_t Worksheet::getHighestRow() const noexcept {
    return cells_.rows().empty() ? 1 : cells_.rows().rbegin()->first;
}

std::uint32_t Worksheet::getHighestColumnIndex() const noexcept { return cells_.columnBounds().second; }

std::uint32_t Worksheet::getHighestRow(std::uint32_t column) const noexcept {
    const auto& rows = cells_.rows();
    const auto found = std::find_if(rows.rbegin(), rows.rend(), [&](const auto& row) {
        const auto slot = std::lower_bound(
            row.second.begin(), row.second.end(), column, [](const auto& s, std::uint32_t c) { return s.column < c; });
        return slot != row.second.end() && slot->column == column;
    });
    return found == rows.rend() ? 1 : found->first;
}

std::uint32_t Worksheet::getHighestColumnIndex(std::uint32_t row) const noexcept {
    const auto found = cells_.rows().find(row);
    return found == cells_.rows().end() || found->second.empty() ? 1 : found->second.back().column;
}

CellRange Worksheet::calculateWorksheetDimension() const {
    const auto& rows = cells_.rows();
    if (rows.empty()) return CellRange();
    const auto [low, high] = cells_.columnBounds();
    return CellRange(low, rows.begin()->first, high, rows.rbegin()->first);
}

// --- Styles ----------------------------------------------------------------------------------

class Worksheet::RangeStyleTarget : public detail::StyleTarget {
public:
    RangeStyleTarget(Worksheet& sheet, std::vector<CellRange> ranges) : sheet_(sheet), ranges_(std::move(ranges)) {}
    const Style& current() const override {
        return sheet_.getWorkbook().getStyleByIndex(sheet_.getEffectiveStyleIndex(ranges_.front().first));
    }
    void modify(const std::function<void(Style&, unsigned)>& change) override { sheet_.modifyStyles(ranges_, change); }

private:
    Worksheet& sheet_;
    std::vector<CellRange> ranges_;
};

StyleEditor Worksheet::getStyle(std::string_view ranges) { return getStyle(parseRangeList(ranges)); }

StyleEditor Worksheet::getStyle(std::uint32_t column, std::uint32_t row) {
    checkAddress({column, row});
    return getStyle(std::vector<CellRange>{CellRange(column, row, column, row)});
}

StyleEditor Worksheet::getStyle(std::vector<CellRange> ranges) {
    if (ranges.empty()) throw Exception("Empty style range");
    return StyleEditor(std::make_shared<RangeStyleTarget>(*this, std::move(ranges)));
}

Worksheet& Worksheet::duplicateStyle(const Style& style, std::string_view ranges) {
    getStyle(ranges).apply(style);
    return *this;
}

std::uint32_t Worksheet::getEffectiveStyleIndex(CellAddress address) const {
    if (const Cell* cell = findCell(address)) return cell->style_;
    if (const auto it = rowDimensions_.find(address.row); it != rowDimensions_.end() && it->second.styleIndex != 0)
        return it->second.styleIndex;
    if (const auto it = columnDimensions_.find(address.column); it != columnDimensions_.end())
        return it->second.styleIndex;
    return 0;
}

void Worksheet::modifyStyles(
    const std::vector<CellRange>& ranges, const std::function<void(Style&, unsigned)>& change) {
    for (const CellRange& range : ranges) {
        // Whole columns and rows are formatted with a single record; an intermediate range this large is mostly
        // a typo.
        if (!range.isWholeColumns() && !range.isWholeRows() && range.cellCount() > 50000000)
            throw Exception("Style range is too large: " + range.toString() + " (use whole columns such as A:Z)");
    }
    detail::Poll poll;
    // The same (old style, position) pair always gives the same result; the style is created once for large
    // ranges.
    std::unordered_map<std::uint64_t, std::uint32_t> known;
    const auto apply = [&](std::uint32_t& index, unsigned edges) {
        const std::uint64_t key = static_cast<std::uint64_t>(index) << 4 | edges;
        auto it = known.find(key);
        if (it == known.end()) {
            Style style = workbook_->getStyleByIndex(index);
            change(style, edges);
            it = known.emplace(key, workbook_->addStyle(style)).first;
        }
        index = it->second;
    };
    for (const CellRange& range : ranges) {
        const auto edgesOf = [&](std::uint32_t column, std::uint32_t row) {
            unsigned edges = 0;
            if (column == range.first.column) edges |= detail::EdgeLeft;
            if (column == range.last.column) edges |= detail::EdgeRight;
            if (row == range.first.row) edges |= detail::EdgeTop;
            if (row == range.last.row) edges |= detail::EdgeBottom;
            return edges;
        };
        if (range.isWholeColumns() || range.isWholeRows()) {
            // Whole column/row: write the style to the dimension and update only the cells that exist.
            const bool columns = range.isWholeColumns();
            if (columns) {
                for (std::uint32_t c = range.first.column; c <= range.last.column; ++c)
                    apply(columnDimensions_[c].styleIndex, edgesOf(c, 0));
            } else {
                for (std::uint32_t r = range.first.row; r <= range.last.row; ++r)
                    apply(rowDimensions_[r].styleIndex, edgesOf(0, r));
            }
            const auto& rows = cells_.rows();
            for (auto it = rows.lower_bound(range.first.row); it != rows.end() && it->first <= range.last.row; ++it) {
                for (const auto& slot : it->second) {
                    if (slot.column >= range.first.column && slot.column <= range.last.column)
                        apply(slot.cell->style_, edgesOf(slot.column, it->first));
                }
            }
            continue;
        }
        for (std::uint32_t row = range.first.row; row <= range.last.row; ++row) {
            for (std::uint32_t column = range.first.column; column <= range.last.column; ++column) {
                poll();
                apply(getCell(column, row).style_, edgesOf(column, row));
            }
        }
    }
}

// --- Rows and columns -----------------------------------------------------------------------

ColumnDimension& Worksheet::getColumnDimension(std::uint32_t column) {
    checkAddress({column, 1});
    return columnDimensions_[column];
}

RowDimension& Worksheet::getRowDimension(std::uint32_t row) {
    checkAddress({1, row});
    workbook_->touchRows();
    return rowDimensions_[row];
}

void Worksheet::calculateColumnWidths() {
    std::map<std::uint32_t, double> widest;
    for (const auto& [column, dimension] : columnDimensions_) {
        if (dimension.autoSize) widest[column] = 0;
    }
    if (widest.empty()) return;
    std::set<CellAddress> merged;
    for (const CellRange& range : merges_) {
        if (range.columnCount() > 1) merged.insert(range.first);
    }
    FormatOptions options = workbook_->getFormatOptions();
    options.phpStyle = false;  // the width follows the text the cell shows in Excel
    detail::Poll poll;
    for (const auto& [index, row] : cells_.rows()) {
        for (const auto& slot : row) {
            poll();
            const auto it = widest.find(slot.column);
            if (it == widest.end() || slot.cell->value_.isNull()) continue;
            if (!merged.empty() && merged.count(slot.cell->getAddress())) continue;
            const Style& style = slot.cell->getStyle();
            CellValue value;
            try {
                value = slot.cell->getCalculatedValue();
            } catch (const CalculationException&) {
                value =
                    slot.cell->getOldCalculatedValue();  // a formula that cannot be calculated must not prevent saving
            }
            double width = 0;
            if (value.isRichText()) {
                width = detail::richTextWidth(value.richText(), style.font);
            } else {
                width = detail::textWidth(NumberFormat::format(value, style.numberFormat, options).text, style.font);
            }
            width += style.alignment.indent * 9;
            if (const int angle = style.alignment.textRotation; angle != 0) {
                const double height = style.font.size * 4 / 3 * 1.3;
                const double radians = angle * 3.14159265358979 / 180;
                width = angle == 255 ? height
                                     : std::fabs(std::cos(radians)) * width + std::fabs(std::sin(radians)) * height;
            }
            if (autoFilter_ && index == autoFilter_->range.first.row &&
                autoFilter_->range.contains(slot.cell->getAddress()))
                width += 18;  // filter button
            it->second = std::max(it->second, width);
        }
    }
    const Font& base = workbook_->getStyleByIndex(0).font;
    const double digit = detail::maxDigitWidth(base);
    for (const auto& [column, pixels] : widest) {
        if (pixels <= 0) continue;
        const double characters = std::ceil((pixels + 5) / digit * 256) / 256;
        columnDimensions_[column].width = std::min(characters, 255.0);
    }
}

// --- Merging and freezing ----------------------------------------------------------------------

detail::RangeSet& Worksheet::mergeIndex() const {
    if (!mergeIndexReady_) {
        mergeIndex_.assign(merges_);
        mergeIndexReady_ = true;
    }
    return mergeIndex_;
}

const CellRange* Worksheet::getMergedRange(CellAddress address) const { return mergeIndex().find(address); }

Worksheet& Worksheet::mergeCells(std::string_view rangeText) {
    const CellRange range = CellRange::parse(rangeText);
    if (range.isSingleCell()) return *this;
    if (const CellRange* other = mergeIndex().overlapping(range)) {
        if (*other == range) return *this;
        throw Exception("Merge range " + range.toString() + " overlaps " + other->toString());
    }
    mergeIndex_.add(range);
    merges_.push_back(range);
    const auto& rows = cells_.rows();
    for (auto it = rows.lower_bound(range.first.row); it != rows.end() && it->first <= range.last.row; ++it) {
        for (const auto& slot : it->second) {
            const CellAddress at{slot.column, it->first};
            if (range.contains(at) && at != range.first) slot.cell->value_ = CellValue();
        }
    }
    touch();
    return *this;
}

Worksheet& Worksheet::unmergeCells(std::string_view rangeText) {
    const CellRange range = CellRange::parse(rangeText);
    const auto it = std::find(merges_.begin(), merges_.end(), range);
    if (it == merges_.end()) throw Exception("Range is not merged: " + range.toString());
    merges_.erase(it);
    mergeIndex_.erase(range);
    return *this;
}

Worksheet& Worksheet::freezePane(std::string_view topLeftCell) {
    const CellAddress a = CellAddress::parse(topLeftCell);
    if (a == CellAddress{1, 1}) freezePane_.reset();
    else freezePane_ = a;
    return *this;
}

// --- Attached objects ------------------------------------------------------------------------------

Worksheet& Worksheet::setHyperlink(std::string_view coordinate, Hyperlink link) {
    const CellAddress a = CellAddress::parse(coordinate);
    if (link.url.empty()) hyperlinks_.erase(a);
    else hyperlinks_[a] = std::move(link);
    return *this;
}

Worksheet& Worksheet::addDataValidation(std::string_view ranges, DataValidation validation) {
    validations_.emplace_back(parseRangeList(ranges), std::move(validation));
    return *this;
}

Worksheet& Worksheet::addConditionalRule(std::string_view rangeText, ConditionalRule rule) {
    const std::vector<CellRange> ranges = parseRangeList(rangeText);
    for (ConditionalFormat& format : conditionalFormats_) {
        if (format.ranges == ranges) {
            format.rules.push_back(std::move(rule));
            return *this;
        }
    }
    conditionalFormats_.push_back({ranges, {std::move(rule)}});
    return *this;
}

AutoFilter& Worksheet::setAutoFilter(std::string_view range) {
    AutoFilter filter;
    filter.range = CellRange::parse(range);
    return getAutoFilter().emplace(std::move(filter));
}

std::optional<AutoFilter>& Worksheet::getAutoFilter() noexcept {
    workbook_->touchRows();
    return autoFilter_;
}

Drawing& Worksheet::addDrawing(Drawing drawing) {
    if (drawing.data.empty()) throw Exception("Drawing has no image data");
    drawings_.push_back(std::move(drawing));
    return drawings_.back();
}

Chart& Worksheet::addChart(Chart chart) {
    if (chart.series.empty()) throw Exception("Chart has no series");
    charts_.push_back(std::move(chart));
    return charts_.back();
}

Worksheet& Worksheet::addRowBreak(std::uint32_t afterRow) {
    checkAddress({1, afterRow});
    rowBreaks.push_back(afterRow);
    return *this;
}

Worksheet& Worksheet::addColumnBreak(std::string_view afterColumn) {
    columnBreaks.push_back(columnIndex(afterColumn));
    return *this;
}

Worksheet& Worksheet::setSheetState(SheetState state) {
    if (state != SheetState::Visible) {
        std::size_t visible = 0;
        for (std::size_t i = 0; i < workbook_->getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_->getSheet(i);
            if (&sheet != this && sheet.getSheetState() == SheetState::Visible) ++visible;
        }
        if (visible == 0) throw Exception("A workbook must contain at least one visible sheet");
    }
    state_ = state;
    return *this;
}

// --- Inserting and deleting rows/columns --------------------------------------------------------------

namespace {

template <class T>
void moveKeys(std::map<std::uint32_t, T>& map, const formula::StructuralEdit& edit) {
    std::map<std::uint32_t, T> moved;
    for (auto& [index, item] : map) {
        if (const auto to = edit.moved(index)) moved.emplace(*to, std::move(item));
    }
    map = std::move(moved);
}

template <class T>
void moveCells(std::map<CellAddress, T>& map, const formula::StructuralEdit& edit) {
    std::map<CellAddress, T> moved;
    for (auto& [cell, item] : map) {
        if (const auto to = edit.moved(cell)) moved.emplace(*to, std::move(item));
    }
    map = std::move(moved);
}

void moveRanges(std::vector<CellRange>& ranges, const formula::StructuralEdit& edit) {
    std::vector<CellRange> moved;
    for (const CellRange& range : ranges) {
        if (const auto to = edit.moved(range)) moved.push_back(*to);
    }
    ranges = std::move(moved);
}

CellAddress clampMoved(CellAddress cell, const formula::StructuralEdit& edit) {
    if (const auto to = edit.moved(cell)) return *to;
    (edit.rows ? cell.row : cell.column) = edit.at;
    return cell;
}

}  // namespace

void Worksheet::restructure(bool rows, std::uint32_t at, std::uint32_t count, bool insert) {
    if (count == 0) return;
    const std::uint32_t limit = rows ? kMaxRow : kMaxColumn;
    if (at < 1 || at > limit) throw Exception("Row or column index out of range");
    count = std::min(count, limit - at + 1);
    formula::StructuralEdit edit{title_, rows, at, count, insert};
    if (insert) {
        const std::uint32_t used = rows ? getHighestRow() : getHighestColumnIndex();
        if (cells_.size() > 0 && used >= at && used > limit - count)
            throw Exception("Inserting would push cells off the sheet");
    }

    cells_.relocate([&](CellAddress cell) { return edit.moved(cell); });
    if (rows) moveKeys(rowDimensions_, edit);
    else moveKeys(columnDimensions_, edit);
    moveRanges(merges_, edit);
    mergeIndexReady_ = false;
    merges_.erase(std::remove_if(merges_.begin(), merges_.end(), [](const CellRange& r) { return r.isSingleCell(); }),
        merges_.end());
    if (!arrayRanges_.empty()) {
        std::vector<CellRange> arrays = arrayRanges_.items();
        moveRanges(arrays, edit);
        arrayRanges_.assign(std::move(arrays));
    }
    moveCells(hyperlinks_, edit);
    moveCells(comments_, edit);
    for (auto& [ranges, validation] : validations_) moveRanges(ranges, edit);
    validations_.erase(
        std::remove_if(validations_.begin(), validations_.end(), [](const auto& v) { return v.first.empty(); }),
        validations_.end());
    for (ConditionalFormat& format : conditionalFormats_) moveRanges(format.ranges, edit);
    conditionalFormats_.erase(std::remove_if(conditionalFormats_.begin(), conditionalFormats_.end(),
                                  [](const ConditionalFormat& f) { return f.ranges.empty(); }),
        conditionalFormats_.end());
    if (autoFilter_) {
        if (const auto range = edit.moved(autoFilter_->range)) {
            autoFilter_->range = *range;
            if (!rows) moveKeys(autoFilter_->columns, edit);
        } else {
            autoFilter_.reset();
        }
    }
    for (Drawing& drawing : drawings_) drawing.anchor = clampMoved(drawing.anchor, edit);
    for (Chart& chart : charts_) {
        chart.topLeft = clampMoved(chart.topLeft, edit);
        chart.bottomRight = clampMoved(chart.bottomRight, edit);
    }
    std::vector<std::uint32_t> breaks;
    for (std::uint32_t position : rows ? rowBreaks : columnBreaks) {
        if (const auto to = edit.moved(position)) breaks.push_back(*to);
    }
    (rows ? rowBreaks : columnBreaks) = std::move(breaks);
    moveRanges(pageSetup_.printArea, edit);
    for (ProtectedRange& range : protectedRanges) moveRanges(range.ranges, edit);
    protectedRanges.erase(std::remove_if(protectedRanges.begin(), protectedRanges.end(),
                              [](const ProtectedRange& r) { return r.ranges.empty(); }),
        protectedRanges.end());
    if (auto& repeat = rows ? pageSetup_.repeatRows : pageSetup_.repeatColumns) {
        const CellRange band =
            rows ? CellRange(1, repeat->first, 1, repeat->second) : CellRange(repeat->first, 1, repeat->second, 1);
        if (const auto to = edit.moved(band)) {
            repeat = rows ? std::pair(to->first.row, to->last.row) : std::pair(to->first.column, to->last.column);
        } else {
            repeat.reset();
        }
    }
    if (freezePane_) {
        *freezePane_ = clampMoved(*freezePane_, edit);
        if (*freezePane_ == CellAddress{1, 1}) freezePane_.reset();
    }
    selection = edit.moved(selection).value_or(CellRange());

    // The area covered by an array formula is recorded in the cell itself as well.
    for (const auto& [index, row] : cells_.rows()) {
        for (const auto& slot : row) {
            if (!slot.cell->value_.isFormula() || !slot.cell->value_.formula().arrayRange) continue;
            Formula formula = slot.cell->value_.formula();
            formula.arrayRange =
                edit.moved(*formula.arrayRange).value_or(CellRange(slot.cell->getAddress(), slot.cell->getAddress()));
            slot.cell->value_ = CellValue(std::move(formula));
        }
    }

    workbook_->rewriteFormulas([&](const std::string& formula, const Worksheet* owner) {
        return formula::applyEdit(formula, owner ? owner->title_ : std::string_view(), edit);
    });

    // A new row/column takes the look of the previous one (as in Excel).
    if (insert && at > 1) {
        const std::uint32_t source = at - 1;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> styled;  // cross position, style
        if (rows) {
            if (const auto it = cells_.rows().find(source); it != cells_.rows().end()) {
                for (const auto& slot : it->second) {
                    if (slot.cell->style_ != 0) styled.emplace_back(slot.column, slot.cell->style_);
                }
            }
        } else {
            for (const auto& [index, row] : cells_.rows()) {
                const Cell* cell = findCell({source, index});
                if (cell && cell->style_ != 0) styled.emplace_back(index, cell->style_);
            }
        }
        for (std::uint32_t i = 0; i < count; ++i) {
            for (const auto& [cross, style] : styled)
                (rows ? getCell(cross, at + i) : getCell(at + i, cross)).style_ = style;
            if (!rows) {
                if (const auto it = columnDimensions_.find(source); it != columnDimensions_.end())
                    columnDimensions_[at + i] = ColumnDimension(it->second);
            } else if (const auto it = rowDimensions_.find(source);
                it != rowDimensions_.end() && it->second.styleIndex != 0) {
                rowDimensions_[at + i].styleIndex = it->second.styleIndex;
            }
        }
    }
    touch();
}

Worksheet& Worksheet::insertNewRowBefore(std::uint32_t row, std::uint32_t count) {
    restructure(true, row, count, true);
    return *this;
}

Worksheet& Worksheet::insertNewColumnBefore(std::string_view column, std::uint32_t count) {
    restructure(false, columnIndex(column), count, true);
    return *this;
}

Worksheet& Worksheet::removeRow(std::uint32_t row, std::uint32_t count) {
    restructure(true, row, count, false);
    return *this;
}

Worksheet& Worksheet::removeColumn(std::string_view column, std::uint32_t count) {
    restructure(false, columnIndex(column), count, false);
    return *this;
}

// --- Copying ----------------------------------------------------------------------------------------------

void Worksheet::copyFrom(const Worksheet& source) {
    const bool sameBook = source.workbook_ == workbook_;
    std::unordered_map<std::uint32_t, std::uint32_t> styles;
    const auto mapped = [&](std::uint32_t index) {
        if (sameBook) return index;
        const auto it = styles.find(index);
        if (it != styles.end()) return it->second;
        const std::uint32_t to = workbook_->addStyle(source.workbook_->getStyleByIndex(index));
        styles.emplace(index, to);
        return to;
    };
    for (const auto& [index, row] : source.cells_.rows()) {
        for (const auto& slot : row) {
            Cell& cell = cells_.obtain(*this, slot.column, index, mapped(slot.cell->style_));
            cell.value_ = slot.cell->value_;
            // External workbook numbers belong to a workbook; only the result is carried over to another one.
            if (!sameBook && cell.isFormula() && formula::externalLinkOf(cell.value_.formula().text) > 0)
                cell.value_ = CellValue(cell.value_.formula().cached);
        }
    }
    columnDimensions_ = source.columnDimensions_;
    rowDimensions_ = source.rowDimensions_;
    for (auto& [index, dimension] : columnDimensions_) dimension.styleIndex = mapped(dimension.styleIndex);
    for (auto& [index, dimension] : rowDimensions_) dimension.styleIndex = mapped(dimension.styleIndex);
    defaultColumnWidth = source.defaultColumnWidth;
    defaultRowHeight = source.defaultRowHeight;
    merges_ = source.merges_;
    mergeIndexReady_ = false;
    arrayRanges_ = source.arrayRanges_;
    freezePane_ = source.freezePane_;
    hyperlinks_ = source.hyperlinks_;
    comments_ = source.comments_;
    validations_ = source.validations_;
    conditionalFormats_ = source.conditionalFormats_;
    autoFilter_ = source.autoFilter_;
    drawings_ = source.drawings_;
    charts_ = source.charts_;
    pageSetup_ = source.pageSetup_;
    pageMargins_ = source.pageMargins_;
    headerFooter_ = source.headerFooter_;
    protection_ = source.protection_;
    tabColor = source.tabColor;
    selection = source.selection;
    showGridlines = source.showGridlines;
    showHeadings = source.showHeadings;
    showZeros = source.showZeros;
    rightToLeft = source.rightToLeft;
    zoomScale = source.zoomScale;
    viewMode = source.viewMode;
    summaryBelow = source.summaryBelow;
    summaryRight = source.summaryRight;
    protectedRanges = source.protectedRanges;
    rowBreaks = source.rowBreaks;
    columnBreaks = source.columnBreaks;
}

}  // namespace sharpexcel
