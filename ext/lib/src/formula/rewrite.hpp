// Rewrites formula text without touching a single character outside the references.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/coordinate.hpp"

namespace sharpexcel::formula {

/// Inserting or deleting rows or columns on a sheet.
struct StructuralEdit {
    std::string sheet;
    bool rows = true;        ///< false: columns
    std::uint32_t at = 1;    ///< the row/column where the operation starts
    std::uint32_t count = 1;
    bool insert = true;      ///< false: deletion

    /// Moves a single position; nullopt if it was deleted or pushed off the sheet.
    std::optional<std::uint32_t> moved(std::uint32_t position) const noexcept;
    std::optional<CellAddress> moved(CellAddress cell) const noexcept;
    /// Grows, shrinks or moves a range; nullopt if it was deleted entirely.
    std::optional<CellRange> moved(const CellRange& range) const noexcept;
};

/// Applies a row/column operation to the references in a formula. ownSheet: the sheet the formula is on.
std::string applyEdit(std::string_view formula, std::string_view ownSheet, const StructuralEdit& edit);

/// Shifts relative references (as when copying a formula to another cell).
std::string shiftReferences(std::string_view formula, std::int64_t columns, std::int64_t rows);

std::string renameSheet(std::string_view formula, std::string_view from, std::string_view to);
/// Turns references to a deleted sheet into #REF!.
std::string removeSheet(std::string_view formula, std::string_view name);

/// The prefix that Excel 2010+ functions need in files: CONCAT( → _xlfn.CONCAT(
std::string addFunctionPrefixes(std::string_view formula);
std::string stripFunctionPrefixes(std::string_view formula);

/// The highest external file number in the formula: [2]Sheet1!A1 → 2; 0 if there are no external references.
int externalLinkOf(std::string_view formula);

/// Excel table (ListObject). Not part of the workbook model; only used on reading, to convert references such
/// as Table1[Column] to ordinary ranges.
struct Table {
    std::string name, sheet;
    CellRange range;
    std::uint32_t headerRows = 1, totalsRows = 0;
    std::map<std::string, std::uint32_t> columns;  ///< lowercase column name → its position in the table
};

class TableSet {
public:
    void add(Table table);
    bool empty() const noexcept { return tables_.empty(); }
    const Table* find(std::string_view name) const;

private:
    std::map<std::string, Table> tables_;  ///< key: lowercase name
};

/// Table1[Amount] → Data!$D$2:$D$20, Table1[[#This Row],[Quantity]] → $C5. cell: the cell of the formula.
std::string resolveTables(std::string_view formula, const TableSet& tables, std::string_view ownSheet, const std::optional<CellAddress>& cell);

}  // namespace sharpexcel::formula
