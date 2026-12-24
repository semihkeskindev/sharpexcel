// Math, trigonometry and summing functions.
#include <algorithm>
#include <cmath>
#include <map>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

using namespace numeric;

namespace {

/// Larger integers cannot be represented exactly.
constexpr double kMaxExact = 9007199254740992.0;

double positiveInteger(double v) {
    v = std::floor(v);
    if (v < 0) fail(ErrorCode::Num);
    return v;
}

std::string toRoman(int number, int form) {
    if (number < 0 || number > 3999 || form < 0 || form > 4) fail(ErrorCode::Value);
    // higher forms allow shorter subtraction pairs: 499 = CDXCIX, LDVLIV, XDIX, VDIV, ID
    struct Symbol {
        int value;
        const char* text;
        int form;
    };
    static constexpr Symbol kSymbols[] = {{1000, "M", 0}, {999, "IM", 4}, {995, "VM", 3}, {990, "XM", 2},
        {950, "LM", 1}, {900, "CM", 0}, {500, "D", 0}, {499, "ID", 4}, {495, "VD", 3}, {490, "XD", 2}, {450, "LD", 1},
        {400, "CD", 0}, {100, "C", 0}, {99, "IC", 2}, {95, "VC", 1}, {90, "XC", 0}, {50, "L", 0}, {49, "IL", 2},
        {45, "VL", 1}, {40, "XL", 0}, {10, "X", 0}, {9, "IX", 0}, {5, "V", 0}, {4, "IV", 0}, {1, "I", 0}};
    std::string out;
    for (const Symbol& s : kSymbols) {
        if (s.form > form) continue;
        while (number >= s.value) {
            out += s.text;
            number -= s.value;
        }
    }
    return out;
}

double fromRoman(std::string_view s) {
    s = text::trim(s);
    bool negative = false;
    if (!s.empty() && s[0] == '-') {
        negative = true;
        s.remove_prefix(1);
    }
    double total = 0, highest = 0;
    for (std::size_t i = s.size(); i-- > 0;) {
        double v = 0;
        switch (s[i] & ~0x20) {
            case 'I': v = 1; break;
            case 'V': v = 5; break;
            case 'X': v = 10; break;
            case 'L': v = 50; break;
            case 'C': v = 100; break;
            case 'D': v = 500; break;
            case 'M': v = 1000; break;
            default: fail(ErrorCode::Value);
        }
        total += v < highest ? -v : v;
        highest = std::max(highest, v);
    }
    return negative ? -total : total;
}

double ceilingMath(double x, double s, bool away) {
    if (s == 0) return 0;
    s = std::fabs(s);
    const double q = x / s;
    return tidy((x < 0 && away ? stableFloor(q) : stableCeil(q)) * s);
}

double floorMath(double x, double s, bool toward) {
    if (s == 0) return 0;
    s = std::fabs(s);
    const double q = x / s;
    return tidy((x < 0 && toward ? stableCeil(q) : stableFloor(q)) * s);
}

/// Operations 1-11 of SUBTOTAL and AGGREGATE.
Value aggregate(int code, const std::vector<double>& v, std::size_t filled) {
    const auto n = static_cast<double>(v.size());
    switch (code) {
        case 1: return mean(v);
        case 2: return n;
        case 3: return static_cast<double>(filled);
        case 4: return v.empty() ? 0 : *std::max_element(v.begin(), v.end());
        case 5: return v.empty() ? 0 : *std::min_element(v.begin(), v.end());
        case 6: {
            double p = v.empty() ? 0 : 1;
            for (double x : v) p *= x;
            return p;
        }
        case 7:
        case 10: {
            if (v.size() < 2) return ErrorCode::Div0;
            const double variance = sumOfSquaredDeviations(v) / (n - 1);
            return code == 7 ? std::sqrt(variance) : variance;
        }
        case 8:
        case 11: {
            if (v.empty()) return ErrorCode::Div0;
            const double variance = sumOfSquaredDeviations(v) / n;
            return code == 8 ? std::sqrt(variance) : variance;
        }
        default: return sum(v);  // 9
    }
}

struct AggregateOptions {
    bool skipHidden = false;
    bool skipFiltered = false;
    bool skipErrors = false;
    bool skipNested = false;
};

void gather(
    const Call& c, std::size_t i, const AggregateOptions& options, std::vector<double>& numbers, std::size_t& filled) {
    const auto take = [&](const Value& v) {
        if (v.isEmpty()) return;
        if (v.isError()) {
            if (options.skipErrors) return;
            fail(v.error());
        }
        ++filled;
        if (v.isNumber()) numbers.push_back(v.number());
    };
    if (c[i].isArray()) {
        for (const Value& v : c[i].array().items) take(v);
        return;
    }
    if (options.skipHidden || options.skipFiltered) c.context.engine.noteHiddenRows();
    for (const Area& area : c.areas(i)) {
        const auto& rows = area.sheet->getRowDimensions();
        const auto& filter = area.sheet->getAutoFilter();
        c.context.engine.forEachCell(area, [&](const Value& v, const Cell& cell) {
            if (options.skipHidden || options.skipFiltered) {
                const auto row = rows.find(cell.getRow());
                if (row != rows.end() && !row->second.visible) {
                    const bool filtered =
                        filter && filter->range.contains(CellAddress{filter->range.first.column, cell.getRow()});
                    if (options.skipHidden || filtered) return;
                }
            }
            if (options.skipNested && cell.isFormula()) {
                const std::string formula = text::asciiUpper(cell.getValue().formula().text);
                if (formula.find("SUBTOTAL(") != std::string::npos || formula.find("AGGREGATE(") != std::string::npos)
                    return;
            }
            take(v);
        });
    }
}

/// SUMIFS/COUNTIFS/...: mask of the positions that meet all criteria.
std::vector<char> matchAll(const Call& c, std::size_t from, std::size_t& count) {
    std::vector<char> mask;
    CellRange shape;
    for (std::size_t i = from; i + 1 < c.size(); i += 2) {
        const Areas& areas = c.areas(i);
        if (areas.size() != 1) fail(ErrorCode::Value);
        const CellRange range = areas[0].range;
        if (i == from) shape = range;
        if (range.rowCount() != shape.rowCount() || range.columnCount() != shape.columnCount()) fail(ErrorCode::Value);
        const auto values = c.context.engine.areaArray(areas[0]);
        if (i == from) mask.assign(values->items.size(), 1);
        const Criterion criterion(c.scalar(i + 1));
        for (std::size_t k = 0; k < mask.size(); ++k) {
            if (mask[k] && !criterion.matches(values->items[k])) mask[k] = 0;
        }
    }
    count = static_cast<std::size_t>(std::count(mask.begin(), mask.end(), 1));
    return mask;
}

std::vector<double> selectedNumbers(const Call& c, std::size_t valueArgument, std::size_t criteriaFrom) {
    if ((c.size() - criteriaFrom) % 2 != 0) fail(ErrorCode::Value);
    std::size_t count = 0;
    const std::vector<char> mask = matchAll(c, criteriaFrom, count);
    const Areas& areas = c.areas(valueArgument);
    if (areas.size() != 1) fail(ErrorCode::Value);
    const CellRange criteria = c.areas(criteriaFrom)[0].range;
    if (areas[0].range.rowCount() != criteria.rowCount() || areas[0].range.columnCount() != criteria.columnCount())
        fail(ErrorCode::Value);
    const auto values = c.context.engine.areaArray(areas[0]);
    std::vector<double> out;
    for (std::size_t k = 0; k < mask.size() && k < values->items.size(); ++k) {
        if (!mask[k]) continue;
        if (values->items[k].isError()) fail(values->items[k].error());
        if (values->items[k].isNumber()) out.push_back(values->items[k].number());
    }
    return out;
}

/// SUMIF/AVERAGEIF: the sum area is aligned to the top left corner of the criteria area.
std::vector<double> selectedByOne(const Call& c) {
    const Areas& areas = c.areas(0);
    if (areas.size() != 1) fail(ErrorCode::Value);
    const CellRange range = c.context.engine.clamp(areas[0].range);
    const auto keys = c.context.engine.areaArray({areas[0].sheet, range});
    std::shared_ptr<const Array> values = keys;
    if (c.has(2)) {
        const Area& target = c.areas(2).at(0);
        const CellAddress origin = target.range.first;
        values = c.context.engine.areaArray({target.sheet,
            CellRange(origin.column, origin.row, std::min(kMaxColumn, origin.column + range.columnCount() - 1),
                std::min(kMaxRow, origin.row + range.rowCount() - 1))});
    }
    const Criterion criterion(c.scalar(1));
    std::vector<double> out;
    for (std::uint32_t r = 0; r < keys->rows && r < values->rows; ++r) {
        for (std::uint32_t k = 0; k < keys->columns && k < values->columns; ++k) {
            if (!criterion.matches(keys->at(r, k))) continue;
            const Value& v = values->at(r, k);
            if (v.isError()) fail(v.error());
            if (v.isNumber()) out.push_back(v.number());
        }
    }
    return out;
}

template <class F>
Value pairwise(const Call& c, F f) {
    std::vector<double> x, y;
    c.pairs(0, 1, x, y);
    double total = 0;
    for (std::size_t i = 0; i < x.size(); ++i) total += f(x[i], y[i]);
    return total;
}

}  // namespace

