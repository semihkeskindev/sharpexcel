// Descriptive statistics, ranking, regression and hypothesis tests.
#include <algorithm>
#include <cmath>
#include <map>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "calc/numeric.hpp"

namespace sharpexcel::calc {

using namespace numeric;

namespace {

/// AVERAGEA, MAXA, VARA...: text counts as 0, booleans as 0/1.
std::vector<double> numbersA(const Call& c) {
    std::vector<double> out;
    for (std::size_t i = 0; i < c.size(); ++i) {
        c.forEach(i, [&](const Value& v, bool fromReference) {
            if (v.isError()) fail(v.error());
            if (v.isString()) out.push_back(fromReference ? 0 : toNumber(v));
            else out.push_back(toNumber(v));
        });
    }
    return out;
}

double sampleVariance(const std::vector<double>& v) {
    if (v.size() < 2) fail(ErrorCode::Div0);
    return sumOfSquaredDeviations(v) / static_cast<double>(v.size() - 1);
}

double populationVariance(const std::vector<double>& v) {
    if (v.empty()) fail(ErrorCode::Div0);
    return sumOfSquaredDeviations(v) / static_cast<double>(v.size());
}

struct Bivariate {
    std::size_t n = 0;
    double meanX = 0, meanY = 0, sxx = 0, syy = 0, sxy = 0;
};

Bivariate bivariate(const Call& c, std::size_t x, std::size_t y) {
    std::vector<double> a, b;
    c.pairs(x, y, a, b);
    if (a.empty()) fail(ErrorCode::Div0);
    Bivariate s;
    s.n = a.size();
    s.meanX = mean(a);
    s.meanY = mean(b);
    for (std::size_t i = 0; i < s.n; ++i) {
        s.sxx += (a[i] - s.meanX) * (a[i] - s.meanX);
        s.syy += (b[i] - s.meanY) * (b[i] - s.meanY);
        s.sxy += (a[i] - s.meanX) * (b[i] - s.meanY);
    }
    return s;
}

double divide(double a, double b) {
    if (b == 0) fail(ErrorCode::Div0);
    return a / b;
}

double correlation(const Bivariate& s) { return divide(s.sxy, std::sqrt(s.sxx * s.syy)); }

Value rank(Call& c, bool average) {
    const double x = c.number(0);
    const bool ascending = c.number(2, 0) != 0;
    std::size_t before = 0, equal = 0;
    for (double v : c.numbers(1, 2)) {
        if (v == x) ++equal;
        else if (ascending ? v < x : v > x) ++before;
    }
    if (equal == 0) return ErrorCode::NA;
    return static_cast<double>(before) + (average ? (static_cast<double>(equal) + 1) / 2 : 1);
}

Value percentRank(Call& c, bool exclusive) {
    std::vector<double> v = c.numbers(0, 1);
    const double x = c.number(1);
    const int digits = c.integer(2, 3);
    if (v.empty() || digits < 1) return ErrorCode::Num;
    std::sort(v.begin(), v.end());
    if (x < v.front() || x > v.back()) return ErrorCode::NA;
    const auto n = static_cast<double>(v.size());
    if (v.size() == 1) return 1;
    const auto lower = static_cast<std::size_t>(std::lower_bound(v.begin(), v.end(), x) - v.begin());
    double position = static_cast<double>(lower);
    if (v[lower] != x) position = static_cast<double>(lower) - 1 + (x - v[lower - 1]) / (v[lower] - v[lower - 1]);
    const double r = exclusive ? (position + 1) / (n + 1) : position / (n - 1);
    return cutDecimal(r, digits, false);
}

Value nth(Call& c, bool largest) {
    std::vector<double> v = c.numbers(0, 1);
    const double k = std::ceil(c.number(1));
    if (v.empty() || k < 1 || k > static_cast<double>(v.size())) return ErrorCode::Num;
    const auto at = static_cast<std::ptrdiff_t>(k) - 1;
    if (largest) std::nth_element(v.begin(), v.begin() + at, v.end(), std::greater<>());
    else std::nth_element(v.begin(), v.begin() + at, v.end());
    return v[static_cast<std::size_t>(at)];
}

/// The most frequent values, in order of first appearance.
std::vector<double> modes(const std::vector<double>& v) {
    std::map<double, std::size_t> counts;
    std::size_t best = 1;
    for (double x : v) best = std::max(best, ++counts[x]);
    std::vector<double> out;
    if (best == 1) return out;
    for (double x : v) {
        std::size_t& count = counts[x];
        if (count == best) out.push_back(x);
        count = 0;  // do not add the same value twice
    }
    return out;
}

double skewness(const std::vector<double>& v, bool population) {
    const auto n = static_cast<double>(v.size());
    if (v.size() < 3) fail(ErrorCode::Div0);
    const double m = mean(v);
    const double s = std::sqrt(population ? populationVariance(v) : sampleVariance(v));
    if (s == 0) fail(ErrorCode::Div0);
    double total = 0;
    for (double x : v) total += std::pow((x - m) / s, 3);
    return population ? total / n : total * n / ((n - 1) * (n - 2));
}

/// Input of the LINEST family. If X is not given, 1, 2, 3... is used.
struct Observations {
    std::vector<double> y;
    std::vector<double> x;  ///< row-major n×k
    std::size_t k = 1;
    bool vertical = true;  ///< observations are in rows
};

Observations observations(const Call& c, bool logarithmic) {
    Observations o;
    std::uint32_t rows = 0, columns = 0;
    o.y = c.matrix(0, rows, columns);
    if (logarithmic) {
        for (double& v : o.y) {
            if (v <= 0) fail(ErrorCode::Num);
            v = std::log(v);
        }
    }
    const std::size_t n = o.y.size();
    o.vertical = columns == 1 || rows > 1;
    if (!c.has(1)) {
        for (std::size_t i = 1; i <= n; ++i) o.x.push_back(static_cast<double>(i));
        return o;
    }
    std::uint32_t xRows = 0, xColumns = 0;
    const std::vector<double> x = c.matrix(1, xRows, xColumns);
    if (xRows == rows && xColumns == columns) {
        o.x = x;
        return o;
    }
    if (columns == 1 && xRows == rows) {
        o.k = xColumns;
        o.x = x;
    } else if (rows == 1 && xColumns == columns) {
        o.vertical = false;
        o.k = xRows;
        o.x.resize(x.size());
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = 0; j < o.k; ++j) o.x[i * o.k + j] = x[j * n + i];
        }
    } else {
        fail(ErrorCode::Ref);
    }
    return o;
}

