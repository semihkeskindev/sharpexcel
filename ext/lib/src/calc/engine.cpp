#include "calc/engine.hpp"

#include <algorithm>
#include <cmath>

#include "sharpexcel/datetime.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

namespace {

using formula::BinaryOp;
using Kind = formula::Node::Kind;

/// Once more cells than this are being calculated inside one another, the rest of the chain is processed with
/// an explicit list instead of the stack; even chains of 100,000 cells do not overflow it.
constexpr int kMaxNesting = 60;
/// Stack available to the evaluation. Deeply nested formulas that call each other through indirect references
/// (INDIRECT) could otherwise use up the stack before reaching the limit on the number of cells.
#if defined(__SANITIZE_ADDRESS__)
#define SHARPEXCEL_LARGE_FRAMES 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SHARPEXCEL_LARGE_FRAMES 1
#endif
#endif
#ifdef SHARPEXCEL_LARGE_FRAMES
constexpr std::size_t kMaxStack = 4u << 20;
#else
constexpr std::size_t kMaxStack = 640u << 10;
#endif
constexpr std::size_t kMaxCachedItems = 4000000;
/// Total number of times names may be expanded while one cell is calculated: a few names that each use the next
/// one a hundred times could otherwise keep a single cell busy forever.
constexpr int kMaxNameUses = 100000;
constexpr std::size_t kMaxAreas = 1u << 20;

std::string areaKey(const Area& area) {
    const CellRange& r = area.range;
    std::string key(sizeof(const Worksheet*) + 4 * sizeof(std::uint32_t), '\0');
    char* p = key.data();
    const auto put = [&](const auto& v) {
        std::copy_n(reinterpret_cast<const char*>(&v), sizeof v, p);
        p += sizeof v;
    };
    put(area.sheet);
    put(r.first.column);
    put(r.first.row);
    put(r.last.column);
    put(r.last.row);
    return key;
}

std::string locationOf(const Cell& cell) {
    return quoteSheetName(cell.getWorksheet().getTitle()) + "!" + cell.getCoordinate();
}

/// Matrix operations can produce results such as ∞ − ∞. NaN cannot be ordered: if it reached SMALL or MEDIAN,
/// the behavior of std::sort would be undefined.
bool hasNonFinite(const Array& a) noexcept {
    return std::any_of(
        a.items.begin(), a.items.end(), [](const Value& v) { return v.isNumber() && !std::isfinite(v.number()); });
}

/// Broadcasting rule: a single row/column is repeated, positions beyond the end become #N/A.
const Value& broadcast(const Array& a, std::uint32_t r, std::uint32_t c, const Value& outside) {
    if (a.rows == 1) r = 0;
    if (a.columns == 1) c = 0;
    return r < a.rows && c < a.columns ? a.at(r, c) : outside;
}

}  // namespace

// --- Lookup index --------------------------------------------------------------------

void LookupIndex::add(const Value& v, std::uint32_t position) {
    if (v.isNumber()) numbers_.emplace(v.number() == 0 ? 0.0 : v.number(), position);
    else if (v.isString()) strings_.emplace(text::lower(v.string()), position);
    else if (v.isBoolean() && boolean_[v.boolean()] < 0) boolean_[v.boolean()] = position;
}

std::int64_t LookupIndex::find(const Value& v) const {
    if (v.isNumber()) {
        const auto it = numbers_.find(v.number() == 0 ? 0.0 : v.number());
        return it == numbers_.end() ? std::int64_t{-1} : std::int64_t{it->second};
    }
    if (v.isString()) {
        const auto it = strings_.find(text::lower(v.string()));
        return it == strings_.end() ? std::int64_t{-1} : std::int64_t{it->second};
    }
    return v.isBoolean() ? boolean_[v.boolean()] : -1;
}

// --- Cache -------------------------------------------------------------------------------

Engine::Engine(Workbook& workbook) : workbook_(workbook), random_(std::random_device{}()) {}

void Engine::clearCache() {
    results_.clear();
    failures_.clear();
    pending_.clear();
    arrayResults_.clear();
    areaCache_.clear();
    lookupCache_.clear();
    settledAreas_.clear();
    nameTrees_.clear();
    cachedItems_ = 0;
    lastRead_ = {0, 0};
    hiddenRowsRead_ = false;
    revision_ = 0;
}

