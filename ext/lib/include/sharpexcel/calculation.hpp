// Formula engine. Rarely needed directly; Cell::getCalculatedValue() uses it.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sharpexcel/value.hpp"

namespace sharpexcel {

class Cell;
class Workbook;
class Worksheet;

class Calculation {
public:
    /// Every argument is an array; a single value arrives as a 1×1 array.
    using UserFunction = std::function<CellValue(const std::vector<CellArray>& arguments)>;

    explicit Calculation(Workbook& workbook);
    ~Calculation();
    Calculation(const Calculation&) = delete;
    Calculation& operator=(const Calculation&) = delete;

    CellValue calculateCell(const Cell& cell);
    /// Calculates a formula without writing it to a cell: calculate("=SUM(A1:A5)*1.2", sheet)
    CellValue calculate(std::string_view formula, const Worksheet& sheet, CellAddress at = {});
    /// For formulas whose result is an array.
    CellArray calculateArray(std::string_view formula, const Worksheet& sheet, CellAddress at = {});

    /// Adds a new function that formulas can use. maxArguments = -1: unlimited. If a single-value argument is
    /// an error, the function is not called and the error becomes the result; errors inside ranges are passed
    /// through as they are. The function may read the workbook but must not change it; the calculation fails
    /// if it does.
    void registerFunction(std::string name, int minArguments, int maxArguments, UserFunction function);

    /// The cache refreshes itself whenever the workbook changes; this is only needed to recalculate functions
    /// such as NOW/RAND without a change.
    void clearCache();

    static std::vector<std::string> getFunctionNames();
    static bool isFunctionSupported(std::string_view name);
    /// Minimum and maximum number of arguments; the second is -1 if unlimited. Empty for an unknown name.
    static std::optional<std::pair<int, int>> getFunctionArguments(std::string_view name);

    /// Translates a formula written for an Excel in another language to the English notation stored in files:
    /// translateToEnglish("=WENN(A1>0;SUMME(B1:B5);0,5)", "de") → "=IF(A1>0,SUM(B1:B5),0.5)"
    static std::string translateToEnglish(std::string_view formula, std::string_view locale);
    /// The other way around. Functions without a known translation keep their English names.
    static std::string translateToLocale(std::string_view formula, std::string_view locale);
    /// Locales with translations and formats: "en", "de", "pt-br"...
    static std::vector<std::string> getLocales();

private:
    friend class Workbook;
    /// Drops the result of a cell whose value has changed; false if other results may depend on it.
    bool forget(const Cell& cell) noexcept;
    /// Is there a result that leaves out hidden rows?
    bool dependsOnRows() const noexcept;

    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace sharpexcel
