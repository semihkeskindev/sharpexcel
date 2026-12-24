// Interface of the function library: the registry and the call object passed to functions.
#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "calc/value.hpp"
#include "core/input.hpp"
#include "formula/parser.hpp"

namespace sharpexcel::calc {

class Engine;

/// Where the formula is, and the evaluation mode.
struct Context {
    Engine& engine;
    const Worksheet& sheet;
    CellAddress cell;
    /// Inside an array formula: ranges are processed element by element instead of intersected.
    bool arrayMode = false;
};

struct Call;

/// Parameter classes (the classes field). The last letter repeats for the remaining arguments; with '*' the
/// group after it repeats in order: "R*RV" → R, R, V, R, V, ...
///   V  single value; implicit intersection for a range, one call per element for an array
///   R  reference or array as it is
///   A  evaluated in array mode (SUMPRODUCT, MMULT...)
struct FunctionInfo {
    const char* name;
    int minimum;
    int maximum;  ///< -1: unlimited
    const char* classes;
    Value (*call)(Call&);
    enum Flag : unsigned {
        None = 0,
        Lazy = 1,           ///< arguments are evaluated on demand (IF, CHOOSE...)
        AcceptsErrors = 2,  ///< an error in a V argument does not stop the call (ISERROR...)
        NoBooleans = 4      ///< TRUE/FALSE give #VALUE! (functions of the old Analysis ToolPak)
    };
    unsigned flags = None;

    char classOf(std::size_t argument) const noexcept {
        const std::string_view all(classes);
        const std::size_t star = all.find('*');
        if (star != std::string_view::npos) {
            if (argument < star) return all[argument];
            const std::string_view group = all.substr(star + 1);
            return group[(argument - star) % group.size()];
        }
        return all.empty() ? 'V' : all[argument < all.size() ? argument : all.size() - 1];
    }
};

const FunctionInfo* findFunction(std::string_view upperName);
std::vector<const FunctionInfo*> allFunctions();

struct Call {
    Context& context;
    const FunctionInfo& info;
    const formula::Node& node;
    std::vector<Value> args;

    std::size_t size() const noexcept { return args.size(); }
    /// Was the argument written? The empty argument in "IF(A1,)" counts as not written.
    bool has(std::size_t i) const noexcept { return i < args.size() && !args[i].isMissing(); }
    /// Was its separator written? "VLOOKUP(x,A:B,2,)" passes an empty last argument: it counts as 0 or FALSE,
    /// not as the default.
    bool given(std::size_t i) const noexcept { return i < args.size(); }
    /// Reading an argument that was not given returns #VALUE!. Without the index check, a formula missing its
    /// fourth argument, such as =AGGREGATE(14,1,A1:A5), read past the end of the array.
    const Value& operator[](std::size_t i) const {
        if (i >= args.size()) fail(ErrorCode::Value);
        return args[i];
    }

    // Reads a single value; FormulaError if the type does not match
    double number(std::size_t i) const { return toNumber(scalar(i)); }
    double number(std::size_t i, double fallback) const { return has(i) ? number(i) : fallback; }
    /// Integer truncated towards zero; #NUM! if it does not fit in an int
    int integer(std::size_t i) const;
    int integer(std::size_t i, int fallback) const { return has(i) ? integer(i) : fallback; }
    bool boolean(std::size_t i) const { return toBoolean(scalar(i)); }
    bool boolean(std::size_t i, bool fallback) const { return has(i) ? boolean(i) : fallback; }
    /// Date argument: a day without its time, converted to the 1900 calendar. #NUM! outside Excel's date range
    double day(std::size_t i) const;
    double day(const Value& v) const;
    /// Converts a calculated day back to the workbook's calendar.
    Value fromDay(double day) const;
    std::string text(std::size_t i) const { return toText(scalar(i)); }
    std::string text(std::size_t i, const char* fallback) const { return has(i) ? text(i) : std::string(fallback); }
    /// Single value from an R argument (intersected if it is a reference).
    Value scalar(std::size_t i) const;

    /// Evaluates the argument of a lazy function.
    Value evaluate(std::size_t i) const;
    Value evaluateScalar(std::size_t i) const;

    /// Visits non-empty values: f(value, from a reference?). Empty cells are skipped.
    void forEach(std::size_t i, const std::function<void(const Value&, bool fromReference)>& f) const;
    /// The SUM rule: text and booleans in references/arrays are skipped, those written directly are converted.
    std::vector<double> numbers(std::size_t from = 0, std::size_t to = static_cast<std::size_t>(-1)) const;
    /// Expands a range or array into a matrix.
    Array array(std::size_t i) const;
    /// Converts the matrix to numbers; #VALUE! for an element that is not a number
    std::vector<double> matrix(std::size_t i, std::uint32_t& rows, std::uint32_t& columns) const;
    /// Paired numeric elements of two arrays; the pair is skipped if either is not a number. #N/A if the sizes
    /// differ.
    void pairs(std::size_t a, std::size_t b, std::vector<double>& x, std::vector<double>& y) const;
    const Areas& areas(std::size_t i) const;
};

// Function tables by topic
std::vector<FunctionInfo> mathFunctions();
std::vector<FunctionInfo> statisticalFunctions();
std::vector<FunctionInfo> distributionFunctions();
std::vector<FunctionInfo> textFunctions();
std::vector<FunctionInfo> logicalFunctions();
std::vector<FunctionInfo> lookupFunctions();
std::vector<FunctionInfo> dateFunctions();
std::vector<FunctionInfo> financialFunctions();
std::vector<FunctionInfo> engineeringFunctions();
std::vector<FunctionInfo> databaseFunctions();

/// Criteria of SUMIF, COUNTIF and the D* functions, such as ">=10", "a*" and "<>".
class Criterion {
public:
    explicit Criterion(const Value& criterion);
    bool matches(const Value& v) const;

private:
    enum class Op : std::uint8_t { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
    Op op_ = Op::Equal;
    Value operand_;
    std::string pattern_;
    std::optional<detail::Wildcard> wildcard_;
    bool blank_ = false;      ///< "=" or "<>": only a truly empty cell
    bool emptyText_ = false;  ///< "": an empty cell or empty text
};

}  // namespace sharpexcel::calc
