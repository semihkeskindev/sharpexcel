// Calculation engine: evaluates the tree, orders dependent cells and keeps the results.
#pragma once

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "calc/function.hpp"
#include "calc/value.hpp"
#include "formula/parser.hpp"
#include "sharpexcel/calculation.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/workbook.hpp"
#include "util/guard.hpp"

namespace sharpexcel::calc {

/// First positions of the values in a row or column; for repeated exact-match lookups.
struct NumberHash {
    std::size_t operator()(double v) const noexcept {
        return detail::TextHash()(std::string_view(reinterpret_cast<const char*>(&v), sizeof v));
    }
};

class LookupIndex {
public:
    void add(const Value& v, std::uint32_t position);
    /// -1 if not found
    std::int64_t find(const Value& v) const;

private:
    std::unordered_map<double, std::uint32_t, NumberHash> numbers_;
    std::unordered_map<std::string, std::uint32_t, detail::TextHash> strings_;
    std::int64_t boolean_[2] = {-1, -1};
};

class Engine {
public:
    explicit Engine(Workbook& workbook);

    // --- Public interface ---
    CellValue calculateCell(const Cell& cell);
    Value calculateText(std::string_view formula, const Worksheet& sheet, CellAddress at, bool arrayMode);
    void clearCache();
    /// The value of a cell has changed. If all results come from cells above it or to the left in the same row, only
    /// the cell's own result is dropped; otherwise returns false, and all of them have to go. Without this, code that
    /// fills a sheet row by row and reads each result at once would calculate all earlier rows again for every new one.
    bool forget(const Cell& cell) noexcept;
    void registerFunction(std::string name, int minimum, int maximum, Calculation::UserFunction function);

    // --- Operations used by functions ---------
    Workbook& workbook() const noexcept { return workbook_; }
    Value evaluate(const formula::Node& node, Context& context);
    /// Value of the cell; its result if it holds a formula.
    Value cellValue(const Worksheet& sheet, CellAddress address);
    Value valueOf(const Cell& cell);
    /// Reduces a reference (by implicit intersection) or an array (to its top left element) to a single value.
    Value toScalar(const Value& v, const Context& context);
    /// Expands a reference into a matrix; the result is kept for the duration of the pass.
    std::shared_ptr<const Array> areaArray(const Area& area);
    Array toArray(const Value& v);
    /// Limits a whole column/row reference to the used area of the workbook.
    CellRange clamp(const CellRange& range);
    /// Lookup index for an area with a single row or column.
    const LookupIndex& lookupIndex(const Area& vector);

    /// Visits the non-empty cells of the area: f(value, cell)
    template <class F>
    void forEachCell(const Area& area, F&& f) {
        noteRead(area.range.last);
        for (const auto& row : area.sheet->rows(area.range.first.row, area.range.last.row)) {
            for (auto it = row.from(area.range.first.column); it != row.end(); ++it) {
                if (it->getColumn() > area.range.last.column) break;
                poll_();
                f(valueOf(*it), *it);
            }
        }
    }

    double now() noexcept {
        noteRead(kEverything);
        return now_;
    }
    std::mt19937_64& random() noexcept {
        noteRead(kEverything);
        return random_;
    }
    /// Has to be called when a result uses anything about cells, with the last of them in the order of rows and
    /// columns.
    void noteRead(CellAddress last) noexcept { lastRead_ = std::max(lastRead_, last); }
    /// Has to be called when a result depends on which rows are hidden.
    void noteHiddenRows() noexcept { hiddenRowsRead_ = true; }
    bool dependsOnRows() const noexcept { return hiddenRowsRead_; }
    /// For results that may be different after any change of the workbook
    static constexpr CellAddress kEverything{kMaxColumn, kMaxRow};
    Value applyBinary(formula::BinaryOp op, const Value& a, const Value& b);
    /// Long loops pass through here; throws when the time limit is exceeded.
    void poll(std::size_t work = 1) { poll_(work); }

private:
    using Node = formula::Node;

