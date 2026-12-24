#include "io/layout.hpp"

#include <algorithm>
#include <cmath>

#include "core/text_width.hpp"
#include "sharpexcel/error.hpp"

namespace sharpexcel::io {

double defaultRowPoints(const Worksheet& sheet) {
    if (sheet.defaultRowHeight > 0) return std::min(sheet.defaultRowHeight, kMaxRowPoints);
    const double size = sheet.getWorkbook().getStyleByIndex(0).font.size;
    return size == 11 ? 15 : std::round(size * 1.3 * 4) / 4;
}

void Grid::Axis::add(std::uint32_t index, int size) {
    if (size == normal_) return;
    const std::int64_t at = start(index);
    specials_.push_back({index, size, at});
}

int Grid::Axis::size(std::uint32_t index) const {
    const auto it = std::lower_bound(
        specials_.begin(), specials_.end(), index, [](const Special& s, std::uint32_t i) { return s.index < i; });
    return it != specials_.end() && it->index == index ? it->size : normal_;
}

std::int64_t Grid::Axis::start(std::uint32_t index) const {
    const auto it = std::lower_bound(
        specials_.begin(), specials_.end(), index, [](const Special& s, std::uint32_t i) { return s.index < i; });
    if (it == specials_.begin()) return static_cast<std::int64_t>(index - 1) * normal_;
    const Special& last = *std::prev(it);
    return last.start + last.size + static_cast<std::int64_t>(index - last.index - 1) * normal_;
}

std::uint32_t Grid::Axis::locate(std::int64_t& offset) const {
    offset = std::max<std::int64_t>(offset, 0);
    const auto it = std::upper_bound(
        specials_.begin(), specials_.end(), offset, [](std::int64_t o, const Special& s) { return o < s.start; });
    std::uint32_t index = 1;
    if (it != specials_.begin()) {
        const Special& last = *std::prev(it);
        if (offset < last.start + last.size) {
            offset -= last.start;
            return last.index;
        }
        index = last.index + 1;
        offset -= last.start + last.size;
    }
    if (index >= count_ || normal_ == 0) return count_;
    const std::int64_t steps = std::min<std::int64_t>(offset / normal_, count_ - index);
    offset -= steps * normal_;
    return index + static_cast<std::uint32_t>(steps);
}

Grid::Grid(const Worksheet& sheet, const RowHeights* automatic) {
    const double digit = detail::maxDigitWidth(sheet.getWorkbook().getStyleByIndex(0).font);
    const auto columnSize = [&](double characters) {
        return static_cast<int>(std::lround(std::clamp(characters, 0.0, kMaxColumnCharacters) * digit));
    };
    columns_.reset(columnSize(sheet.defaultColumnWidth > 0 ? sheet.defaultColumnWidth : 9.140625), kMaxColumn);
    for (const auto& [index, d] : sheet.getColumnDimensions()) {
        if (!d.visible) columns_.add(index, 0);
        else if (d.width >= 0) columns_.add(index, columnSize(d.width));
    }

    const auto rowSize = [](double points) {
        return static_cast<int>(std::lround(std::clamp(points, 0.0, kMaxRowPoints) * 4 / 3));
    };
    const int normal = rowSize(defaultRowPoints(sheet));
    rows_.reset(normal, kMaxRow);
    static const RowHeights kNone;
    const RowHeights& heights = automatic ? *automatic : kNone;
    auto height = heights.begin();
    const auto addAutomatic = [&](std::uint32_t before) {
        for (; height != heights.end() && height->first < before; ++height)
            rows_.add(height->first, rowSize(height->second));
    };
    for (const auto& [index, d] : sheet.getRowDimensions()) {
        addAutomatic(index);
        int size = normal;
        if (height != heights.end() && height->first == index) size = rowSize((height++)->second);
        if (!d.visible) size = 0;
        else if (d.height >= 0) size = rowSize(d.height);
        rows_.add(index, size);
    }
    addAutomatic(kMaxRow + 1);
}

GridPoint Grid::advance(GridPoint from, int width, int height) const {
    std::int64_t x = columns_.start(from.column) + from.x + width, y = rows_.start(from.row) + from.y + height;
    GridPoint to;
    to.column = columns_.locate(x);
    to.row = rows_.locate(y);
    to.x = static_cast<int>(std::min<std::int64_t>(x, 30000));
    to.y = static_cast<int>(std::min<std::int64_t>(y, 30000));
    return to;
}

void Grid::distance(const GridPoint& a, const GridPoint& b, int& width, int& height) const {
    const auto between = [](std::int64_t from, std::int64_t to) {
        return static_cast<int>(std::clamp<std::int64_t>(to - from, 0, 100000));
    };
    width = between(columns_.start(a.column) + a.x, columns_.start(b.column) + b.x);
    height = between(rows_.start(a.row) + a.y, rows_.start(b.row) + b.y);
}

void requireDenseArea(const Worksheet& sheet, std::uint64_t rows, std::uint64_t columns, std::uint64_t allowance) {
    const std::uint64_t area = rows * columns;
    if (area > allowance && area / 64 > sheet.getCellCount())
        throw WriterException("Sheet '" + sheet.getTitle() + "' spans " + std::to_string(rows) + " rows and " +
            std::to_string(columns) + " columns but is almost empty; refusing to write every blank cell");
}

}  // namespace sharpexcel::io