std::vector<FunctionInfo> mathFunctions() {
    return {
        {"ABS", 1, 1, "V", [](Call& c) -> Value { return std::fabs(c.number(0)); }},
        {"ACOS", 1, 1, "V", [](Call& c) -> Value { return std::acos(c.number(0)); }},
        {"ACOSH", 1, 1, "V", [](Call& c) -> Value { return std::acosh(c.number(0)); }},
        {"ACOT", 1, 1, "V", [](Call& c) -> Value { return kPi / 2 - std::atan(c.number(0)); }},
        {"ACOTH", 1, 1, "V", [](Call& c) -> Value { return std::atanh(1 / c.number(0)); }},
        {"ASIN", 1, 1, "V", [](Call& c) -> Value { return std::asin(c.number(0)); }},
        {"ASINH", 1, 1, "V", [](Call& c) -> Value { return std::asinh(c.number(0)); }},
        {"ATAN", 1, 1, "V", [](Call& c) -> Value { return std::atan(c.number(0)); }},
        {"ATAN2", 2, 2, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), y = c.number(1);
                if (x == 0 && y == 0) return ErrorCode::Div0;
                return std::atan2(y, x);
            }},
        {"ATANH", 1, 1, "V", [](Call& c) -> Value { return std::atanh(c.number(0)); }},
        {"COS", 1, 1, "V", [](Call& c) -> Value { return std::cos(c.number(0)); }},
        {"COSH", 1, 1, "V", [](Call& c) -> Value { return std::cosh(c.number(0)); }},
        {"COT", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                return x == 0 ? Value(ErrorCode::Div0) : Value(1 / std::tan(x));
            }},
        {"COTH", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                return x == 0 ? Value(ErrorCode::Div0) : Value(1 / std::tanh(x));
            }},
        {"CSC", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                return x == 0 ? Value(ErrorCode::Div0) : Value(1 / std::sin(x));
            }},
        {"CSCH", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                return x == 0 ? Value(ErrorCode::Div0) : Value(1 / std::sinh(x));
            }},
        {"DEGREES", 1, 1, "V", [](Call& c) -> Value { return c.number(0) * 180 / kPi; }},
        {"EXP", 1, 1, "V", [](Call& c) -> Value { return std::exp(c.number(0)); }},
        {"LN", 1, 1, "V", [](Call& c) -> Value { return std::log(c.number(0)); }},
        {"LOG", 1, 2, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), base = c.given(1) ? c.number(1) : 10;
                if (x <= 0 || base <= 0) return ErrorCode::Num;
                if (base == 1) return ErrorCode::Div0;
                return base == 10 ? std::log10(x) : base == 2 ? std::log2(x) : std::log(x) / std::log(base);
            }},
        {"LOG10", 1, 1, "V", [](Call& c) -> Value { return std::log10(c.number(0)); }},
        {"PI", 0, 0, "", [](Call&) -> Value { return kPi; }},
        {"RADIANS", 1, 1, "V", [](Call& c) -> Value { return c.number(0) * kPi / 180; }},
        {"SEC", 1, 1, "V", [](Call& c) -> Value { return 1 / std::cos(c.number(0)); }},
        {"SECH", 1, 1, "V", [](Call& c) -> Value { return 1 / std::cosh(c.number(0)); }},
        {"SIN", 1, 1, "V", [](Call& c) -> Value { return std::sin(c.number(0)); }},
        {"SINH", 1, 1, "V", [](Call& c) -> Value { return std::sinh(c.number(0)); }},
        {"SQRT", 1, 1, "V", [](Call& c) -> Value { return std::sqrt(c.number(0)); }},
        {"SQRTPI", 1, 1, "V", [](Call& c) -> Value { return std::sqrt(c.number(0) * kPi); }, FunctionInfo::NoBooleans},
        {"TAN", 1, 1, "V", [](Call& c) -> Value { return std::tan(c.number(0)); }},
        {"TANH", 1, 1, "V", [](Call& c) -> Value { return std::tanh(c.number(0)); }},

        {"ARABIC", 1, 1, "V", [](Call& c) -> Value { return fromRoman(c.text(0)); }},
        {"ROMAN", 1, 2, "V",
            [](Call& c) -> Value {
                int form = 0;
                if (c.has(1)) form = c[1].isBoolean() ? (c[1].boolean() ? 0 : 4) : c.integer(1);
                return toRoman(c.integer(0), form);
            }},
        {"BASE", 2, 3, "V",
            [](Call& c) -> Value {
                double n = std::floor(c.number(0));
                const int radix = c.integer(1), width = c.integer(2, 0);
                if (n < 0 || n >= kMaxExact || radix < 2 || radix > 36 || width < 0 || width > 255)
                    return ErrorCode::Num;
                std::string out;
                do {
                    out.insert(
                        out.begin(), "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[static_cast<int>(std::fmod(n, radix))]);
                    n = std::floor(n / radix);
                } while (n > 0);
                if (static_cast<int>(out.size()) < width)
                    out.insert(0, static_cast<std::size_t>(width) - out.size(), '0');
                return out;
            }},
        {"DECIMAL", 2, 2, "V",
            [](Call& c) -> Value {
                const std::string s = text::asciiUpper(text::trim(c.text(0)));
                const int radix = c.integer(1);
                if (radix < 2 || radix > 36) return ErrorCode::Num;
                double n = 0;
                for (char ch : s) {
                    const int digit = text::isDigit(ch) ? ch - '0' : ch >= 'A' && ch <= 'Z' ? ch - 'A' + 10 : 99;
                    if (digit >= radix) return ErrorCode::Num;
                    n = n * radix + digit;
                }
                return n;
            }},

        // --- Rounding ----
        {"CEILING", 2, 2, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), s = c.number(1);
                if (s == 0) return 0;
                if (x > 0 && s < 0) return ErrorCode::Num;
                return tidy(stableCeil(x / s) * s);
            }},
        {"CEILING.MATH", 1, 3, "V",
            [](Call& c) -> Value { return ceilingMath(c.number(0), c.number(1, 1), c.number(2, 0) != 0); }},
        {"CEILING.PRECISE", 1, 2, "V",
            [](Call& c) -> Value { return ceilingMath(c.number(0), c.number(1, 1), false); }},
        {"ISO.CEILING", 1, 2, "V", [](Call& c) -> Value { return ceilingMath(c.number(0), c.number(1, 1), false); }},
        {"FLOOR", 2, 2, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), s = c.number(1);
                if (x == 0) return 0;
                if (s == 0) return ErrorCode::Div0;
                if (x > 0 && s < 0) return ErrorCode::Num;
                return tidy(stableFloor(x / s) * s);
            }},
        {"FLOOR.MATH", 1, 3, "V",
            [](Call& c) -> Value { return floorMath(c.number(0), c.number(1, 1), c.number(2, 0) != 0); }},
        {"FLOOR.PRECISE", 1, 2, "V", [](Call& c) -> Value { return floorMath(c.number(0), c.number(1, 1), false); }},
        {"EVEN", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                return std::copysign(std::ceil(std::fabs(x) / 2) * 2, x);
            }},
        {"ODD", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                const double r = std::ceil((std::fabs(x) + 1) / 2) * 2 - 1;
                return x < 0 ? -r : r;
            }},
        {"INT", 1, 1, "V", [](Call& c) -> Value { return std::floor(c.number(0)); }},
        {"MROUND", 2, 2, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), m = c.number(1);
                if (x == 0 || m == 0) return 0;
                if ((x < 0) != (m < 0)) return ErrorCode::Num;
                return tidy(stableFloor(x / m + 0.5) * m);
            },
            FunctionInfo::NoBooleans},
        {"ROUND", 2, 2, "V", [](Call& c) -> Value { return text::roundDecimal(c.number(0), c.integer(1)); }},
        {"ROUNDDOWN", 2, 2, "V", [](Call& c) -> Value { return cutDecimal(c.number(0), c.integer(1), false); }},
        {"ROUNDUP", 2, 2, "V", [](Call& c) -> Value { return cutDecimal(c.number(0), c.integer(1), true); }},
        {"TRUNC", 1, 2, "V", [](Call& c) -> Value { return cutDecimal(c.number(0), c.integer(1, 0), false); }},
        {"SIGN", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                return x > 0 ? 1 : x < 0 ? -1 : 0;
            }},

        // --- Divisibility and counting ---
        {"COMBIN", 2, 2, "V", [](Call& c) -> Value { return combinations(c.number(0), c.number(1)); }},
        {"COMBINA", 2, 2, "V",
            [](Call& c) -> Value {
                const double n = positiveInteger(c.number(0)), k = positiveInteger(c.number(1));
                if (n == 0 && k == 0) return 1;
                return combinations(n + k - 1, k);
            }},
        {"FACT", 1, 1, "V", [](Call& c) -> Value { return factorial(c.number(0)); }},
        {"FACTDOUBLE", 1, 1, "V",
            [](Call& c) -> Value {
                const double n = std::floor(c.number(0));
                if (n < -1 || n > 300) return ErrorCode::Num;
                double r = 1;
                for (double i = n; i > 1; i -= 2) r *= i;
                return r;
            },
            FunctionInfo::NoBooleans},
        {"GCD", 1, -1, "R",
            [](Call& c) -> Value {
                double g = 0;
                for (double v : c.numbers()) {
                    double a = positiveInteger(v);
                    if (a >= kMaxExact) return ErrorCode::Num;
                    while (a != 0) {
                        const double t = std::fmod(g, a);
                        g = a;
                        a = t;
                    }
                }
                return g;
            },
            FunctionInfo::NoBooleans},
        {"LCM", 1, -1, "R",
            [](Call& c) -> Value {
                double l = 1;
                for (double v : c.numbers()) {
                    const double n = positiveInteger(v);
                    if (n >= kMaxExact) return ErrorCode::Num;
                    if (n == 0) l = 0;
                    if (l == 0) continue;  // a negative number further on must still give #NUM!
                    double a = l, b = n;
                    while (b != 0) {
                        const double t = std::fmod(a, b);
                        a = b;
                        b = t;
                    }
                    l = l / a * n;
                    if (l >= kMaxExact)
                        return ErrorCode::Num;  // Excel's limit; an intermediate result reaching ∞ would never end the
                                                // loop
                }
                return l;
            },
            FunctionInfo::NoBooleans},
        {"MOD", 2, 2, "V",
            [](Call& c) -> Value {
                const double n = c.number(0), d = c.number(1);
                if (d == 0) return ErrorCode::Div0;
                double r = std::fmod(n, d);
                if (r != 0 && (r < 0) != (d < 0)) r += d;
                // Zero remainders that end up equal to the divisor, as in MOD(0.3, 0.1).
                if (std::fabs(r - d) < std::fabs(d) * 1e-14 || std::fabs(r) < std::fabs(n) * 1e-15) r = 0;
                return r;
            }},
        {"MULTINOMIAL", 1, -1, "R",
            [](Call& c) -> Value {
                double total = 0, r = 1;
                for (double v : c.numbers()) {
                    const double n = positiveInteger(v);
                    total += n;
                    r *= combinations(total, n);
                }
                return r;
            },
            FunctionInfo::NoBooleans},
        {"QUOTIENT", 2, 2, "V",
            [](Call& c) -> Value {
                const double d = c.number(1);
                return d == 0 ? Value(ErrorCode::Div0) : Value(std::trunc(c.number(0) / d));
            },
            FunctionInfo::NoBooleans},
        {"POWER", 2, 2, "V",
            [](Call& c) -> Value {
                return c.context.engine.applyBinary(formula::BinaryOp::Power, c.number(0), c.number(1));
            }},
        {"RAND", 0, 0, "",
            [](Call& c) -> Value { return std::uniform_real_distribution<double>(0, 1)(c.context.engine.random()); }},
        {"RANDBETWEEN", 2, 2, "V",
            [](Call& c) -> Value {
                const double low = std::ceil(c.number(0)), high = std::floor(c.number(1));
                if (low > high || std::fabs(low) > 9e15 || std::fabs(high) > 9e15) return ErrorCode::Num;
                return static_cast<double>(std::uniform_int_distribution<long long>(
                    static_cast<long long>(low), static_cast<long long>(high))(c.context.engine.random()));
            },
            FunctionInfo::NoBooleans},
        {"SERIESSUM", 4, 4, "VVVR",
            [](Call& c) -> Value {
                const double x = c.number(0), n = c.number(1), m = c.number(2);
                double total = 0, k = 0;
                c.forEach(3, [&](const Value& a, bool) { total += toNumber(a) * std::pow(x, n + m * k++); });
                return total;
            },
            FunctionInfo::NoBooleans},

        // --- Sums ------
        {"SUM", 1, -1, "R", [](Call& c) -> Value { return sum(c.numbers()); }},
        {"PRODUCT", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                double p = v.empty() ? 0 : 1;
                for (double x : v) p *= x;
                return p;
            }},
        {"SUMSQ", 1, -1, "R",
            [](Call& c) -> Value {
                double total = 0;
                for (double x : c.numbers()) total += x * x;
                return total;
            }},
        {"SUMIF", 2, 3, "RVR", [](Call& c) -> Value { return sum(selectedByOne(c)); }, FunctionInfo::AcceptsErrors},
        {"SUMIFS", 3, -1, "R*RV", [](Call& c) -> Value { return sum(selectedNumbers(c, 0, 1)); }},
        {"SUMPRODUCT", 1, -1, "A",
            [](Call& c) -> Value {
                std::vector<double> product;
                std::uint32_t rows = 0, columns = 0;
                for (std::size_t i = 0; i < c.size(); ++i) {
                    const Array a = c.array(i);
                    if (i == 0) {
                        rows = a.rows;
                        columns = a.columns;
                        product.assign(a.items.size(), 1);
                    } else if (a.rows != rows || a.columns != columns) {
                        return ErrorCode::Value;
                    }
                    for (std::size_t k = 0; k < a.items.size(); ++k) {
                        if (a.items[k].isError()) return a.items[k];
                        product[k] *= a.items[k].isNumber() ? a.items[k].number() : 0;
                    }
                }
                return sum(product);
            }},
        {"SUMX2MY2", 2, 2, "A",
            [](Call& c) -> Value { return pairwise(c, [](double x, double y) { return x * x - y * y; }); }},
        {"SUMX2PY2", 2, 2, "A",
            [](Call& c) -> Value { return pairwise(c, [](double x, double y) { return x * x + y * y; }); }},
        {"SUMXMY2", 2, 2, "A",
            [](Call& c) -> Value { return pairwise(c, [](double x, double y) { return (x - y) * (x - y); }); }},
        {"AVERAGEIF", 2, 3, "RVR", [](Call& c) -> Value { return mean(selectedByOne(c)); },
            FunctionInfo::AcceptsErrors},
        {"AVERAGEIFS", 3, -1, "R*RV", [](Call& c) -> Value { return mean(selectedNumbers(c, 0, 1)); }},
        {"MAXIFS", 3, -1, "R*RV",
            [](Call& c) -> Value {
                const std::vector<double> v = selectedNumbers(c, 0, 1);
                return v.empty() ? 0 : *std::max_element(v.begin(), v.end());
            }},
        {"MINIFS", 3, -1, "R*RV",
            [](Call& c) -> Value {
                const std::vector<double> v = selectedNumbers(c, 0, 1);
                return v.empty() ? 0 : *std::min_element(v.begin(), v.end());
            }},
        {"COUNTIF", 2, 2, "RV",
            [](Call& c) -> Value {
                std::size_t count = 0;
                const Criterion criterion(c.scalar(1));
                // Look at the whole area in order to count empty cells too; treat the unbounded part as empty.
                const Area& area = c.areas(0).at(0);
                const auto values = c.context.engine.areaArray(area);
                for (const Value& v : values->items) count += criterion.matches(v);
                if (criterion.matches(Value()))
                    count += static_cast<std::size_t>(area.range.cellCount()) - values->items.size();
                return count;
            },
            FunctionInfo::AcceptsErrors},
        {"COUNTIFS", 2, -1, "*RV",
            [](Call& c) -> Value {
                if (c.size() % 2 != 0) return ErrorCode::Value;
                std::size_t count = 0;
                matchAll(c, 0, count);
                return count;
            }},
        {"SUBTOTAL", 2, -1, "VR",
            [](Call& c) -> Value {
                int code = c.integer(0);
                AggregateOptions options;
                options.skipNested = options.skipFiltered = true;
                if (code > 100) {
                    code -= 100;
                    options.skipHidden = true;
                }
                if (code < 1 || code > 11) return ErrorCode::Value;
                std::vector<double> numbers;
                std::size_t filled = 0;
                for (std::size_t i = 1; i < c.size(); ++i) gather(c, i, options, numbers, filled);
                return aggregate(code, numbers, filled);
            }},
        {"AGGREGATE", 3, -1, "VVA",
            [](Call& c) -> Value {
                const int code = c.integer(0), mode = c.integer(1);
                if (code < 1 || code > 19 || mode < 0 || mode > 7) return ErrorCode::Value;
                AggregateOptions options;
                options.skipNested = mode < 4;
                options.skipHidden = mode % 2 == 1;
                options.skipErrors = mode == 2 || mode == 3 || mode == 6 || mode == 7;
                std::vector<double> v;
                std::size_t filled = 0;
                const std::size_t last = code >= 14 ? 3 : c.size();
                for (std::size_t i = 2; i < last; ++i) gather(c, i, options, v, filled);
                if (code <= 11) return aggregate(code, v, filled);
                if (code == 12) return percentileInclusive(v, 0.5);
                if (code == 13) {
                    std::map<double, std::size_t> counts;
                    std::size_t best = 1;
                    for (double x : v) best = std::max(best, ++counts[x]);
                    if (best == 1) return ErrorCode::NA;
                    return *std::find_if(v.begin(), v.end(), [&](double x) { return counts[x] == best; });
                }
                const double k = c.number(3);
                std::sort(v.begin(), v.end());
                const double n = static_cast<double>(v.size());
                if (code == 14 || code == 15) {
                    const double at = std::ceil(k);
                    if (at < 1 || at > n) return ErrorCode::Num;
                    return v[static_cast<std::size_t>(code == 14 ? n - at : at - 1)];
                }
                if (code == 16) return percentileInclusive(v, k);
                if (code == 17) return percentileInclusive(v, std::trunc(k) / 4);
                return percentileExclusive(v, code == 18 ? k : std::trunc(k) / 4);
            }},

        // --- Matrices ---
        {"MDETERM", 1, 1, "A",
            [](Call& c) -> Value {
                std::uint32_t rows = 0, columns = 0;
                std::vector<double> m = c.matrix(0, rows, columns);
                return rows != columns ? Value(ErrorCode::Value) : Value(determinant(std::move(m), rows));
            }},
        {"MINVERSE", 1, 1, "A",
            [](Call& c) -> Value {
                std::uint32_t rows = 0, columns = 0;
                std::vector<double> m = c.matrix(0, rows, columns);
                if (rows != columns) return ErrorCode::Value;
                if (!invertMatrix(m, rows)) return ErrorCode::Num;
                Array out(rows, columns);
                for (std::size_t i = 0; i < m.size(); ++i) out.items[i] = m[i];
                return out;
            }},
        {"MMULT", 2, 2, "A",
            [](Call& c) -> Value {
                std::uint32_t r1 = 0, c1 = 0, r2 = 0, c2 = 0;
                const std::vector<double> a = c.matrix(0, r1, c1), b = c.matrix(1, r2, c2);
                if (c1 != r2) return ErrorCode::Value;
                if (static_cast<double>(r1) * c1 * c2 > 1e10) return ErrorCode::Value;
                Array out(r1, c2);
                for (std::uint32_t i = 0; i < r1; ++i) {
                    for (std::uint32_t j = 0; j < c2; ++j) {
                        c.context.engine.poll(c1);
                        double total = 0;
                        for (std::uint32_t k = 0; k < c1; ++k)
                            total += a[static_cast<std::size_t>(i) * c1 + k] * b[static_cast<std::size_t>(k) * c2 + j];
                        out.at(i, j) = total;
                    }
                }
                return out;
            }},
        {"MUNIT", 1, 1, "V",
            [](Call& c) -> Value {
                const int n = c.integer(0);
                if (n < 1 || n > 2000) return ErrorCode::Value;
                const auto size = static_cast<std::uint32_t>(n);
                Array out(size, size);
                for (Value& v : out.items) v = 0;
                for (std::uint32_t i = 0; i < size; ++i) out.at(i, i) = 1;
                return out;
            }},
        {"SEQUENCE", 1, 4, "V",
            [](Call& c) -> Value {
                const int rows = c.integer(0, 1), columns = c.integer(1, 1);
                if (rows < 1 || columns < 1 || static_cast<double>(rows) * columns > 1e6) return ErrorCode::Value;
                const double start = c.number(2, 1), step = c.number(3, 1);
                Array out(static_cast<std::uint32_t>(rows), static_cast<std::uint32_t>(columns));
                for (std::size_t i = 0; i < out.items.size(); ++i) out.items[i] = start + step * static_cast<double>(i);
                return out;
            }},
    };
}

}  // namespace sharpexcel::calc
