#include "calc/numeric.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "calc/value.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc::numeric {

double tidy(double v) {
    const text::Decimal d = text::toDecimal(v, 15);
    if (d.digits.empty()) return std::isfinite(v) ? 0 : v;
    return text::parseNumber((d.negative ? "-0." : "0.") + d.digits + "e" + std::to_string(d.exponent)).value_or(v);
}

double stableFloor(double q) {
    const double nearest = std::round(q);
    return std::fabs(q - nearest) <= std::fabs(q) * 1e-14 ? nearest : std::floor(q);
}

double stableCeil(double q) {
    const double nearest = std::round(q);
    return std::fabs(q - nearest) <= std::fabs(q) * 1e-14 ? nearest : std::ceil(q);
}

double cutDecimal(double v, int places, bool up) {
    places = std::clamp(places, -400, 400);
    text::Decimal d = text::toDecimal(v, 15);
    if (d.digits.empty()) return 0;
    const int keep = d.exponent + places;
    if (keep >= static_cast<int>(d.digits.size())) return v;
    if (up) {
        // The dropped part is always nonzero; round the last kept digit up.
        const double unit = std::pow(10.0, places);
        text::Decimal kept = d;
        kept.digits.resize(static_cast<std::size_t>(std::max(keep, 0)));
        const double base = kept.digits.empty()
                                ? 0
                                : text::parseNumber("0." + kept.digits + "e" + std::to_string(d.exponent)).value_or(0);
        const double result = tidy(places >= 0 ? base + 1 / unit : base + std::pow(10.0, -places));
        return d.negative ? -result : result;
    }
    if (keep <= 0) return 0;
    d.digits.resize(static_cast<std::size_t>(keep));
    return text::parseNumber((d.negative ? "-0." : "0.") + d.digits + "e" + std::to_string(d.exponent)).value_or(v);
}

double factorial(double n) {
    n = std::floor(n);
    if (n < 0 || n > 170) fail(ErrorCode::Num);
    double r = 1;
    for (int i = 2; i <= static_cast<int>(n); ++i) r *= i;
    return r;
}

double combinations(double n, double k) {
    n = std::floor(n);
    k = std::floor(k);
    if (n < 0 || k < 0 || k > n) fail(ErrorCode::Num);
    k = std::min(k, n - k);
    if (k > 1e6) fail(ErrorCode::Num);
    double r = 1;
    for (double i = 1; i <= k; ++i) {
        r = r * (n - k + i) / i;
        if (!std::isfinite(r)) fail(ErrorCode::Num);
    }
    return r < 1e15 ? std::round(r) : r;
}

double logFactorial(double n) { return std::lgamma(n + 1); }

// --- Distributions -----------------------------------------------------------------

double normalPdf(double z) noexcept { return std::exp(-z * z / 2) / std::sqrt(2 * kPi); }
double normalCdf(double z) noexcept { return std::erfc(-z / std::sqrt(2.0)) / 2; }

double normalInverse(double p) {
    if (!(p > 0 && p < 1)) fail(ErrorCode::Num);
    if (p == 0.5) return 0;
    // A rough rational estimate, brought close to machine precision with Halley steps.
    const double tail = std::min(p, 1 - p);
    const double t = std::sqrt(-2 * std::log(tail));
    double z = t - (2.515517 + 0.802853 * t + 0.010328 * t * t) /
                       (1 + 1.432788 * t + 0.189269 * t * t + 0.001308 * t * t * t);
    z = -z;  // lower tail
    for (int i = 0; i < 4; ++i) {
        const double error = normalCdf(z) - tail;
        const double u = error / normalPdf(z);
        z -= u / (1 + z * u / 2);
    }
    return p < 0.5 ? z : -z;
}