Value fit(Call& c, bool logarithmic) {
    const Observations o = observations(c, logarithmic);
    const Regression r = regress(o.y, o.x, o.k, c.boolean(2, true));
    const bool statistics = c.boolean(3, false);
    const auto width = static_cast<std::uint32_t>(o.k + 1);
    Array out(statistics ? 5 : 1, width);
    for (Value& v : out.items) v = ErrorCode::NA;
    // Excel returns the coefficients in reverse order: xk ... x1, constant
    for (std::uint32_t j = 0; j < width; ++j) {
        const std::size_t source = j + 1 == width ? o.k : o.k - 1 - j;
        const double b = r.coefficients[source];
        out.at(0, j) = logarithmic ? std::exp(b) : b;
        if (statistics)
            out.at(1, j) =
                std::isnan(r.standardErrors[source]) ? Value(ErrorCode::NA) : Value(r.standardErrors[source]);
    }
    if (statistics) {
        out.at(2, 0) = r.rSquared;
        out.at(2, 1) = r.standardError;
        out.at(3, 0) = std::isfinite(r.fStatistic) ? Value(r.fStatistic) : Value(ErrorCode::Num);
        out.at(3, 1) = r.degreesOfFreedom;
        out.at(4, 0) = r.regressionSum;
        out.at(4, 1) = r.residualSum;
    }
    return out;
}