bool Engine::forget(const Cell& cell) noexcept {
    const CellAddress at = cell.getAddress();
    if (revision_ != workbook_.revision() || !(lastRead_ < at)) return false;
    // A custom function that changes the workbook is noticed by the revision.
    if (stackBase_ != 0 || !cell.getWorksheet().getArrayFormulaRanges().empty()) return false;
    results_.erase(&cell);
    failures_.erase(&cell);
    arrayResults_.erase(&cell);
    usedRows_ = std::max(usedRows_, at.row);
    usedColumns_ = std::max(usedColumns_, at.column);
    return true;
}

void Engine::refresh() {
    if (revision_ == workbook_.revision()) return;
    clearCache();
    revision_ = workbook_.revision();
    now_ = Date::now(workbook_.isDate1904());
    usedRows_ = usedColumns_ = 1;
    for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
        const Worksheet& sheet = workbook_.getSheet(i);
        usedRows_ = std::max(usedRows_, sheet.getHighestRow());
        usedColumns_ = std::max(usedColumns_, sheet.getHighestColumnIndex());
    }
}

void Engine::registerFunction(std::string name, int minimum, int maximum, Calculation::UserFunction function) {
    userFunctions_[text::upper(name)] = {minimum, maximum, std::move(function)};
    clearCache();
}

// --- Calculating cells ----------------------------------------------------------------------

namespace {
/// Marks the stack position of the outermost call.
class StackMark {
public:
    explicit StackMark(std::uintptr_t& base) : base_(base), outer_(base == 0) {
        if (outer_) base_ = detail::stackPosition();
    }
    ~StackMark() {
        if (outer_) base_ = 0;
    }

private:
    std::uintptr_t& base_;
    bool outer_;
};
}  // namespace

std::size_t Engine::stackUsed() const noexcept {
    const std::uintptr_t here = detail::stackPosition();
    return stackBase_ == 0 ? 0 : stackBase_ > here ? stackBase_ - here : here - stackBase_;
}

template <class F>
auto Engine::enter(const F& calculate) {
    const StackMark mark(stackBase_);
    refresh();
    if (nesting_ > 0) return calculate();
    try {
        return calculate();
    } catch (const WorkbookChanged&) {
        clearCache();
        throw CalculationException("The workbook was changed while it was being calculated");
    }
}

CellValue Engine::calculateCell(const Cell& cell) {
    return enter([&] { return toCellValue(cellValue(cell.getWorksheet(), cell.getAddress())); });
}

Value Engine::calculateText(std::string_view formula, const Worksheet& sheet, CellAddress at, bool arrayMode) {
    return enter([&] { return textValue(formula, sheet, at, arrayMode); });
}

Value Engine::textValue(std::string_view formula, const Worksheet& sheet, CellAddress at, bool arrayMode) {
    const Node root = formula::parse(formula);
    if (nesting_ == 0) {
        nameUses_ = 0;
        Dependencies found;
        collect(root, sheet, found, 0);
        for (const Cell* cell : found.cells) resolve(*cell);
    }
    Context context{*this, sheet, at, arrayMode};
    const auto attempt = [&] {
        try {
            const Value result = evaluate(root, context);
            if (arrayMode) return Value(toArray(result));
            const Value scalar = toScalar(result, context);
            return scalar.isEmpty() ? Value(0) : scalar;
        } catch (const FormulaError& e) {
            return arrayMode ? Value(toArray(Value(e.code))) : Value(e.code);
        }
    };
    if (nesting_ > 0) return attempt();
    while (true) {
        const Cell* needed = nullptr;
        try {
            return attempt();
        } catch (const NeedCell& need) {
            needed = need.cell;
        }
        // A cell requested from deep inside is calculated first, with an empty stack; then we start over. With
        // Microsoft's compiler the stack is only empty after the catch block.
        resolve(*needed);
    }
}

Value Engine::cellValue(const Worksheet& sheet, CellAddress address) {
    noteRead(address);
    if (const CellRange* range = sheet.getArrayFormulaRange(address); range && address != range->first) {
        // A cell an array formula spills into: its value comes from the result of the main cell.
        const Cell* master = sheet.findCell(range->first);
        if (master && master->isFormula()) {
            formulaValue(*master);
            static const Value kOutside(ErrorCode::NA);
            if (const auto it = arrayResults_.find(master); it != arrayResults_.end()) {
                const Value v = broadcast(
                    *it->second, address.row - range->first.row, address.column - range->first.column, kOutside);
                return v.isEmpty() ? Value(0) : v;  // a formula that refers to an empty cell shows 0
            }
        }
    }
    const Cell* cell = sheet.findCell(address);
    if (!cell) return Value();
    return cell->isFormula() ? formulaValue(*cell) : fromCellValue(cell->getValue());
}

