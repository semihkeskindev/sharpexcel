// Cell grid ↔ pixel conversion (for placing pictures, charts and comments).
#pragma once

#include <cstdint>
#include <map>
#include <vector>

#include "sharpexcel/workbook.hpp"
#include "sharpexcel/worksheet.hpp"

namespace sharpexcel::io {

constexpr double kMaxRowPoints = 409.5;       ///< the largest row height Excel accepts
constexpr double kMaxColumnCharacters = 255;  ///< and column width

double defaultRowPoints(const Worksheet& sheet);

/// Row heights that are written in the file but were not set by hand (automatic). They are not passed on to
/// RowDimension; they are only needed to calculate the size of drawings.
using RowHeights = std::map<std::uint32_t, double>;

struct GridPoint {
    std::uint32_t column = 1, row = 1;  ///< cell
    int x = 0, y = 0;                   ///< distance from the top left corner of the cell (pixels)
};

/// Pixel sizes of rows and columns. Built once for all drawings on a sheet; lookups do not depend on the number
/// of rows, so a file full of hidden rows does not cost a million steps for every comment.
class Grid {
public:
    explicit Grid(const Worksheet& sheet, const RowHeights* automatic = nullptr);

    int columnWidth(std::uint32_t column) const { return columns_.size(column); }
    int rowHeight(std::uint32_t row) const { return rows_.size(row); }
    /// Moves right and down from a point by the given amounts.
    GridPoint advance(GridPoint from, int width, int height) const;
    /// Pixel distance between two points.
    void distance(const GridPoint& a, const GridPoint& b, int& width, int& height) const;

private:
    class Axis {
    public:
        void reset(int normal, std::uint32_t count) { normal_ = normal, count_ = count; }
        /// A row/column of unusual size; added in increasing order.
        void add(std::uint32_t index, int size);
        int size(std::uint32_t index) const;
        std::int64_t start(std::uint32_t index) const;
        /// The row/column that contains the pixel; offset becomes the distance from its start.
        std::uint32_t locate(std::int64_t& offset) const;

    private:
        struct Special {
            std::uint32_t index;
            int size;
            std::int64_t start;
        };
        int normal_ = 0;
        std::uint32_t count_ = 0;
        std::vector<Special> specials_;
    };
    Axis columns_, rows_;
};

/// For outputs that write every cell, such as HTML: a tiny file whose only cell is at XFD1048576 must not
/// produce billions of empty cells. WriterException if the area is very large and almost empty.
void requireDenseArea(const Worksheet& sheet, std::uint64_t rows, std::uint64_t columns, std::uint64_t allowance);

}  // namespace sharpexcel::io
