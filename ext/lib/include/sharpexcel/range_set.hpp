// A set of ranges that do not overlap (for the areas covered by array formulas).
#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "sharpexcel/coordinate.hpp"

namespace sharpexcel::detail {

/// Looking up the range of a cell does not slow down with the number of ranges: the rows of each range are
/// split into blocks whose sizes are powers of two, and a lookup checks the at most 21 blocks that contain the
/// row.
class RangeSet {
public:
    const std::vector<CellRange>& items() const noexcept { return items_; }
    bool empty() const noexcept { return items_.empty(); }
    void add(const CellRange& range);
    void assign(std::vector<CellRange> items);
    /// Removes the range if it is in the set; the last item takes its place.
    void erase(const CellRange& range);
    /// An item that overlaps the given range, or nullptr.
    const CellRange* overlapping(const CellRange& range) const noexcept;
    /// The range that contains the cell, or nullptr. Valid until the set changes.
    const CellRange* find(CellAddress address) const noexcept;

private:
    void index(std::size_t item);
    void unindex(std::size_t item);
    std::vector<CellRange> items_;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> blocks_;  ///< block → items ordered by column
    std::uint32_t levels_ = 0;                                              ///< bit mask of the block sizes in use
};

/// Of overlapping items, keeps the one on the earliest row; the order of the rest is preserved.
std::vector<CellRange> keepDisjoint(std::vector<CellRange> ranges);

}  // namespace sharpexcel::detail