Value predict(Call& c, bool logarithmic) {
    const Observations o = observations(c, logarithmic);
    const Regression r = regress(o.y, o.x, o.k, c.boolean(3, true));
    std::vector<double> x = o.x;
    std::uint32_t rows = 0, columns = 0;
    if (c.has(2)) {
        x = c.matrix(2, rows, columns);
        if (o.k > 1 && !o.vertical) {
            // Variables are in rows: transpose.
            if (rows != o.k) return ErrorCode::Ref;
            std::vector<double> t(x.size());
            for (std::size_t i = 0; i < columns; ++i) {
                for (std::size_t j = 0; j < o.k; ++j) t[i * o.k + j] = x[j * columns + i];
            }
            x = std::move(t);
            rows = 1;
        } else if (o.k > 1) {
            if (columns != o.k) return ErrorCode::Ref;
            columns = 1;
        }
    } else {
        const auto n = static_cast<std::uint32_t>(o.y.size());
        rows = o.vertical ? n : 1;
        columns = o.vertical ? 1 : n;
    }
    Array out(rows, columns);
    for (std::size_t i = 0; i < out.items.size(); ++i) {
        double y = r.coefficients[o.k];
        for (std::size_t j = 0; j < o.k; ++j) y += r.coefficients[j] * x[i * o.k + j];
        out.items[i] = logarithmic ? std::exp(y) : y;
    }
    return out;
}

Value tTest(Call& c) {
    const int tails = c.integer(2), type = c.integer(3);
    if (tails < 1 || tails > 2 || type < 1 || type > 3) return ErrorCode::Num;
    double t = 0, df = 0;
    if (type == 1) {
        std::vector<double> x, y;
        c.pairs(0, 1, x, y);
        if (x.size() < 2) return ErrorCode::Div0;
        std::vector<double> d(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) d[i] = x[i] - y[i];
        const auto n = static_cast<double>(d.size());
        t = divide(mean(d), std::sqrt(sampleVariance(d) / n));
        df = n - 1;
    } else {
        const std::vector<double> x = c.numbers(0, 1), y = c.numbers(1, 2);
        const auto n = static_cast<double>(x.size()), m = static_cast<double>(y.size());
        const double vx = sampleVariance(x), vy = sampleVariance(y);
        if (type == 2) {
            df = n + m - 2;
            const double pooled = ((n - 1) * vx + (m - 1) * vy) / df;
            t = divide(mean(x) - mean(y), std::sqrt(pooled * (1 / n + 1 / m)));
        } else {
            const double a = vx / n, b = vy / m;
            t = divide(mean(x) - mean(y), std::sqrt(a + b));
            df = (a + b) * (a + b) / (a * a / (n - 1) + b * b / (m - 1));
        }
    }
    return tails * studentUpper(std::fabs(t), df);
}

Value fTest(Call& c) {
    const std::vector<double> x = c.numbers(0, 1), y = c.numbers(1, 2);
    const double vx = sampleVariance(x), vy = sampleVariance(y);
    if (vx == 0 || vy == 0) return ErrorCode::Div0;
    const double upper = fUpper(vx / vy, static_cast<double>(x.size() - 1), static_cast<double>(y.size() - 1));
    return 2 * std::min(upper, 1 - upper);
}

Value zTest(Call& c) {
    const std::vector<double> v = c.numbers(0, 1);
    if (v.empty()) return ErrorCode::NA;
    const double sigma = c.has(2) ? c.number(2) : std::sqrt(sampleVariance(v));
    if (sigma <= 0) return ErrorCode::Num;
    return 1 - normalCdf((mean(v) - c.number(1)) / (sigma / std::sqrt(static_cast<double>(v.size()))));
}

Value chiTest(Call& c) {
    const Array actual = c.array(0), expected = c.array(1);
    if (actual.rows != expected.rows || actual.columns != expected.columns) return ErrorCode::NA;
    double chi = 0;
    for (std::size_t i = 0; i < actual.items.size(); ++i) {
        const double e = toNumber(expected.items[i]);
        if (e < 0) return ErrorCode::Num;
        const double d = toNumber(actual.items[i]) - e;
        chi += divide(d * d, e);
    }
    const double df = actual.rows > 1 && actual.columns > 1 ? (actual.rows - 1.0) * (actual.columns - 1.0)
                                                            : static_cast<double>(actual.items.size()) - 1;
    if (df < 1) return ErrorCode::NA;
    return gammaQ(df / 2, chi / 2);
}