namespace {

constexpr double kEpsilon = 1e-16;
/// A few hundred steps are enough even when the parameters are 1e6. A calculation that does not converge gives
/// #NUM! rather than a wrong number.
constexpr int kMaxSteps = 100000;

double gammaSeries(double a, double x) {
    double term = 1 / a;
    double total = term;
    for (int n = 1; n < kMaxSteps; ++n) {
        term *= x / (a + n);
        total += term;
        if (std::fabs(term) < std::fabs(total) * kEpsilon) return total * std::exp(-x + a * std::log(x) - std::lgamma(a));
    }
    fail(ErrorCode::Num);
}

/// Continued fraction by Lentz's method (upper tail).
double gammaFraction(double a, double x) {
    constexpr double tiny = 1e-300;
    double b = x + 1 - a;
    double c = 1 / tiny;
    double d = 1 / (std::fabs(b) < tiny ? tiny : b);
    double h = d;
    for (int i = 1; i < kMaxSteps; ++i) {
        const double an = -i * (i - a);
        b += 2;
        d = an * d + b;
        if (std::fabs(d) < tiny) d = tiny;
        c = b + an / c;
        if (std::fabs(c) < tiny) c = tiny;
        d = 1 / d;
        const double step = d * c;
        h *= step;
        if (std::fabs(step - 1) < kEpsilon) return h * std::exp(-x + a * std::log(x) - std::lgamma(a));
    }
    fail(ErrorCode::Num);
}

double betaFraction(double x, double a, double b) {
    constexpr double tiny = 1e-300;
    double c = 1;
    double d = 1 - (a + b) * x / (a + 1);
    if (std::fabs(d) < tiny) d = tiny;
    d = 1 / d;
    double h = d;
    for (int m = 1; m < kMaxSteps; ++m) {
        for (int half = 0; half < 2; ++half) {
            const double an = half == 0 ? m * (b - m) * x / ((a + 2 * m - 1) * (a + 2 * m))
                                        : -(a + m) * (a + b + m) * x / ((a + 2 * m) * (a + 2 * m + 1));
            d = 1 + an * d;
            if (std::fabs(d) < tiny) d = tiny;
            c = 1 + an / c;
            if (std::fabs(c) < tiny) c = tiny;
            d = 1 / d;
            h *= d * c;
        }
        if (std::fabs(d * c - 1) < kEpsilon) return h;
    }
    fail(ErrorCode::Num);
}

}  // namespace

double gammaP(double a, double x) {
    if (x <= 0) return 0;
    return x < a + 1 ? gammaSeries(a, x) : 1 - gammaFraction(a, x);
}

double gammaQ(double a, double x) {
    if (x <= 0) return 1;
    return x < a + 1 ? 1 - gammaSeries(a, x) : gammaFraction(a, x);
}

double betaRegularized(double x, double a, double b) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    const double front = std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b) + a * std::log(x) + b * std::log1p(-x));
    if (x < (a + 1) / (a + b + 2)) return front * betaFraction(x, a, b) / a;
    return 1 - front * betaFraction(1 - x, b, a) / b;
}

double studentUpper(double t, double df) {
    const double half = betaRegularized(df / (df + t * t), df / 2, 0.5) / 2;
    return t >= 0 ? half : 1 - half;
}

double studentCdf(double t, double df) { return studentUpper(-t, df); }

double fUpper(double f, double d1, double d2) {
    if (f <= 0) return 1;
    return betaRegularized(d2 / (d2 + d1 * f), d2 / 2, d1 / 2);
}

double invert(const std::function<double(double)>& f, double target, double low, double high, bool increasing) {
    const auto below = [&](double x) {
        detail::checkInterrupt();
        return increasing ? f(x) < target : f(x) > target;
    };
    for (int i = 0; below(high); ++i) {
        if (i > 1000) fail(ErrorCode::Num);
        low = high;
        high = high > 0 ? high * 2 : high / 2 + 1;
    }
    for (int i = 0; i < 400; ++i) {
        const double middle = low + (high - low) / 2;
        if (middle == low || middle == high) break;
        (below(middle) ? low : high) = middle;
        if (high - low < std::fabs(high) * 2e-16) break;
    }
    return low + (high - low) / 2;
}

// --- Descriptive statistics ------------------------------------------------------------

double sum(const std::vector<double>& v) noexcept {
    double total = 0;
    double carry = 0;
    for (double x : v) {
        const double t = total + x;
        carry += std::fabs(total) >= std::fabs(x) ? (total - t) + x : (x - t) + total;
        total = t;
    }
    const double r = total + carry;
    return std::isfinite(r) ? r : total;
}

double mean(const std::vector<double>& v) {
    if (v.empty()) fail(ErrorCode::Div0);
    return sum(v) / static_cast<double>(v.size());
}

double sumOfSquaredDeviations(const std::vector<double>& v) {
    const double m = mean(v);
    double squares = 0;
    double drift = 0;
    for (double x : v) {
        squares += (x - m) * (x - m);
        drift += x - m;
    }
    return squares - drift * drift / static_cast<double>(v.size());
}