    struct UserFunction {
        int minimum;
        int maximum;
        Calculation::UserFunction call;
    };
    /// Recursion limit exceeded: this cell has to be calculated first.
    struct NeedCell {
        const Cell* cell;
    };
    /// A custom function has changed the workbook. The cells of the calculation may be gone, so all of it is given up.
    struct WorkbookChanged {};
    /// A cell that could not be calculated. Without remembering it, every cell that depends on it would repeat
    /// the same failed calculation: a balance column of 50,000 rows with a broken first cell would take half an
    /// hour.
    struct Failure {
        std::shared_ptr<const std::string> message;
        /// 0: final. Otherwise the loop was closed on the cell with this position among those being calculated;
        /// if that cell can be calculated after all (a loop in the branch IF does not take, for instance), the
        /// error is void as well.
        int pending = 0;
    };
    struct CellFailure : CalculationException {
        explicit CellFailure(Failure f) : CalculationException(*f.message), failure(std::move(f)) {}
        Failure failure;
    };
    struct NameTree {
        std::shared_ptr<const Node> root;
        std::string error;  ///< if the formula could not be parsed
    };

    /// Every calculation starts here.
    template <class F>
    auto enter(const F& calculate);
    Value textValue(std::string_view formula, const Worksheet& sheet, CellAddress at, bool arrayMode);
    void refresh();
    Value formulaValue(const Cell& cell);
    void resolve(const Cell& cell);
    void compute(const Cell& cell, const Node& root, bool unsupported);
    void settle(std::size_t mark, int order, bool failed, int pending) noexcept;
    struct Dependencies {
        std::vector<const Cell*> cells;
        bool unsupported = false;
        std::unordered_set<const DefinedName*> names;  ///< names already looked into
    };
    void collect(const Node& node, const Worksheet& sheet, Dependencies& found, int depth);
    const NameTree& nameTree(const DefinedName& name);

    Value reference(const formula::Reference& ref, const Context& context);
    Value definedName(const Node& node, Context& context);
    Value function(const Node& node, Context& context);
    Value userFunction(const UserFunction& f, const Node& node, Context& context);
    Value binary(const Node& node, Context& context);
    Value combine(formula::BinaryOp op, const Value& a, const Value& b);
    std::size_t stackUsed() const noexcept;
    Value unary(const Node& node, Context& context);
    Value operand(const Node& node, Context& context);
    Areas areasOf(const Node& node, Context& context);

    Workbook& workbook_;
    std::uint64_t revision_ = 0;
    double now_ = 0;
    std::mt19937_64 random_;
    std::uint32_t usedRows_ = 1;
    std::uint32_t usedColumns_ = 1;
    CellAddress lastRead_{0, 0};  ///< the last cell, row by row, that a stored result depends on
    bool hiddenRowsRead_ = false;

    std::unordered_map<const Cell*, Value> results_;
    std::unordered_map<const Cell*, std::shared_ptr<Array>> arrayResults_;
    std::unordered_map<const Cell*, Failure> failures_;
    std::vector<const Cell*> pending_;                 ///< cells whose error is not final yet
    std::unordered_map<const Cell*, int> evaluating_;  ///< cells being calculated, with their positions starting at 1
    const Cell* current_ = nullptr;
    int nesting_ = 0;
    int nameDepth_ = 0;
    int nameUses_ = 0;
    std::uintptr_t stackBase_ = 0;  ///< stack position of the call from outside; 0 when nothing is being calculated
    detail::Poll poll_;

    std::unordered_map<std::string, std::shared_ptr<const Array>> areaCache_;
    std::size_t cachedItems_ = 0;
    std::unordered_map<std::string, LookupIndex> lookupCache_;
    std::unordered_set<std::string> settledAreas_;  ///< areas with no uncalculated formulas left
    std::unordered_map<std::string, NameTree> nameTrees_;
    std::unordered_map<std::string, UserFunction> userFunctions_;
};

}  // namespace sharpexcel::calc
