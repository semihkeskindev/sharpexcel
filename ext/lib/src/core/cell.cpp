#include "sharpexcel/cell.hpp"

#include <algorithm>

#include "core/input.hpp"
#include "sharpexcel/calculation.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/number_format.hpp"
#include "sharpexcel/workbook.hpp"
#include "sharpexcel/worksheet.hpp"
#include "util/text.hpp"

namespace sharpexcel {

// --- Cell -------------------------------------------------------------------------

Cell& Cell::setValue(CellValue value) {
    sheet_->getWorkbook().getValueBinder().bind(*this, std::move(value));
    return *this;
}

Cell& Cell::setValueExplicit(const CellValue& value, DataType type) {
    if (const CellRange* array = sheet_->getArrayFormulaRange(getAddress())) {
        if (array->first != getAddress())
            throw Exception("Cannot change " + getCoordinate() + ": it is part of the array formula in " + array->toString());
        // Writing to the main cell removes the whole array formula.
        sheet_->arrayRanges_.erase(CellRange(*array));
    }
    if (value.type() != type) {
        switch (type) {
            case DataType::Null: value_ = CellValue(); break;
            case DataType::Number: {
                const auto number = text::parseNumber(text::trim(value.toString()));
                if (value.isBoolean()) value_ = value.boolean() ? 1.0 : 0.0;
                else if (number) value_ = *number;
                else throw Exception(getCoordinate() + ": '" + value.toString() + "' is not a number");
                break;
            }
            case DataType::Boolean:
                value_ = value.isNumber() ? value.number() != 0 : text::iequals(value.toString(), "true");
                break;
            case DataType::String: value_ = value.toString(); break;
            case DataType::Error: {
                const auto code = parseErrorText(value.toString());
                if (!code) throw Exception(getCoordinate() + ": '" + value.toString() + "' is not an error value");
                value_ = *code;
                break;
            }
            case DataType::RichText: value_ = RichText(value.toString()); break;
            case DataType::Formula: value_ = Formula(value.toString()); break;
        }
    } else {
        value_ = value;
    }
    sheet_->touch();
    return *this;
}

CellValue Cell::getCalculatedValue() const {
    if (!value_.isFormula() && !sheet_->getArrayFormulaRange(getAddress())) return value_;
    return sheet_->getWorkbook().getCalculation().calculateCell(*this);
}

CellValue Cell::getOldCalculatedValue() const {
    return value_.isFormula() ? CellValue(value_.formula().cached) : value_;
}

Cell& Cell::setOldCalculatedValue(Formula::Result result) {
    if (!value_.isFormula()) throw Exception(getCoordinate() + " does not contain a formula");
    Formula formula = value_.formula();
    formula.cached = std::move(result);
    value_ = CellValue(std::move(formula));
    sheet_->touch();
    return *this;
}

std::string Cell::getFormattedValue() const {
    return NumberFormat::format(getCalculatedValue(), getStyle().numberFormat,
                                sheet_->getWorkbook().getFormatOptions())
        .text;
}

const Style& Cell::getStyle() const { return sheet_->getWorkbook().getStyleByIndex(style_); }

Cell& Cell::setStyleIndex(std::uint32_t index) {
    sheet_->getWorkbook().getStyleByIndex(index);  // bounds check
    style_ = index;
    return *this;
}

// --- Value binders ------------------------------------------------------------------

void ValueBinder::bind(Cell& cell, CellValue value) const {
    if (value.isString()) {
        const std::string& s = value.string();
        if (s.size() > 1 && s.front() == '=') {
            cell.setValueExplicit(value, DataType::Formula);
            return;
        }
        // Excel uses only LF as the line break within a cell.
        if (s.find('\r') != std::string::npos)
            value = text::replaceAll(text::replaceAll(s, "\r\n", "\n"), "\r", "\n");
    }
    cell.setValueExplicit(value, value.type());
}

void AdvancedValueBinder::bind(Cell& cell, CellValue value) const {
    if (value.isString()) {
        const std::string s = value.string();
        const std::string_view trimmed = text::trim(s);
        FormatOptions options = FormatOptions::forLanguage(language_);
        if (const auto logical = detail::parseBoolean(trimmed, options.language)) {
            cell.setValueExplicit(*logical, DataType::Boolean);
            return;
        }
        if (!detail::looksLikeCode(trimmed)) {
            options.date1904 = cell.getWorksheet().getWorkbook().isDate1904();
            if (const auto parsed = detail::parseInput(s, options)) {
                cell.setValueExplicit(parsed->value, DataType::Number);
                if (!parsed->format.empty() && cell.getStyle().numberFormat == "General") {
                    Style style = cell.getStyle();
                    style.numberFormat = parsed->format;
                    cell.setStyleIndex(cell.getWorksheet().getWorkbook().addStyle(style));
                }
                return;
            }
        }
        if (s.find('\n') != std::string::npos && !cell.getStyle().alignment.wrapText) {
            Style style = cell.getStyle();
            style.alignment.wrapText = true;
            cell.setStyleIndex(cell.getWorksheet().getWorkbook().addStyle(style));
        }
    }
    ValueBinder::bind(cell, std::move(value));
}

// --- Cell storage ---------------------------------------------------------------------

namespace detail {

namespace {
bool before(const CellStore::Slot& slot, std::uint32_t column) noexcept { return slot.column < column; }
}  // namespace

Cell* CellStore::find(std::uint32_t column, std::uint32_t row) const noexcept {
    if (!last_ || lastRow_ != row) {
        const auto it = rows_.find(row);
        if (it == rows_.end()) return nullptr;
        last_ = const_cast<Row*>(&it->second);
        lastRow_ = row;
    }
    const auto slot = std::lower_bound(last_->begin(), last_->end(), column, before);
    return slot != last_->end() && slot->column == column ? slot->cell : nullptr;
}

Cell& CellStore::obtain(Worksheet& sheet, std::uint32_t column, std::uint32_t row, std::uint32_t style) {
    if (!last_ || lastRow_ != row) {
        // Files are filled row by row; keep appending at the end O(1).
        const auto it = !rows_.empty() && rows_.rbegin()->first < row ? rows_.emplace_hint(rows_.end(), row, Row())
                                                                       : rows_.try_emplace(row).first;
        last_ = &it->second;
        lastRow_ = row;
    }
    Row& cells = *last_;
    std::size_t at = cells.size();
    if (!cells.empty() && cells.back().column >= column) {
        const auto slot = std::lower_bound(cells.begin(), cells.end(), column, before);
        if (slot->column == column) return *slot->cell;
        at = static_cast<std::size_t>(slot - cells.begin());
    }
    // Stay consistent if memory runs out: leave no empty row behind and return the unfinished cell to the pool.
    struct EmptyRowGuard {
        CellStore& store;
        std::uint32_t row;
        ~EmptyRowGuard() {
            if (!store.last_ || !store.last_->empty()) return;
            store.rows_.erase(row);
            store.last_ = nullptr;
        }
    } guard{*this, row};
    if (columns_.size() < column) columns_.resize(column);
    if (free_.empty()) {
        free_.reserve(1);
        free_.push_back(&pool_.emplace_back(sheet, column, row, style));
    }
    Cell* const cell = free_.back();
    cells.insert(cells.begin() + static_cast<std::ptrdiff_t>(at), {column, cell});
    free_.pop_back();
    cell->column_ = column;
    cell->row_ = row;
    cell->style_ = style;
    ++count_;
    ++columns_[column - 1];
    return *cell;
}

std::pair<std::uint32_t, std::uint32_t> CellStore::columnBounds() const noexcept {
    std::uint32_t last = static_cast<std::uint32_t>(columns_.size());
    while (last > 0 && columns_[last - 1] == 0) --last;  // an interrupted insertion may have left a zero
    if (last == 0) return {1, 1};
    std::uint32_t first = 1;
    while (columns_[first - 1] == 0) ++first;
    return {first, last};
}

void CellStore::recycle(Cell* cell) noexcept {
    cell->value_ = CellValue();
    cell->style_ = 0;
    free_.push_back(cell);
    --count_;
}

void CellStore::erase(std::uint32_t column, std::uint32_t row) {
    const auto it = rows_.find(row);
    if (it == rows_.end()) return;
    const auto slot = std::lower_bound(it->second.begin(), it->second.end(), column, before);
    if (slot == it->second.end() || slot->column != column) return;
    free_.reserve(free_.size() + 1);
    recycle(slot->cell);
    it->second.erase(slot);
    --columns_[column - 1];
    while (!columns_.empty() && columns_.back() == 0) columns_.pop_back();
    if (it->second.empty()) {
        rows_.erase(it);
        last_ = nullptr;
    }
}

void CellStore::clear() {
    rows_.clear();
    pool_.clear();
    free_.clear();
    columns_.clear();
    count_ = 0;
    last_ = nullptr;
}

}  // namespace detail

}  // namespace sharpexcel