double percentileInclusive(std::vector<double> v, double k) {
    if (v.empty() || k < 0 || k > 1) fail(ErrorCode::Num);
    std::sort(v.begin(), v.end());
    const double position = k * static_cast<double>(v.size() - 1);
    const auto index = static_cast<std::size_t>(position);
    if (index + 1 >= v.size()) return v.back();
    return v[index] + (position - static_cast<double>(index)) * (v[index + 1] - v[index]);
}

double percentileExclusive(std::vector<double> v, double k) {
    const auto n = static_cast<double>(v.size());
    if (v.empty() || k <= 0 || k >= 1) fail(ErrorCode::Num);
    const double position = k * (n + 1);
    if (position < 1 || position > n) fail(ErrorCode::Num);
    std::sort(v.begin(), v.end());
    const auto index = static_cast<std::size_t>(position) - 1;
    if (index + 1 >= v.size()) return v.back();
    return v[index] + (position - std::floor(position)) * (v[index + 1] - v[index]);
}

double solve(const std::function<double(double)>& f, double guess, double lowest) {
    double x = guess;
    for (int i = 0; i < 100; ++i) {
        detail::checkInterrupt();
        const double y = f(x);
        if (!std::isfinite(y)) break;
        const double h = std::max(std::fabs(x) * 1e-7, 1e-9);
        const double slope = (f(x + h) - f(x - h)) / (2 * h);
        if (slope == 0 || !std::isfinite(slope)) break;
        double next = x - y / slope;
        if (next <= lowest) next = (x + lowest) / 2;
        if (std::fabs(next - x) <= 1e-14 * std::max(1.0, std::fabs(next))) return next;
        x = next;
    }
    if (std::fabs(f(x)) < 1e-9) return x;
    // If Newton did not converge, look for an interval where the sign changes.
    double previous = lowest + 1e-9;
    double previousValue = f(previous);
    for (double step = 1e-3; previous < 1e6; step *= 1.1) {
        detail::checkInterrupt();
        const double next = previous + step;
        const double value = f(next);
        if (std::isfinite(previousValue) && std::isfinite(value) && (previousValue < 0) != (value < 0)) {
            double a = previous, b = next;
            for (int i = 0; i < 200 && b - a > 1e-15 * std::max(1.0, std::fabs(b)); ++i) {
                detail::checkInterrupt();
                const double m = (a + b) / 2;
                if ((f(m) < 0) == (previousValue < 0)) a = m;
                else b = m;
            }
            return (a + b) / 2;
        }
        previous = next;
        previousValue = value;
    }
    fail(ErrorCode::Num);
}

// --- Linear algebra ------------------------------------------------------------------------

/// Largest matrix order for operations of cubic cost.
constexpr std::size_t kMaxOrder = 2000;

bool invertMatrix(std::vector<double>& m, std::size_t n) {
    if (n > kMaxOrder) fail(ErrorCode::Value);
    std::vector<double> inverse(n * n);
    detail::Poll poll;
    for (std::size_t i = 0; i < n; ++i) inverse[i * n + i] = 1;
    double scale = 0;
    for (double v : m) scale = std::max(scale, std::fabs(v));
    for (std::size_t column = 0; column < n; ++column) {
        std::size_t pivot = column;
        for (std::size_t r = column + 1; r < n; ++r) {
            if (std::fabs(m[r * n + column]) > std::fabs(m[pivot * n + column])) pivot = r;
        }
        if (std::fabs(m[pivot * n + column]) <= scale * 1e-15) return false;
        if (pivot != column) {
            for (std::size_t c = 0; c < n; ++c) {
                std::swap(m[pivot * n + c], m[column * n + c]);
                std::swap(inverse[pivot * n + c], inverse[column * n + c]);
            }
        }
        const double divisor = m[column * n + column];
        for (std::size_t c = 0; c < n; ++c) {
            m[column * n + c] /= divisor;
            inverse[column * n + c] /= divisor;
        }
        for (std::size_t r = 0; r < n; ++r) {
            poll(n);
            const double factor = m[r * n + column];
            if (r == column || factor == 0) continue;
            for (std::size_t c = 0; c < n; ++c) {
                m[r * n + c] -= factor * m[column * n + c];
                inverse[r * n + c] -= factor * inverse[column * n + c];
            }
        }
    }
    m = std::move(inverse);
    return true;
}

