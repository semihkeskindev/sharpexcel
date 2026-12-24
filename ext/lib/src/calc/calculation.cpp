#include "sharpexcel/calculation.hpp"

#include <algorithm>

#include "calc/engine.hpp"

namespace sharpexcel {

class Calculation::Impl : public calc::Engine {
public:
    using Engine::Engine;
};

Calculation::Calculation(Workbook& workbook) : impl_(std::make_unique<Impl>(workbook)) {}
Calculation::~Calculation() = default;

CellValue Calculation::calculateCell(const Cell& cell) { return impl_->calculateCell(cell); }

CellValue Calculation::calculate(std::string_view formula, const Worksheet& sheet, CellAddress at) {
    return calc::toCellValue(impl_->calculateText(formula, sheet, at, false));
}

CellArray Calculation::calculateArray(std::string_view formula, const Worksheet& sheet, CellAddress at) {
    const calc::Value result = impl_->calculateText(formula, sheet, at, true);
    const calc::Array& array = result.array();
    CellArray out(array.rows, array.columns);
    for (std::size_t i = 0; i < array.items.size(); ++i) out.values[i] = calc::toCellValue(array.items[i]);
    return out;
}

void Calculation::registerFunction(std::string name, int minArguments, int maxArguments, UserFunction function) {
    impl_->registerFunction(std::move(name), minArguments, maxArguments, std::move(function));
}

void Calculation::clearCache() { impl_->clearCache(); }

bool Calculation::forget(const Cell& cell) noexcept { return impl_->forget(cell); }

bool Calculation::dependsOnRows() const noexcept { return impl_->dependsOnRows(); }

std::vector<std::string> Calculation::getFunctionNames() {
    std::vector<std::string> names;
    for (const calc::FunctionInfo* f : calc::allFunctions()) names.emplace_back(f->name);
    std::sort(names.begin(), names.end());
    return names;
}

static const calc::FunctionInfo* lookUp(std::string_view name) {
    std::string upper(name);
    std::transform(upper.begin(), upper.end(), upper.begin(),
        [](char c) { return static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c); });
    return calc::findFunction(upper);
}

bool Calculation::isFunctionSupported(std::string_view name) { return lookUp(name) != nullptr; }

std::optional<std::pair<int, int>> Calculation::getFunctionArguments(std::string_view name) {
    const calc::FunctionInfo* f = lookUp(name);
    if (!f) return std::nullopt;
    return std::pair(f->minimum, f->maximum);
}

}  // namespace sharpexcel