Value Engine::valueOf(const Cell& cell) {
    if (cell.isFormula()) return formulaValue(cell);
    if (!cell.getWorksheet().getArrayFormulaRanges().empty()) return cellValue(cell.getWorksheet(), cell.getAddress());
    return fromCellValue(cell.getValue());
}

Value Engine::formulaValue(const Cell& cell) {
    const auto failure = [&](const Cell* key) {
        const auto it = failures_.find(key);
        if (it != failures_.end()) throw CellFailure(it->second);
    };
    if (const auto it = results_.find(&cell); it != results_.end()) return it->second;
    failure(&cell);
    if (const auto it = evaluating_.find(&cell); it != evaluating_.end())
        throw CellFailure(
            {std::make_shared<const std::string>("Circular reference at " + locationOf(cell)), it->second});
    if (nesting_ >= kMaxNesting || stackUsed() > kMaxStack / 3) throw NeedCell{&cell};
    resolve(cell);
    failure(&cell);
    return results_.at(&cell);
}

/// Calculates the cell and everything it depends on; the outcome is in results_ or failures_.
void Engine::resolve(const Cell& target) {
    struct Frame {
        const Cell* cell;
        std::unique_ptr<Node> root;
        bool unsupported = false;
        bool requested = false;  ///< moved forward by NeedCell
    };
    struct Nesting {
        explicit Nesting(int& n) : counter(n) { ++counter; }
        ~Nesting() { --counter; }
        int& counter;
    } nesting(nesting_);
    const auto known = [&](const Cell* cell) { return results_.count(cell) != 0 || failures_.count(cell) != 0; };

    std::vector<Frame> stack;
    std::unordered_set<const Cell*> queued{&target};
    std::unordered_set<const Cell*> requested;
    stack.push_back({&target, nullptr});
    while (!stack.empty()) {
        const Cell* const cell = stack.back().cell;
        if (known(cell)) {
            queued.erase(cell);
            if (stack.back().requested) requested.erase(cell);
            stack.pop_back();
            continue;
        }
        if (!stack.back().root) {
            // First visit: queue the visible dependencies of the formula first.
            auto root = std::make_unique<Node>();
            try {
                *root = formula::parse(cell->getValue().formula().text);
            } catch (const CalculationException& e) {
                failures_[cell] = {std::make_shared<const std::string>(locationOf(*cell) + ": " + e.what())};
                continue;
            }
            Dependencies found;
            collect(*root, cell->getWorksheet(), found, 0);
            stack.back().root = std::move(root);
            stack.back().unsupported = found.unsupported;
            for (auto it = found.cells.rbegin(); it != found.cells.rend(); ++it) {
                if (!known(*it) && !evaluating_.count(*it) && queued.insert(*it).second)
                    stack.push_back({*it, nullptr});
            }
            continue;
        }
        // Only the outermost call takes over the chain. The inner ones let NeedCell pass: with Microsoft's compiler,
        // catching it to throw it again would take up more of the stack each time.
        if (nesting_ > 1) {
            compute(*cell, *stack.back().root, stack.back().unsupported);
            continue;
        }
        try {
            compute(*cell, *stack.back().root, stack.back().unsupported);
        } catch (const NeedCell& need) {
            if (requested.insert(need.cell).second) stack.push_back({need.cell, nullptr, false, true});
            else
                failures_[cell] = {
                    std::make_shared<const std::string>("Circular reference at " + locationOf(*need.cell))};
        }
    }
}