double determinant(std::vector<double> m, std::size_t n) {
    if (n > kMaxOrder) fail(ErrorCode::Value);
    detail::Poll poll;
    double result = 1;
    for (std::size_t column = 0; column < n; ++column) {
        std::size_t pivot = column;
        for (std::size_t r = column + 1; r < n; ++r) {
            if (std::fabs(m[r * n + column]) > std::fabs(m[pivot * n + column])) pivot = r;
        }
        if (m[pivot * n + column] == 0) return 0;
        if (pivot != column) {
            for (std::size_t c = 0; c < n; ++c) std::swap(m[pivot * n + c], m[column * n + c]);
            result = -result;
        }
        result *= m[column * n + column];
        for (std::size_t r = column + 1; r < n; ++r) {
            poll(n);
            const double factor = m[r * n + column] / m[column * n + column];
            for (std::size_t c = column; c < n; ++c) m[r * n + c] -= factor * m[column * n + c];
        }
    }
    return result;
}

/// Columns that are not a linear combination of the others. Excel drops the redundant ones from the model and
/// their coefficients become 0.
static std::vector<std::size_t> independentColumns(const std::vector<double>& normal, const std::vector<double>& x,
                                                   std::size_t n, std::size_t k) {
    std::vector<std::size_t> used;
    std::vector<double> lower(k * k);  // Cholesky factor of the columns in use
    detail::Poll poll;
    for (std::size_t j = 0; j < k; ++j) {
        poll(k * (j + 1));
        double rest = normal[j * k + j], raw = 0;
        for (std::size_t i = 0; i < n; ++i) raw += x[i * k + j] * x[i * k + j];
        for (std::size_t a = 0; a < used.size(); ++a) {
            double v = normal[j * k + used[a]];
            for (std::size_t b = 0; b < a; ++b) v -= lower[j * k + b] * lower[used[a] * k + b];
            v /= lower[used[a] * k + a];
            lower[j * k + a] = v;
            rest -= v * v;
        }
        if (rest <= normal[j * k + j] * 1e-13 || normal[j * k + j] <= raw * 1e-26) continue;
        lower[j * k + used.size()] = std::sqrt(rest);
        used.push_back(j);
    }
    return used;
}

Regression regress(const std::vector<double>& y, const std::vector<double>& x, std::size_t k, bool constant) {
    const std::size_t n = y.size();
    if (n == 0 || x.size() != n * k) fail(ErrorCode::Ref);
    if (k > kMaxOrder) fail(ErrorCode::Value);
    detail::Poll poll;
    // Shifting the columns by their mean makes the normal equations well conditioned.
    std::vector<double> xMean(k);
    double yMean = 0;
    if (constant) {
        for (std::size_t i = 0; i < n; ++i) {
            yMean += y[i] / static_cast<double>(n);
            for (std::size_t j = 0; j < k; ++j) xMean[j] += x[i * k + j] / static_cast<double>(n);
        }
    }
    std::vector<double> normal(k * k);
    std::vector<double> right(k);
    double total = 0;
    for (std::size_t i = 0; i < n; ++i) {
        poll(k * k);
        const double dy = y[i] - yMean;
        total += dy * dy;
        for (std::size_t a = 0; a < k; ++a) {
            const double da = x[i * k + a] - xMean[a];
            right[a] += da * dy;
            for (std::size_t b = 0; b < k; ++b) normal[a * k + b] += da * (x[i * k + b] - xMean[b]);
        }
    }
    const std::vector<std::size_t> used = independentColumns(normal, x, n, k);
    const std::size_t u = used.size();
    std::vector<double> reduced(u * u);
    for (std::size_t a = 0; a < u; ++a) {
        for (std::size_t b = 0; b < u; ++b) reduced[a * u + b] = normal[used[a] * k + used[b]];
    }
    if (u > 0 && !invertMatrix(reduced, u)) fail(ErrorCode::Num);
    std::vector<double> inverse(k * k);  // rows and columns of the dropped variables stay zero
    for (std::size_t a = 0; a < u; ++a) {
        for (std::size_t b = 0; b < u; ++b) inverse[used[a] * k + used[b]] = reduced[a * u + b];
    }
    Regression r;
    r.coefficients.assign(k + 1, 0);
    for (std::size_t a = 0; a < k; ++a) {
        for (std::size_t b = 0; b < k; ++b) r.coefficients[a] += inverse[a * k + b] * right[b];
    }
    double intercept = yMean;
    for (std::size_t a = 0; a < k; ++a) intercept -= r.coefficients[a] * xMean[a];
    r.coefficients[k] = constant ? intercept : 0;
    for (std::size_t i = 0; i < n; ++i) {
        double fitted = r.coefficients[k];
        for (std::size_t a = 0; a < k; ++a) fitted += r.coefficients[a] * x[i * k + a];
        r.residualSum += (y[i] - fitted) * (y[i] - fitted);
    }
    if (r.residualSum < total * 1e-28) r.residualSum = 0;
    r.regressionSum = total - r.residualSum;
    r.rSquared = total == 0 ? 1 : r.regressionSum / total;
    r.degreesOfFreedom = static_cast<double>(n) - static_cast<double>(u) - (constant ? 1 : 0);
    const double variance = r.degreesOfFreedom > 0 ? r.residualSum / r.degreesOfFreedom : 0;
    r.standardError = std::sqrt(variance);
    r.fStatistic = variance == 0 || u == 0 ? std::numeric_limits<double>::infinity()
                                           : r.regressionSum / static_cast<double>(u) / variance;
    r.standardErrors.assign(k + 1, 0);
    double interceptVariance = 1.0 / static_cast<double>(n);
    for (std::size_t a = 0; a < k; ++a) {
        r.standardErrors[a] = std::sqrt(variance * inverse[a * k + a]);
        for (std::size_t b = 0; b < k; ++b) interceptVariance += xMean[a] * inverse[a * k + b] * xMean[b];
    }
    r.standardErrors[k] = constant ? std::sqrt(variance * interceptVariance) : std::numeric_limits<double>::quiet_NaN();
    return r;
}