constexpr auto kSampleDeviation = [](Call& c) -> Value { return std::sqrt(sampleVariance(c.numbers())); };
constexpr auto kPopulationDeviation = [](Call& c) -> Value { return std::sqrt(populationVariance(c.numbers())); };
constexpr auto kSampleVariance = [](Call& c) -> Value { return sampleVariance(c.numbers()); };
constexpr auto kPopulationVariance = [](Call& c) -> Value { return populationVariance(c.numbers()); };
constexpr auto kForecast = [](Call& c) -> Value {
    const Bivariate s = bivariate(c, 2, 1);
    return s.meanY + divide(s.sxy, s.sxx) * (c.number(0) - s.meanX);
};
constexpr auto kPercentile = [](Call& c) -> Value { return percentileInclusive(c.numbers(0, 1), c.number(1)); };
constexpr auto kQuartile = [](Call& c) -> Value {
    const int q = c.integer(1);
    return q < 0 || q > 4 ? Value(ErrorCode::Num) : Value(percentileInclusive(c.numbers(0, 1), q / 4.0));
};
constexpr auto kCovarianceP = [](Call& c) -> Value {
    const Bivariate s = bivariate(c, 0, 1);
    return s.sxy / static_cast<double>(s.n);
};
constexpr auto kMode = [](Call& c) -> Value {
    const std::vector<double> m = modes(c.numbers());
    return m.empty() ? Value(ErrorCode::NA) : Value(m.front());
};
constexpr auto kRank = [](Call& c) -> Value { return rank(c, false); };
constexpr auto kPercentRank = [](Call& c) -> Value { return percentRank(c, false); };
constexpr auto kCorrelation = [](Call& c) -> Value { return correlation(bivariate(c, 0, 1)); };

}  // namespace