/// Puts the result in results_ or, if it cannot be calculated, the reason in failures_.
void Engine::compute(const Cell& cell, const Node& root, bool unsupported) {
    const Formula& formula = cell.getValue().formula();
    if (unsupported && formula.cached.index() != 0) {
        // Reference to another file or unknown function: trust the last result stored in the file.
        results_[&cell] = fromCellValue(CellValue(formula.cached));
        return;
    }
    struct Scope {
        Scope(Engine& e, const Cell& c)
            : engine(e),
              outer(e.current_),
              nameDepth(e.nameDepth_),
              nameUses(e.nameUses_),
              mark(e.pending_.size()),
              order(static_cast<int>(e.evaluating_.size()) + 1) {
            e.evaluating_.emplace(&c, order);
            e.current_ = &c;
            e.nameDepth_ = e.nameUses_ = 0;
        }
        ~Scope() {
            engine.evaluating_.erase(engine.current_);
            engine.current_ = outer;
            engine.nameDepth_ = nameDepth;
            engine.nameUses_ = nameUses;
            engine.settle(mark, order, failed, pending);
        }
        Engine& engine;
        const Cell* outer;
        int nameDepth, nameUses;
        std::size_t mark;
        int order;
        bool failed = false;
        int pending = 0;
    } scope(*this, cell);

    try {
        Context context{*this, cell.getWorksheet(), cell.getAddress(), formula.arrayRange.has_value()};
        Value result;
        std::shared_ptr<Array> array;
        try {
            result = evaluate(root, context);
            if (formula.arrayRange) array = std::make_shared<Array>(toArray(result));
            else result = toScalar(result, context);
        } catch (const FormulaError& e) {
            result = e.code;  // a range opened by operators exceeds the memory limit
            if (formula.arrayRange) array = std::make_shared<Array>(toArray(result));
        }
        if (array) {
            result = array->items.empty() ? Value() : array->items.front();
            arrayResults_[&cell] = std::move(array);
        }
        results_[&cell] = result.isEmpty() ? Value(0) : std::move(result);
    } catch (const CellFailure& e) {
        const int pending = e.failure.pending < scope.order ? e.failure.pending : 0;
        if (pending != 0) pending_.push_back(&cell);
        failures_[&cell] = {e.failure.message, pending};
        scope.failed = true;
        scope.pending = pending;
    } catch (const CalculationException& e) {
        failures_[&cell] = {std::make_shared<const std::string>(e.what())};
        scope.failed = true;
    }
}

/// Loops that were closed on the cell that has just finished: if the cell itself failed, the errors are tied to
/// its own; if it was calculated (or abandoned), they are forgotten and those cells are recalculated when
/// needed.
void Engine::settle(std::size_t mark, int order, bool failed, int pending) noexcept {
    std::size_t kept = mark;
    for (std::size_t i = mark; i < pending_.size(); ++i) {
        const auto it = failures_.find(pending_[i]);
        if (it == failures_.end()) continue;
        if (it->second.pending == order) {
            if (!failed) {
                failures_.erase(it);
                continue;
            }
            it->second.pending = pending;
        }
        if (it->second.pending != 0) pending_[kept++] = pending_[i];
    }
    pending_.resize(std::min(kept, pending_.size()));
}

const Engine::NameTree& Engine::nameTree(const DefinedName& name) {
    NameTree& tree = nameTrees_[name.formula];
    if (!tree.root && tree.error.empty()) {
        try {
            tree.root = std::make_shared<Node>(formula::parse(name.formula));
        } catch (const CalculationException& e) {
            tree.error = e.what();
        }
    }
    return tree;
}

void Engine::collect(const Node& node, const Worksheet& sheet, Dependencies& found, int depth) {
    poll_();
    if (node.kind == Kind::Unsupported) found.unsupported = true;
    if (node.kind == Kind::Function && !node.function && !userFunctions_.count(node.text)) found.unsupported = true;
    if (node.kind == Kind::Reference && node.reference->lastSheet.empty()) {
        const Worksheet* target =
            node.reference->sheet.empty() ? &sheet : workbook_.getSheetByName(node.reference->sheet);
        if (target) {
            const CellRange range = node.reference->range();
            noteRead(range.last);
            // Do not scan the same large area (such as A:B) again for each of the thousands of formulas that
            // use it.
            const std::string key = range.cellCount() > 64 ? areaKey({target, range}) : std::string();
            if (key.empty() || !settledAreas_.count(key)) {
                const std::size_t before = found.cells.size();
                for (const auto& row : target->rows(range.first.row, range.last.row)) {
                    for (auto it = row.from(range.first.column); it != row.end(); ++it) {
                        if (it->getColumn() > range.last.column) break;
                        poll_();
                        if (it->isFormula() && !results_.count(&*it) && !failures_.count(&*it))
                            found.cells.push_back(&*it);
                    }
                }
                if (!key.empty() && found.cells.size() == before) settledAreas_.insert(key);
            }
        }
    }
    if (node.kind == Kind::Name && depth < 8) {
        const Worksheet* scope =
            node.reference->sheet.empty() ? &sheet : workbook_.getSheetByName(node.reference->sheet);
        const DefinedName* name = workbook_.getDefinedName(node.text, scope);
        if (name && found.names.insert(name).second) {
            const std::shared_ptr<const Node> tree = nameTree(*name).root;
            if (tree) collect(*tree, scope ? *scope : sheet, found, depth + 1);
        }
    }
    for (const Node& child : node.children) collect(child, sheet, found, depth);
}