// --- Bessel ------------------------------------------------------------------------------------
// Bessel functions of integer order are calculated from their integral representations. The trapezoidal rule
// converges exponentially for periodic or rapidly decaying integrands.

namespace {

constexpr int kMaxBesselOrder = 100000;

template <class F>
double trapezoid(F f, double from, double to, int steps) {
    const double h = (to - from) / steps;
    double total = (f(from) + f(to)) / 2;
    detail::Poll poll;
    for (int i = 1; i < steps; ++i) {
        poll();
        total += f(from + i * h);
    }
    return total * h;
}

/// Tanh-sinh transformation for a finite interval whose end points are not smooth.
template <class F>
double tanhSinh(F f, double from, double to) {
    const double middle = (from + to) / 2;
    const double half = (to - from) / 2;
    return trapezoid(
        [&](double t) {
            const double s = kPi / 2 * std::sinh(t);
            const double weight = kPi / 2 * std::cosh(t) / (std::cosh(s) * std::cosh(s));
            return weight < 1e-300 ? 0.0 : f(middle + half * std::tanh(s)) * weight * half;
        },
        -4.0, 4.0, 1600);
}

}  // namespace

double besselJ(int n, double x) {
    if (n > kMaxBesselOrder) fail(ErrorCode::Num);
    if (std::fabs(x) > 1e5) fail(ErrorCode::Num);
    if (x == 0) return n == 0 ? 1 : 0;
    const int steps = 64 + 2 * n + static_cast<int>(2 * std::fabs(x));
    return trapezoid([&](double t) { return std::cos(n * t - x * std::sin(t)); }, 0, kPi, steps) / kPi;
}

double besselI(int n, double x) {
    if (n > kMaxBesselOrder) fail(ErrorCode::Num);
    if (std::fabs(x) > 700) fail(ErrorCode::Num);
    if (x == 0) return n == 0 ? 1 : 0;
    const int steps = 64 + 2 * n + static_cast<int>(2 * std::fabs(x));
    return trapezoid([&](double t) { return std::exp(x * std::cos(t)) * std::cos(n * t); }, 0, kPi, steps) / kPi;
}

double besselK(int n, double x) {
    if (x <= 0 || n > kMaxBesselOrder) fail(ErrorCode::Num);
    double end = 1;
    while (x * std::cosh(end) - n * end < 750 && end < 750) end += 0.5;
    return trapezoid([&](double t) { return std::exp(-x * std::cosh(t) + n * t) * (1 + std::exp(-2.0 * n * t)) / 2; }, 0,
                     end, static_cast<int>(end * 64) + 200);
}

