// Cell and cell storage.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/style.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {

class Workbook;
class Worksheet;
namespace detail {
class CellStore;
struct Access;
}  // namespace detail

/// A cell of a worksheet. Not copyable; keep it as `Cell& c = sheet.getCell("A1")`.
/// The reference stays valid until the cell is deleted (even when rows are inserted).
class Cell {
public:
    Cell(Worksheet& sheet, std::uint32_t column, std::uint32_t row, std::uint32_t style) noexcept
        : sheet_(&sheet), column_(column), row_(row), style_(style) {}
    Cell(const Cell&) = delete;
    Cell& operator=(const Cell&) = delete;

    std::uint32_t getColumn() const noexcept { return column_; }
    std::uint32_t getRow() const noexcept { return row_; }
    CellAddress getAddress() const noexcept { return {column_, row_}; }
    std::string getCoordinate() const { return getAddress().toString(); }
    Worksheet& getWorksheet() const noexcept { return *sheet_; }

    const CellValue& getValue() const noexcept { return value_; }
    DataType getDataType() const noexcept { return value_.type(); }
    bool isFormula() const noexcept { return value_.isFormula(); }

    /// Text starting with "=" becomes a formula; other values keep their type. Text that contains a number
    /// ("00123") stays text; use AdvancedValueBinder for automatic conversion.
    Cell& setValue(CellValue value);
    /// Stores the value with the given type: setValueExplicit("=x", DataType::String)
    Cell& setValueExplicit(const CellValue& value, DataType type);

    /// Calculates formulas; returns any other value as it is.
    CellValue getCalculatedValue() const;
    /// The last result of the formula as stored in the file (not recalculated).
    CellValue getOldCalculatedValue() const;
    /// Replaces the stored result; throws if the cell does not contain a formula.
    Cell& setOldCalculatedValue(Formula::Result result);
    /// The text shown on screen, using the cell's number format.
    std::string getFormattedValue() const;

    const Style& getStyle() const;
    std::uint32_t getStyleIndex() const noexcept { return style_; }
    Cell& setStyleIndex(std::uint32_t index);

private:
    friend class Workbook;
    friend class Worksheet;
    friend class detail::CellStore;
    Worksheet* sheet_;
    std::uint32_t column_;
    std::uint32_t row_;
    std::uint32_t style_;
    CellValue value_;
};

/// Rule that turns user input into a cell value. Replaced with Workbook::setValueBinder.
class ValueBinder {
public:
    virtual ~ValueBinder() = default;
    virtual void bind(Cell& cell, CellValue value) const;
};

/// Interprets text as if it had been typed into Excel: "12.5%", "$1,250.00", "2026-12-23", "14:30" and "TRUE"
/// become numbers, dates or booleans, and a matching number format is assigned.
class AdvancedValueBinder : public ValueBinder {
public:
    /// language: sets the decimal and thousands separators and the date order ("de": 1.250,00)
    explicit AdvancedValueBinder(std::string language = "en") : language_(std::move(language)) {}
    void bind(Cell& cell, CellValue value) const override;

private:
    std::string language_;
};

namespace detail {

/// Keeps cells in row order; their addresses are stable.
class CellStore {
public:
    struct Slot {
        std::uint32_t column;
        Cell* cell;
    };
    using Row = std::vector<Slot>;
    using Rows = std::map<std::uint32_t, Row>;

    Cell* find(std::uint32_t column, std::uint32_t row) const noexcept;
    Cell& obtain(Worksheet& sheet, std::uint32_t column, std::uint32_t row, std::uint32_t style);
    void erase(std::uint32_t column, std::uint32_t row);
    void clear();

    const Rows& rows() const noexcept { return rows_; }
    std::size_t size() const noexcept { return count_; }
    /// First and last used column; {1, 1} if there are no cells. Speed does not depend on the number of rows.
    std::pair<std::uint32_t, std::uint32_t> columnBounds() const noexcept;

    /// Moves cells in bulk; a cell is deleted if move returns nullopt.
    template <class F>
    void relocate(F&& move) {
        Rows moved;
        std::vector<Cell*> dropped;
        std::vector<std::uint32_t> columns;
        for (const auto& [index, row] : rows_) {
            for (const Slot& slot : row) {
                if (const auto to = move(CellAddress{slot.column, index})) {
                    moved[to->row].push_back({to->column, slot.cell});
                    if (columns.size() < to->column) columns.resize(to->column);
                    ++columns[to->column - 1];
                } else {
                    dropped.push_back(slot.cell);
                }
            }
        }
        free_.reserve(free_.size() + dropped.size());
        // Nothing from here on throws: either all cells move or none do.
        for (auto& [index, row] : moved) {
            for (Slot& slot : row) {
                slot.cell->column_ = slot.column;
                slot.cell->row_ = index;
            }
        }
        for (Cell* cell : dropped) recycle(cell);
        rows_.swap(moved);
        columns_.swap(columns);
        last_ = nullptr;
    }

private:
    void recycle(Cell* cell) noexcept;

    Rows rows_;
    std::deque<Cell> pool_;
    std::vector<Cell*> free_;
    std::vector<std::uint32_t> columns_;  ///< number of cells per column; trailing zeros are not kept
    std::size_t count_ = 0;
    // Consecutive accesses are mostly to the same row; remember the last one.
    mutable Row* last_ = nullptr;
    mutable std::uint32_t lastRow_ = 0;
};

}  // namespace detail

}  // namespace sharpexcel