// --- References ---------------------------------------------------------------------------------

CellRange Engine::clamp(const CellRange& range) {
    CellRange r = range;
    if (r.last.row == kMaxRow || r.last.column == kMaxColumn) noteRead(kEverything);
    if (r.last.row == kMaxRow) r.last.row = std::max(r.first.row, usedRows_);
    if (r.last.column == kMaxColumn) r.last.column = std::max(r.first.column, usedColumns_);
    return r;
}

std::shared_ptr<const Array> Engine::areaArray(const Area& area) {
    const Area used{area.sheet, clamp(area.range)};
    if (used.range.cellCount() > Array::kMaxItems)
        throw CalculationException("Range too large: " + area.range.toString());
    const std::string key = areaKey(used);
    if (const auto it = areaCache_.find(key); it != areaCache_.end()) return it->second;
    auto array = std::make_shared<Array>(used.range.rowCount(), used.range.columnCount());
    forEachCell(used, [&](Value v, const Cell& cell) {
        array->at(cell.getRow() - used.range.first.row, cell.getColumn() - used.range.first.column) = std::move(v);
    });
    if (cachedItems_ + array->items.size() > kMaxCachedItems) {
        areaCache_.clear();
        cachedItems_ = 0;
    }
    if (array->items.size() <= kMaxCachedItems) {
        cachedItems_ += array->items.size();
        areaCache_.emplace(key, array);
    }
    return array;
}

Array Engine::toArray(const Value& v) {
    if (v.isArray()) return v.array();
    if (v.isReference()) {
        if (v.areas().size() != 1) return toArray(Value(ErrorCode::Value));
        return *areaArray(v.areas().front());
    }
    Array one(1, 1);
    one.items[0] = v.isMissing() ? Value() : v;
    return one;
}

const LookupIndex& Engine::lookupIndex(const Area& vector) {
    const std::string key = areaKey(vector);
    if (const auto it = lookupCache_.find(key); it != lookupCache_.end()) return it->second;
    LookupIndex index;
    const bool vertical = vector.range.columnCount() == 1;
    forEachCell(vector, [&](const Value& v, const Cell& cell) {
        index.add(v, vertical ? cell.getRow() - vector.range.first.row : cell.getColumn() - vector.range.first.column);
    });
    if (lookupCache_.size() > 256) lookupCache_.clear();
    return lookupCache_.emplace(key, std::move(index)).first->second;
}

Value Engine::toScalar(const Value& v, const Context& context) {
    if (v.isArray()) return v.array().items.empty() ? Value() : v.array().items.front();
    if (v.isMissing()) return Value();
    if (!v.isReference()) return v;
    if (v.areas().size() != 1) return ErrorCode::Value;
    const Area& area = v.areas().front();
    const CellRange& r = area.range;
    if (r.isSingleCell()) return cellValue(*area.sheet, r.first);
    if (context.arrayMode) return cellValue(*area.sheet, r.first);
    if (r.first.column == r.last.column && context.cell.row >= r.first.row && context.cell.row <= r.last.row)
        return cellValue(*area.sheet, {r.first.column, context.cell.row});
    if (r.first.row == r.last.row && context.cell.column >= r.first.column && context.cell.column <= r.last.column)
        return cellValue(*area.sheet, {context.cell.column, r.first.row});
    return ErrorCode::Value;
}