std::vector<FunctionInfo> statisticalFunctions() {
    return {
        {"AVERAGE", 1, -1, "R", [](Call& c) -> Value { return mean(c.numbers()); }},
        {"AVERAGEA", 1, -1, "R", [](Call& c) -> Value { return mean(numbersA(c)); }},
        {"AVEDEV", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                if (v.empty()) return ErrorCode::Num;
                const double m = mean(v);
                double total = 0;
                for (double x : v) total += std::fabs(x - m);
                return total / static_cast<double>(v.size());
            }},
        {"COUNT", 1, -1, "R",
            [](Call& c) -> Value {
                std::size_t n = 0;
                for (std::size_t i = 0; i < c.size(); ++i) {
                    c.forEach(i, [&](const Value& v, bool fromReference) {
                        if (v.isNumber()) ++n;
                        else if (!fromReference && !v.isError()) {
                            try {
                                toNumber(v);
                                ++n;
                            } catch (const FormulaError&) {
                            }
                        }
                    });
                }
                return n;
            },
            FunctionInfo::AcceptsErrors},
        {"COUNTA", 1, -1, "R",
            [](Call& c) -> Value {
                std::size_t n = 0;
                for (std::size_t i = 0; i < c.size(); ++i) c.forEach(i, [&](const Value&, bool) { ++n; });
                return n;
            },
            FunctionInfo::AcceptsErrors},
        {"COUNTBLANK", 1, 1, "R",
            [](Call& c) -> Value {
                double blank = 0;
                for (const Area& area : c.areas(0)) blank += static_cast<double>(area.range.cellCount());
                c.forEach(0, [&](const Value& v, bool) {
                    if (!v.isString() || !v.string().empty()) --blank;
                });
                return blank;
            }},
        {"MAX", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                return v.empty() ? 0 : *std::max_element(v.begin(), v.end());
            }},
        {"MIN", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                return v.empty() ? 0 : *std::min_element(v.begin(), v.end());
            }},
        {"MAXA", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = numbersA(c);
                return v.empty() ? 0 : *std::max_element(v.begin(), v.end());
            }},
        {"MINA", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = numbersA(c);
                return v.empty() ? 0 : *std::min_element(v.begin(), v.end());
            }},
        {"MEDIAN", 1, -1, "R", [](Call& c) -> Value { return percentileInclusive(c.numbers(), 0.5); }},
        {"MODE", 1, -1, "R", kMode},
        {"MODE.SNGL", 1, -1, "R", kMode},
        {"MODE.MULT", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> m = modes(c.numbers());
                if (m.empty()) return ErrorCode::NA;
                Array out(static_cast<std::uint32_t>(m.size()), 1);
                for (std::size_t i = 0; i < m.size(); ++i) out.items[i] = m[i];
                return out;
            }},
        {"GEOMEAN", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                if (v.empty()) return ErrorCode::Num;
                double total = 0;
                for (double x : v) {
                    if (x <= 0) return ErrorCode::Num;
                    total += std::log(x);
                }
                return std::exp(total / static_cast<double>(v.size()));
            }},
        {"HARMEAN", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                if (v.empty()) return ErrorCode::NA;
                double total = 0;
                for (double x : v) {
                    if (x <= 0) return ErrorCode::Num;
                    total += 1 / x;
                }
                return static_cast<double>(v.size()) / total;
            }},
        {"TRIMMEAN", 2, 2, "RV",
            [](Call& c) -> Value {
                std::vector<double> v = c.numbers(0, 1);
                const double percent = c.number(1);
                if (v.empty() || percent < 0 || percent >= 1) return ErrorCode::Num;
                std::sort(v.begin(), v.end());
                const auto cut = static_cast<std::ptrdiff_t>(stableFloor(percent * static_cast<double>(v.size()) / 2));
                return mean(std::vector<double>(v.begin() + cut, v.end() - cut));
            }},
        {"DEVSQ", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                return v.empty() ? Value(ErrorCode::Num) : Value(sumOfSquaredDeviations(v));
            }},

        {"STDEV", 1, -1, "R", kSampleDeviation},
        {"STDEV.S", 1, -1, "R", kSampleDeviation},
        {"STDEVP", 1, -1, "R", kPopulationDeviation},
        {"STDEV.P", 1, -1, "R", kPopulationDeviation},
        {"STDEVA", 1, -1, "R", [](Call& c) -> Value { return std::sqrt(sampleVariance(numbersA(c))); }},
        {"STDEVPA", 1, -1, "R", [](Call& c) -> Value { return std::sqrt(populationVariance(numbersA(c))); }},
        {"VAR", 1, -1, "R", kSampleVariance},
        {"VAR.S", 1, -1, "R", kSampleVariance},
        {"VARP", 1, -1, "R", kPopulationVariance},
        {"VAR.P", 1, -1, "R", kPopulationVariance},
        {"VARA", 1, -1, "R", [](Call& c) -> Value { return sampleVariance(numbersA(c)); }},
        {"VARPA", 1, -1, "R", [](Call& c) -> Value { return populationVariance(numbersA(c)); }},
        {"SKEW", 1, -1, "R", [](Call& c) -> Value { return skewness(c.numbers(), false); }},
        {"SKEW.P", 1, -1, "R", [](Call& c) -> Value { return skewness(c.numbers(), true); }},
        {"KURT", 1, -1, "R",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers();
                const auto n = static_cast<double>(v.size());
                if (v.size() < 4) return ErrorCode::Div0;
                const double m = mean(v), s = std::sqrt(sampleVariance(v));
                if (s == 0) return ErrorCode::Div0;
                double total = 0;
                for (double x : v) total += std::pow((x - m) / s, 4);
                return n * (n + 1) / ((n - 1) * (n - 2) * (n - 3)) * total -
                    3 * (n - 1) * (n - 1) / ((n - 2) * (n - 3));
            }},

        {"LARGE", 2, 2, "RV", [](Call& c) -> Value { return nth(c, true); }},
        {"SMALL", 2, 2, "RV", [](Call& c) -> Value { return nth(c, false); }},
        {"RANK", 2, 3, "VRV", kRank},
        {"RANK.EQ", 2, 3, "VRV", kRank},
        {"RANK.AVG", 2, 3, "VRV", [](Call& c) -> Value { return rank(c, true); }},
        {"PERCENTILE", 2, 2, "RV", kPercentile},
        {"PERCENTILE.INC", 2, 2, "RV", kPercentile},
        {"PERCENTILE.EXC", 2, 2, "RV",
            [](Call& c) -> Value { return percentileExclusive(c.numbers(0, 1), c.number(1)); }},
        {"QUARTILE", 2, 2, "RV", kQuartile},
        {"QUARTILE.INC", 2, 2, "RV", kQuartile},
        {"QUARTILE.EXC", 2, 2, "RV",
            [](Call& c) -> Value {
                const int q = c.integer(1);
                return q < 1 || q > 3 ? Value(ErrorCode::Num) : Value(percentileExclusive(c.numbers(0, 1), q / 4.0));
            }},
        {"PERCENTRANK", 2, 3, "RV", kPercentRank},
        {"PERCENTRANK.INC", 2, 3, "RV", kPercentRank},
        {"PERCENTRANK.EXC", 2, 3, "RV", [](Call& c) -> Value { return percentRank(c, true); }},
        {"FREQUENCY", 2, 2, "R",
            [](Call& c) -> Value {
                const std::vector<double> data = c.numbers(0, 1);
                const std::vector<double> bins = c.numbers(1, 2);
                std::vector<double> sorted = bins;
                std::sort(sorted.begin(), sorted.end());
                std::map<double, double> counts;
                double above = 0;
                for (double x : data) {
                    const auto it = std::lower_bound(sorted.begin(), sorted.end(), x);
                    if (it == sorted.end()) ++above;
                    else ++counts[*it];
                }
                Array out(static_cast<std::uint32_t>(bins.size()) + 1, 1);
                for (std::size_t i = 0; i < bins.size(); ++i) {
                    out.items[i] = counts[bins[i]];
                    counts[bins[i]] = 0;  // a repeated bin is not counted twice
                }
                out.items[bins.size()] = above;
                return out;
            }},
        {"PROB", 3, 4, "RRVV",
            [](Call& c) -> Value {
                std::vector<double> x, p;
                c.pairs(0, 1, x, p);
                const double low = c.number(2), high = c.number(3, low);
                double total = 0, all = 0;
                for (std::size_t i = 0; i < x.size(); ++i) {
                    if (p[i] < 0 || p[i] > 1) return ErrorCode::Num;
                    all += p[i];
                    if (x[i] >= low && x[i] <= high) total += p[i];
                }
                return std::fabs(all - 1) > 1e-7 ? Value(ErrorCode::Num) : Value(total);
            }},
        {"STANDARDIZE", 3, 3, "V",
            [](Call& c) -> Value {
                const double s = c.number(2);
                return s <= 0 ? Value(ErrorCode::Num) : Value((c.number(0) - c.number(1)) / s);
            }},

        // --- Two variables ---
        {"CORREL", 2, 2, "R", kCorrelation},
        {"PEARSON", 2, 2, "R", kCorrelation},
        {"RSQ", 2, 2, "R",
            [](Call& c) -> Value {
                const double r = correlation(bivariate(c, 0, 1));
                return r * r;
            }},
        {"COVAR", 2, 2, "R", kCovarianceP},
        {"COVARIANCE.P", 2, 2, "R", kCovarianceP},
        {"COVARIANCE.S", 2, 2, "R",
            [](Call& c) -> Value {
                const Bivariate s = bivariate(c, 0, 1);
                return divide(s.sxy, static_cast<double>(s.n) - 1);
            }},
        {"SLOPE", 2, 2, "R",
            [](Call& c) -> Value {
                const Bivariate s = bivariate(c, 1, 0);
                return divide(s.sxy, s.sxx);
            }},
        {"INTERCEPT", 2, 2, "R",
            [](Call& c) -> Value {
                const Bivariate s = bivariate(c, 1, 0);
                return s.meanY - divide(s.sxy, s.sxx) * s.meanX;
            }},
        {"STEYX", 2, 2, "R",
            [](Call& c) -> Value {
                const Bivariate s = bivariate(c, 1, 0);
                if (s.n < 3) return ErrorCode::Div0;
                return std::sqrt((s.syy - divide(s.sxy * s.sxy, s.sxx)) / (static_cast<double>(s.n) - 2));
            }},
        {"FORECAST", 3, 3, "VRR", kForecast},
        {"FORECAST.LINEAR", 3, 3, "VRR", kForecast},
        {"LINEST", 1, 4, "RRVV", [](Call& c) -> Value { return fit(c, false); }},
        {"LOGEST", 1, 4, "RRVV", [](Call& c) -> Value { return fit(c, true); }},
        {"TREND", 1, 4, "RRRV", [](Call& c) -> Value { return predict(c, false); }},
        {"GROWTH", 1, 4, "RRRV", [](Call& c) -> Value { return predict(c, true); }},

        // --- Tests -----
        {"TTEST", 4, 4, "RRVV", tTest},
        {"T.TEST", 4, 4, "RRVV", tTest},
        {"FTEST", 2, 2, "R", fTest},
        {"F.TEST", 2, 2, "R", fTest},
        {"ZTEST", 2, 3, "RVV", zTest},
        {"Z.TEST", 2, 3, "RVV", zTest},
        {"CHITEST", 2, 2, "R", chiTest},
        {"CHISQ.TEST", 2, 2, "R", chiTest},
    };
}

}  // namespace sharpexcel::calc
