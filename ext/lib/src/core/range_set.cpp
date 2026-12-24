#include "sharpexcel/range_set.hpp"

#include <algorithm>
#include <map>
#include <numeric>
#include <queue>
#include <utility>

namespace sharpexcel::detail {

namespace {

constexpr std::uint32_t kLeaves = 1u << 20;  // number of rows (1,048,576)
static_assert(kMaxRow == kLeaves);

int levelOf(std::uint32_t node) noexcept {
    int level = 20;
    while (node > 1) node >>= 1, --level;
    return level;
}

/// Numbers of the blocks that make up a range of rows (binary tree with root 1).
template <class F>
void forEachBlock(const CellRange& range, F&& f) {
    std::uint32_t low = range.first.row - 1 + kLeaves, high = range.last.row + kLeaves;
    for (; low < high; low >>= 1, high >>= 1) {
        if (low & 1) f(low++);
        if (high & 1) f(--high);
    }
}

}  // namespace

void RangeSet::index(std::size_t item) {
    const CellRange& range = items_[item];
    forEachBlock(range, [&](std::uint32_t block) {
        std::vector<std::uint32_t>& list = blocks_[block];
        const auto at = std::upper_bound(list.begin(), list.end(), range.first.column,
                                         [&](std::uint32_t column, std::uint32_t other) { return column < items_[other].first.column; });
        list.insert(at, static_cast<std::uint32_t>(item));
        levels_ |= 1u << levelOf(block);
    });
}

void RangeSet::unindex(std::size_t item) {
    const CellRange range = items_[item];
    forEachBlock(range, [&](std::uint32_t block) {
        const auto it = blocks_.find(block);
        if (it == blocks_.end()) return;
        std::vector<std::uint32_t>& list = it->second;
        list.erase(std::remove(list.begin(), list.end(), static_cast<std::uint32_t>(item)), list.end());
        if (list.empty()) blocks_.erase(it);
    });
}

void RangeSet::add(const CellRange& range) {
    if (const CellRange* same = find(range.first); same && *same == range) return;
    items_.push_back(range);
    index(items_.size() - 1);
}

void RangeSet::assign(std::vector<CellRange> items) {
    blocks_.clear();
    levels_ = 0;
    items_ = std::move(items);
    for (std::size_t i = 0; i < items_.size(); ++i) index(i);
}

void RangeSet::erase(const CellRange& range) {
    const CellRange* const found = find(range.first);
    if (!found || *found != range) return;
    const auto at = static_cast<std::size_t>(found - items_.data());
    unindex(at);
    if (at + 1 < items_.size()) {
        unindex(items_.size() - 1);
        items_[at] = items_.back();
        items_.pop_back();
        index(at);
    } else {
        items_.pop_back();
    }
}

const CellRange* RangeSet::find(CellAddress address) const noexcept {
    if (items_.empty() || address.row < 1 || address.row > kMaxRow) return nullptr;
    std::uint32_t block = address.row - 1 + kLeaves;
    for (int level = 0; block > 0; block >>= 1, ++level) {
        if (!(levels_ >> level & 1)) continue;
        const auto it = blocks_.find(block);
        if (it == blocks_.end()) continue;
        const auto next = std::upper_bound(it->second.begin(), it->second.end(), address.column,
                                           [&](std::uint32_t column, std::uint32_t other) { return column < items_[other].first.column; });
        if (next == it->second.begin()) continue;
        const CellRange& candidate = items_[*std::prev(next)];
        if (candidate.contains(address)) return &candidate;
    }
    return nullptr;
}

const CellRange* RangeSet::overlapping(const CellRange& range) const noexcept {
    // For a range with few rows, look at the blocks of each row; with many rows it is cheaper to go through the
    // items.
    if (static_cast<std::uint64_t>(range.rowCount()) * 4 >= items_.size()) {
        for (const CellRange& item : items_) {
            if (item.intersects(range)) return &item;
        }
        return nullptr;
    }
    for (std::uint32_t row = range.first.row; row <= range.last.row; ++row) {
        std::uint32_t block = row - 1 + kLeaves;
        for (int level = 0; block > 0; block >>= 1, ++level) {
            if (!(levels_ >> level & 1)) continue;
            const auto it = blocks_.find(block);
            if (it == blocks_.end()) continue;
            const auto next = std::upper_bound(it->second.begin(), it->second.end(), range.last.column,
                                               [&](std::uint32_t column, std::uint32_t other) { return column < items_[other].first.column; });
            if (next == it->second.begin()) continue;
            const CellRange& candidate = items_[*std::prev(next)];
            if (candidate.last.column >= range.first.column) return &candidate;
        }
    }
    return nullptr;
}

std::vector<CellRange> keepDisjoint(std::vector<CellRange> ranges) {
    std::vector<std::size_t> order(ranges.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return ranges[a].first.row < ranges[b].first.row; });
    std::vector<bool> kept(ranges.size());
    // Sweep from top to bottom: the ranges open on the current row are kept ordered by their first column.
    std::map<std::uint32_t, std::size_t> open;
    using Ending = std::pair<std::uint32_t, std::uint32_t>;  // last row, first column
    std::priority_queue<Ending, std::vector<Ending>, std::greater<>> endings;
    for (const std::size_t i : order) {
        const CellRange& range = ranges[i];
        while (!endings.empty() && endings.top().first < range.first.row) {
            open.erase(endings.top().second);
            endings.pop();
        }
        const auto next = open.upper_bound(range.last.column);
        if (next != open.begin() && ranges[std::prev(next)->second].last.column >= range.first.column) continue;
        open.emplace(range.first.column, i);
        endings.emplace(range.last.row, range.first.column);
        kept[i] = true;
    }
    std::size_t out = 0;
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        if (kept[i]) ranges[out++] = ranges[i];
    }
    ranges.resize(out);
    return ranges;
}

}  // namespace sharpexcel::detail