Value Engine::reference(const formula::Reference& ref, const Context& context) {
    const CellRange range = ref.range();
    if (ref.sheet.empty()) return Value(Areas{{&context.sheet, range}});
    const Worksheet* first = workbook_.getSheetByName(ref.sheet);
    if (!first) return ErrorCode::Ref;
    if (ref.lastSheet.empty()) return Value(Areas{{first, range}});
    const Worksheet* last = workbook_.getSheetByName(ref.lastSheet);
    if (!last) return ErrorCode::Ref;
    std::size_t a = workbook_.getIndex(*first);
    std::size_t b = workbook_.getIndex(*last);
    if (a > b) std::swap(a, b);
    Areas areas;
    for (std::size_t i = a; i <= b; ++i) areas.push_back({&workbook_.getSheet(i), range});
    return Value(std::move(areas));
}

Value Engine::definedName(const Node& node, Context& context) {
    const Worksheet* scope = &context.sheet;
    if (!node.reference->sheet.empty()) {
        scope = workbook_.getSheetByName(node.reference->sheet);
        if (!scope) return ErrorCode::Ref;
    }
    const DefinedName* name = workbook_.getDefinedName(node.text, scope);
    if (!name) return ErrorCode::Name;
    const NameTree& parsed = nameTree(*name);
    if (!parsed.root) throw CalculationException(parsed.error);
    const std::shared_ptr<const Node> tree = parsed.root;
    if (nameDepth_ > 32) throw CalculationException("Circular defined name: '" + name->name + "'");
    if (++nameUses_ > kMaxNameUses)
        throw CalculationException("Defined names are used too many times in one formula: '" + name->name + "'");
    struct Depth {
        explicit Depth(int& n) : counter(n) { ++counter; }
        ~Depth() { --counter; }
        int& counter;
    } depth(nameDepth_);
    Context inner{*this, name->scope ? *name->scope : *scope, context.cell, context.arrayMode};
    return evaluate(*tree, inner);
}

Areas Engine::areasOf(const Node& node, Context& context) {
    const Value v = evaluate(node, context);
    if (v.isError()) fail(v.error());
    if (!v.isReference()) fail(ErrorCode::Value);
    return v.areas();
}

// --- Evaluation -------------------------------------------------------------------------------------

Value Engine::evaluate(const Node& node, Context& context) {
    poll_();
    if (stackUsed() > kMaxStack) {
        if (nesting_ > 1)
            throw NeedCell{current_};  // half of the stack is taken by other cells: try again once it is empty
        throw CalculationException("Formula is nested too deeply");
    }
    switch (node.kind) {
        case Kind::Number: return node.number;
        case Kind::String: return node.text;
        case Kind::Boolean: return node.boolean;
        case Kind::Error: return node.error;
        case Kind::Missing: return Missing{};
        case Kind::Group: return evaluate(node.children[0], context);
        case Kind::Reference: return reference(*node.reference, context);
        case Kind::Name: return definedName(node, context);
        case Kind::Function: return function(node, context);
        case Kind::Binary: return binary(node, context);
        case Kind::Negate:
        case Kind::Plus:
        case Kind::Percent: return unary(node, context);
        case Kind::Array: {
            Array array(node.rows, node.columns);
            for (std::size_t i = 0; i < node.children.size(); ++i) array.items[i] = evaluate(node.children[i], context);
            return array;
        }
        case Kind::Unsupported: return ErrorCode::Ref;
        case Kind::Union:
        case Kind::Intersection:
        case Kind::Range: break;
    }
    try {
        Areas left = areasOf(node.children[0], context);
        if (node.kind == Kind::Union) {
            for (std::size_t i = 1; i < node.children.size(); ++i) {
                for (const Area& area : areasOf(node.children[i], context)) left.push_back(area);
            }
            return Value(std::move(left));
        }
        const Areas right = areasOf(node.children[1], context);
        if (node.kind == Kind::Range) {
            if (left.size() != 1 || right.size() != 1 || left[0].sheet != right[0].sheet) return ErrorCode::Value;
            const CellRange& a = left[0].range;
            const CellRange& b = right[0].range;
            return Value(Areas{{left[0].sheet,
                CellRange(std::min(a.first.column, b.first.column), std::min(a.first.row, b.first.row),
                    std::max(a.last.column, b.last.column), std::max(a.last.row, b.last.row))}});
        }
        Areas common;
        for (const Area& a : left) {
            for (const Area& b : right) {
                poll_();
                const auto shared = a.sheet == b.sheet ? a.range.intersection(b.range) : std::nullopt;
                if (shared) common.push_back({a.sheet, *shared});
            }
            if (common.size() > kMaxAreas) return ErrorCode::Num;
        }
        if (common.empty()) return ErrorCode::Null;
        return Value(std::move(common));
    } catch (const FormulaError& e) {
        return e.code;
    }
}