double besselY(int n, double x) {
    if (x <= 0 || x > 1e4 || n > kMaxBesselOrder) fail(ErrorCode::Num);
    // For large n the direct integral loses precision to cancellation; recur upwards from Y0 and Y1.
    const auto base = [&](int m) {
        const int pieces = 1 + static_cast<int>(x / 20);
        double oscillating = 0;
        for (int i = 0; i < pieces; ++i)
            oscillating += tanhSinh([&](double t) { return std::sin(x * std::sin(t) - m * t); }, kPi * i / pieces,
                                    kPi * (i + 1) / pieces);
        double end = 1;
        while (x * std::sinh(end) - m * end < 745 && end < 750) end += 0.5;
        const double sign = m % 2 == 0 ? 1 : -1;
        const double decaying = tanhSinh(
            [&](double t) { return (std::exp(m * t) + sign * std::exp(-m * t)) * std::exp(-x * std::sinh(t)); }, 0, end);
        return (oscillating - decaying) / kPi;
    };
    double previous = base(0);
    if (n == 0) return previous;
    double current = base(1);
    for (int m = 1; m < n; ++m) {
        const double next = 2.0 * m / x * current - previous;
        previous = current;
        current = next;
    }
    return current;
}

// --- Dates ----------------------------------------------------------------------------------------

double requireDay(double serial) {
    const double day = std::floor(serial);
    if (!(day >= 0 && day <= 2958465)) fail(ErrorCode::Num);
    return day;
}

double days360(double start, double end, bool european) {
    const DateTime a = Date::fromSerial(requireDay(start));
    const DateTime b = Date::fromSerial(requireDay(end));
    int d1 = a.day;
    int d2 = b.day;
    if (european) {
        d1 = std::min(d1, 30);
        d2 = std::min(d2, 30);
    } else {
        const bool startIsLast = d1 == Date::daysInMonth(a.year, a.month);
        if (startIsLast) d1 = 30;
        if (d2 == 31 && d1 >= 30) d2 = 30;
        if (d1 == 31) d1 = 30;
    }
    return (b.year - a.year) * 360.0 + (b.month - a.month) * 30.0 + (d2 - d1);
}

double yearFraction(double start, double end, int basis) {
    start = requireDay(start);
    end = requireDay(end);
    if (start > end) std::swap(start, end);
    if (start == end) return 0;
    const DateTime a = Date::fromSerial(start);
    const DateTime b = Date::fromSerial(end);
    switch (basis) {
        case 0: {
            // US 30/360: the end of February counts as 30.
            int d1 = a.day, d2 = b.day;
            const bool firstFebruaryEnd = a.month == 2 && a.day == Date::daysInMonth(a.year, 2);
            const bool secondFebruaryEnd = b.month == 2 && b.day == Date::daysInMonth(b.year, 2);
            if (firstFebruaryEnd && secondFebruaryEnd) d2 = 30;
            if (firstFebruaryEnd) d1 = 30;
            if (d2 == 31 && d1 >= 30) d2 = 30;
            if (d1 == 31) d1 = 30;
            return ((b.year - a.year) * 360.0 + (b.month - a.month) * 30.0 + d2 - d1) / 360;
        }
        case 1: {
            const bool withinYear = a.year == b.year || (b.year == a.year + 1 && (a.month > b.month || (a.month == b.month && a.day >= b.day)));
            double yearLength = 0;
            if (withinYear) {
                bool leap = false;
                if (a.year == b.year) {
                    leap = Date::isLeapYear(a.year);
                } else {
                    // Is there a 29 February within the interval?
                    for (int y : {a.year, b.year}) {
                        if (!Date::isLeapYear(y)) continue;
                        const double leapDay = Date::toSerial(y, 2, 29);
                        if (leapDay >= start && leapDay <= end) leap = true;
                    }
                }
                yearLength = leap ? 366 : 365;
            } else {
                double days = 0;
                for (int y = a.year; y <= b.year; ++y) days += Date::isLeapYear(y) ? 366 : 365;
                yearLength = days / (b.year - a.year + 1);
            }
            return (end - start) / yearLength;
        }
        case 2: return (end - start) / 360;
        case 3: return (end - start) / 365;
        case 4: return days360(start, end, true) / 360;
        default: fail(ErrorCode::Num);
    }
}

double addMonths(double serial, double months, bool endOfMonth) {
    if (!(std::fabs(months) <= 120000)) fail(ErrorCode::Num);
    const DateTime d = Date::fromSerial(requireDay(serial));
    const int total = d.year * 12 + d.month - 1 + static_cast<int>(std::trunc(months));
    const int year = total / 12;
    const int month = total % 12 + 1;
    if (year < 1900 || year > 9999) fail(ErrorCode::Num);
    const int last = Date::daysInMonth(year, month);
    return Date::toSerial(year, month, endOfMonth ? last : std::min(d.day, last));
}

}  // namespace sharpexcel::calc::numeric