/// Operand of an operator: in array mode a range becomes a matrix, otherwise it is reduced to a single value.
Value Engine::operand(const Node& node, Context& context) {
    Value v = evaluate(node, context);
    if (v.isArray()) return v;
    if (v.isReference() && context.arrayMode && v.areas().size() == 1 && !v.areas()[0].range.isSingleCell())
        return Value(toArray(v));
    return toScalar(v, context);
}

Value Engine::unary(const Node& node, Context& context) {
    const Value v = operand(node.children[0], context);
    const auto apply = [&](const Value& x) -> Value {
        if (x.isError() || node.kind == Kind::Plus) return x;
        try {
            const double n = toNumber(x);
            return node.kind == Kind::Negate ? (n == 0 ? 0.0 : -n) : n / 100;
        } catch (const FormulaError& e) {
            return e.code;
        }
    };
    if (!v.isArray()) return apply(v);
    Array out = v.array();
    for (Value& item : out.items) {
        poll_();
        item = apply(item);
    }
    return out;
}

Value Engine::applyBinary(BinaryOp op, const Value& a, const Value& b) {
    if (a.isError()) return a;
    if (b.isError()) return b;
    try {
        switch (op) {
            case BinaryOp::Concat: return limitedText(toText(a) + toText(b));
            case BinaryOp::Equal: return compare(a, b) == 0;
            case BinaryOp::NotEqual: return compare(a, b) != 0;
            case BinaryOp::Less: return compare(a, b) < 0;
            case BinaryOp::LessEqual: return compare(a, b) <= 0;
            case BinaryOp::Greater: return compare(a, b) > 0;
            case BinaryOp::GreaterEqual: return compare(a, b) >= 0;
            default: break;
        }
        const double x = toNumber(a);
        const double y = toNumber(b);
        double r = 0;
        switch (op) {
            case BinaryOp::Add:
            case BinaryOp::Subtract:
                r = op == BinaryOp::Add ? x + y : x - y;
                // Zero the rounding residue left by terms that cancel out (0.1+0.2-0.3).
                if (r != 0 && std::fabs(r) < std::fabs(x) * 4e-15 && std::fabs(r) < std::fabs(y) * 4e-15) r = 0;
                break;
            case BinaryOp::Multiply: r = x * y; break;
            case BinaryOp::Divide:
                if (y == 0) return ErrorCode::Div0;
                r = x / y;
                break;
            default:  // Power
                if (x == 0 && y == 0) return ErrorCode::Num;
                if (x == 0 && y < 0) return ErrorCode::Div0;
                r = std::pow(x, y);
        }
        if (!std::isfinite(r)) return ErrorCode::Num;
        return r;
    } catch (const FormulaError& e) {
        return e.code;
    }
}

Value Engine::binary(const Node& node, Context& context) {
    Value result = operand(node.children[0], context);
    for (std::size_t i = 1; i < node.children.size(); ++i) {
        const Value next = operand(node.children[i], context);
        result = combine(node.children[i].op, result, next);
    }
    return result;
}

Value Engine::combine(BinaryOp op, const Value& a, const Value& b) {
    if (!a.isArray() && !b.isArray()) return applyBinary(op, a, b);
    const Array left = toArray(a);
    const Array right = toArray(b);
    static const Value kOutside(ErrorCode::NA);
    Array out(std::max(left.rows, right.rows), std::max(left.columns, right.columns));
    for (std::uint32_t r = 0; r < out.rows; ++r) {
        for (std::uint32_t c = 0; c < out.columns; ++c) {
            poll_();
            out.at(r, c) = applyBinary(op, broadcast(left, r, c, kOutside), broadcast(right, r, c, kOutside));
        }
    }
    return out;
}

// --- Function calls -------------------------------------------------------------------------------------

Value Engine::userFunction(const UserFunction& f, const Node& node, Context& context) {
    const int given = static_cast<int>(node.children.size());
    if (given < f.minimum || (f.maximum >= 0 && given > f.maximum))
        throw CalculationException(
            "Wrong number of arguments for " + node.text + "(): " + std::to_string(given) + " given");
    std::vector<CellArray> arguments;
    for (const Node& child : node.children) {
        const Array array = toArray(evaluate(child, context));
        if (array.items.size() == 1 && array.items.front().isError()) return array.items.front();
        CellArray converted(array.rows, array.columns);
        for (std::size_t i = 0; i < array.items.size(); ++i) converted.values[i] = toCellValue(array.items[i]);
        arguments.push_back(std::move(converted));
    }
    noteRead(kEverything);  // It may use the time, a database or other cells.
    const std::uint64_t revision = workbook_.revision();
    Value result = fromCellValue(f.call(arguments));
    if (workbook_.revision() != revision) throw WorkbookChanged{};
    return result;
}

Value Engine::function(const Node& node, Context& context) {
    if (const auto it = userFunctions_.find(node.text); it != userFunctions_.end())
        return userFunction(it->second, node, context);
    const FunctionInfo* info = node.function;
    if (!info) return ErrorCode::Name;
    const int given = static_cast<int>(node.children.size());
    if (given < info->minimum || (info->maximum >= 0 && given > info->maximum)) {
        std::string expected = std::to_string(info->minimum);
        if (info->maximum < 0) expected += " or more";
        else if (info->maximum != info->minimum) expected += "-" + std::to_string(info->maximum);
        throw CalculationException("Wrong number of arguments for " + node.text + "(): " + std::to_string(given) +
            " given, " + expected + " expected");
    }
    Call call{context, *info, node, {}};
    const auto invoke = [&](Call& c) -> Value {
        try {
            Value result = info->call(c);
            if (result.isNumber() && !std::isfinite(result.number())) return ErrorCode::Num;
            if (result.isArray() && hasNonFinite(result.array())) {
                Array finite = result.array();
                for (Value& item : finite.items) {
                    if (item.isNumber() && !std::isfinite(item.number())) item = ErrorCode::Num;
                }
                return finite;
            }
            return result.isString() && isTooLong(result.string()) ? Value(ErrorCode::Value) : result;
        } catch (const FormulaError& e) {
            return e.code;
        }
    };
    if (info->flags & FunctionInfo::Lazy) return invoke(call);

    const bool acceptsErrors = (info->flags & FunctionInfo::AcceptsErrors) != 0;
    const bool noBooleans = (info->flags & FunctionInfo::NoBooleans) != 0;
    std::uint32_t rows = 1, columns = 1;
    bool lifted = false;
    call.args.reserve(node.children.size());
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        const char kind = info->classOf(i);
        Context argument = context;
        if (kind == 'A') argument.arrayMode = true;
        Value v = evaluate(node.children[i], argument);
        if (kind == 'V' && !v.isMissing()) {
            if (v.isReference()) {
                const bool many = v.areas().size() == 1 && !v.areas()[0].range.isSingleCell();
                v = context.arrayMode && many ? Value(toArray(v)) : toScalar(v, context);
            }
            if (v.isArray()) {
                if (v.array().items.size() == 1) {
                    v = Value(v.array().items.front());
                } else {
                    rows = std::max(rows, v.array().rows);
                    columns = std::max(columns, v.array().columns);
                    lifted = true;
                }
            }
        }
        if (v.isError() && !acceptsErrors) return v;
        if (noBooleans && v.isBoolean()) return ErrorCode::Value;
        call.args.push_back(std::move(v));
    }
    if (!lifted) return invoke(call);

    // An array was given to a parameter that expects a single value: call the function for each element.
    static const Value kOutside(ErrorCode::NA);
    const std::vector<Value> arguments = call.args;
    Array out(rows, columns);
    for (std::uint32_t r = 0; r < rows; ++r) {
        for (std::uint32_t c = 0; c < columns; ++c) {
            Value error;
            poll_(256);  // how long an element takes depends on the function; check often
            for (std::size_t i = 0; i < arguments.size(); ++i) {
                if (info->classOf(i) != 'V' || !arguments[i].isArray()) {
                    call.args[i] = arguments[i];
                    continue;
                }
                call.args[i] = broadcast(arguments[i].array(), r, c, kOutside);
                if (call.args[i].isError() && !acceptsErrors && error.isEmpty()) error = call.args[i];
                if (noBooleans && call.args[i].isBoolean() && error.isEmpty()) error = ErrorCode::Value;
            }
            Value item = error.isError() ? error : invoke(call);
            out.at(r, c) = toScalar(item, context);
        }
    }
    return out;
}

}  // namespace sharpexcel::calc
