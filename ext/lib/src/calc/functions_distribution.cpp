// Probability distributions.
#include <algorithm>
#include <cmath>

#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "util/guard.hpp"

namespace sharpexcel::calc {

using namespace numeric;

namespace {

void require(bool ok) {
    if (!ok) fail(ErrorCode::Num);
}

/// Beyond this, k + 1 == k is possible, and loops that count one by one would not advance.
constexpr double kMaxCount = 9007199254740992.0;

double probability(double p) {
    require(p > 0 && p < 1);
    return p;
}

// --- Discrete distributions ------------------------------------------------------

double binomialPmf(double k, double n, double p) {
    if (k < 0 || k > n) return 0;
    if (p == 0) return k == 0 ? 1 : 0;
    if (p == 1) return k == n ? 1 : 0;
    return std::exp(
        logFactorial(n) - logFactorial(k) - logFactorial(n - k) + k * std::log(p) + (n - k) * std::log1p(-p));
}

double binomialCdf(double k, double n, double p) {
    if (k < 0) return 0;
    if (k >= n) return 1;
    return betaRegularized(1 - p, n - k, k + 1);
}

Value binomial(Call& c) {
    const double k = std::floor(c.number(0)), n = std::floor(c.number(1)), p = c.number(2);
    require(k >= 0 && k <= n && p >= 0 && p <= 1);
    return c.boolean(3) ? binomialCdf(k, n, p) : binomialPmf(k, n, p);
}

Value binomialInverse(Call& c) {
    const double n = std::floor(c.number(0)), p = c.number(1), alpha = c.number(2);
    require(n >= 0 && n < kMaxCount && p >= 0 && p <= 1 && alpha >= 0 && alpha <= 1);
    double low = 0, high = n;
    while (low < high) {
        const double middle = std::floor((low + high) / 2);
        if (binomialCdf(middle, n, p) >= alpha) high = middle;
        else low = middle + 1;
    }
    return low;
}

double poissonPmf(double k, double m) {
    return m == 0 ? (k == 0 ? 1 : 0) : std::exp(k * std::log(m) - m - logFactorial(k));
}

Value poisson(Call& c) {
    const double k = std::floor(c.number(0)), m = c.number(1);
    require(k >= 0 && m >= 0);
    return c.boolean(2) ? gammaQ(k + 1, m) : poissonPmf(k, m);
}

double hypergeometricPmf(double k, double n, double successes, double size) {
    if (k < std::max(0.0, n + successes - size) || k > std::min(n, successes)) return 0;
    const auto logChoose = [](double a, double b) { return logFactorial(a) - logFactorial(b) - logFactorial(a - b); };
    return std::exp(logChoose(successes, k) + logChoose(size - successes, n - k) - logChoose(size, n));
}

Value hypergeometric(Call& c) {
    const double k = std::floor(c.number(0)), n = std::floor(c.number(1)), s = std::floor(c.number(2)),
                 size = std::floor(c.number(3));
    require(k >= 0 && n > 0 && n <= size && s > 0 && s <= size && size > 0 && k <= n && k <= s);
    if (!c.boolean(4, false)) return hypergeometricPmf(k, n, s, size);
    require(k <= 1e6);
    detail::Poll poll;
    double total = 0;
    for (double i = std::max(0.0, n + s - size); i <= k; ++i) {
        poll(16);
        total += hypergeometricPmf(i, n, s, size);
    }
    return std::min(total, 1.0);
}

double negativeBinomialPmf(double failures, double successes, double p) {
    return std::exp(std::lgamma(failures + successes) - logFactorial(failures) - std::lgamma(successes) +
        successes * std::log(p) + failures * std::log1p(-p));
}

// --- Continuous distributions -------------------------------------------------------

Value normal(Call& c) {
    const double x = c.number(0), m = c.number(1), s = c.number(2);
    require(s > 0);
    const double z = (x - m) / s;
    return c.boolean(3) ? normalCdf(z) : normalPdf(z) / s;
}

Value normalInv(Call& c) {
    const double s = c.number(2);
    require(s > 0);
    return c.number(1) + s * normalInverse(c.number(0));
}

Value lognormalInv(Call& c) {
    const double s = c.number(2);
    require(s > 0);
    return std::exp(c.number(1) + s * normalInverse(c.number(0)));
}

Value exponential(Call& c) {
    const double x = c.number(0), rate = c.number(1);
    require(x >= 0 && rate > 0);
    return c.boolean(2) ? -std::expm1(-rate * x) : rate * std::exp(-rate * x);
}

Value weibull(Call& c) {
    const double x = c.number(0), a = c.number(1), b = c.number(2);
    require(x >= 0 && a > 0 && b > 0);
    const double t = std::pow(x / b, a);
    return c.boolean(3) ? -std::expm1(-t) : a / b * std::pow(x / b, a - 1) * std::exp(-t);
}

double gammaDensity(double x, double a, double b) {
    if (x == 0) return a < 1 ? HUGE_VAL : a == 1 ? 1 / b : 0;
    return std::exp((a - 1) * std::log(x) - x / b - a * std::log(b) - std::lgamma(a));
}

Value gammaDistribution(Call& c) {
    const double x = c.number(0), a = c.number(1), b = c.number(2);
    require(x >= 0 && a > 0 && b > 0);
    return c.boolean(3) ? gammaP(a, x / b) : gammaDensity(x, a, b);
}

/// Solves from the upper tail when p > 0.5, to keep precision in the narrow tail.
double gammaInverse(double p, double a, double b) {
    const double start = std::max(a, 1.0);
    if (p <= 0.5) return b * invert([&](double x) { return gammaP(a, x); }, p, 0, start, true);
    return b * invert([&](double x) { return gammaQ(a, x); }, 1 - p, 0, start, false);
}
double gammaUpperInverse(double q, double a, double b) {
    const double start = std::max(a, 1.0);
    if (q <= 0.5) return b * invert([&](double x) { return gammaQ(a, x); }, q, 0, start, false);
    return b * invert([&](double x) { return gammaP(a, x); }, 1 - q, 0, start, true);
}

Value gammaInv(Call& c) {
    const double p = c.number(0), a = c.number(1), b = c.number(2);
    require(p >= 0 && p < 1 && a > 0 && b > 0);
    return p == 0 ? 0 : gammaInverse(p, a, b);
}

double degrees(double df) {
    df = std::floor(df);
    require(df >= 1 && df <= 1e10);
    return df;
}

Value chiUpper(Call& c) {
    const double x = c.number(0), df = degrees(c.number(1));
    require(x >= 0);
    return gammaQ(df / 2, x / 2);
}

Value chiUpperInv(Call& c) {
    const double p = c.number(0), df = degrees(c.number(1));
    require(p > 0 && p <= 1);
    return p == 1 ? 0 : gammaUpperInverse(p, df / 2, 2);
}

Value fUpperTail(Call& c) {
    const double x = c.number(0), d1 = degrees(c.number(1)), d2 = degrees(c.number(2));
    require(x >= 0);
    return fUpper(x, d1, d2);
}

double fUpperInverse(double q, double d1, double d2) {
    return invert([&](double x) { return fUpper(x, d1, d2); }, q, 0, 1, false);
}

Value fUpperInv(Call& c) {
    const double p = c.number(0), d1 = degrees(c.number(1)), d2 = degrees(c.number(2));
    require(p > 0 && p <= 1);
    return p == 1 ? 0 : fUpperInverse(p, d1, d2);
}

double studentUpperInverse(double q, double df) {
    if (q == 0.5) return 0;
    if (q > 0.5) return -studentUpperInverse(1 - q, df);
    return invert([&](double t) { return studentUpper(t, df); }, q, 0, 1, false);
}

Value studentTwoTailInv(Call& c) {
    const double p = c.number(0), df = degrees(c.number(1));
    require(p > 0 && p <= 1);
    return p == 1 ? 0 : studentUpperInverse(p / 2, df);
}

Value betaDistribution(Call& c, bool cumulative, std::size_t bounds) {
    const double x = c.number(0), a = c.number(1), b = c.number(2);
    const double low = c.number(bounds, 0), high = c.number(bounds + 1, 1);
    require(a > 0 && b > 0 && x >= low && x <= high && low < high);
    const double t = (x - low) / (high - low);
    if (cumulative) return betaRegularized(t, a, b);
    if ((t == 0 && a < 1) || (t == 1 && b < 1)) return ErrorCode::Num;
    return std::exp(std::lgamma(a + b) - std::lgamma(a) - std::lgamma(b)) * std::pow(t, a - 1) *
        std::pow(1 - t, b - 1) / (high - low);
}

Value betaInv(Call& c) {
    const double p = probability(c.number(0)), a = c.number(1), b = c.number(2);
    const double low = c.number(3, 0), high = c.number(4, 1);
    require(a > 0 && b > 0 && low < high);
    return low + (high - low) * invert([&](double x) { return betaRegularized(x, a, b); }, p, 0, 1, true);
}

Value confidenceNormal(Call& c) {
    const double alpha = probability(c.number(0)), s = c.number(1), n = std::floor(c.number(2));
    require(s > 0 && n >= 1);
    return -normalInverse(alpha / 2) * s / std::sqrt(n);
}

double logGamma(double x) {
    require(x > 0);
    return std::lgamma(x);
}

constexpr auto kNormalS = [](Call& c) -> Value { return normalCdf(c.number(0)); };
constexpr auto kNormalSInv = [](Call& c) -> Value { return normalInverse(c.number(0)); };
constexpr auto kLogGamma = [](Call& c) -> Value { return logGamma(c.number(0)); };

}  // namespace

std::vector<FunctionInfo> distributionFunctions() {
    return {
        {"NORMDIST", 4, 4, "V", normal},
        {"NORM.DIST", 4, 4, "V", normal},
        {"NORMINV", 3, 3, "V", normalInv},
        {"NORM.INV", 3, 3, "V", normalInv},
        {"NORMSDIST", 1, 1, "V", kNormalS},
        {"NORM.S.DIST", 2, 2, "V",
            [](Call& c) -> Value { return c.boolean(1) ? normalCdf(c.number(0)) : normalPdf(c.number(0)); }},
        {"NORMSINV", 1, 1, "V", kNormalSInv},
        {"NORM.S.INV", 1, 1, "V", kNormalSInv},
        {"PHI", 1, 1, "V", [](Call& c) -> Value { return normalPdf(c.number(0)); }},
        {"GAUSS", 1, 1, "V", [](Call& c) -> Value { return std::erf(c.number(0) / std::sqrt(2.0)) / 2; }},
        {"LOGNORMDIST", 3, 3, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), s = c.number(2);
                require(x > 0 && s > 0);
                return normalCdf((std::log(x) - c.number(1)) / s);
            }},
        {"LOGNORM.DIST", 4, 4, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), s = c.number(2);
                require(x > 0 && s > 0);
                const double z = (std::log(x) - c.number(1)) / s;
                return c.boolean(3) ? normalCdf(z) : normalPdf(z) / (s * x);
            }},
        {"LOGINV", 3, 3, "V", lognormalInv},
        {"LOGNORM.INV", 3, 3, "V", lognormalInv},
        {"CONFIDENCE", 3, 3, "V", confidenceNormal},
        {"CONFIDENCE.NORM", 3, 3, "V", confidenceNormal},
        {"CONFIDENCE.T", 3, 3, "V",
            [](Call& c) -> Value {
                const double alpha = probability(c.number(0)), s = c.number(1), n = std::floor(c.number(2));
                require(s > 0 && n >= 1);
                if (n == 1) return ErrorCode::Div0;
                return studentUpperInverse(alpha / 2, n - 1) * s / std::sqrt(n);
            }},

        {"BINOMDIST", 4, 4, "V", binomial},
        {"BINOM.DIST", 4, 4, "V", binomial},
        {"BINOM.DIST.RANGE", 3, 4, "V",
            [](Call& c) -> Value {
                const double n = std::floor(c.number(0)), p = c.number(1), low = std::floor(c.number(2)),
                             high = std::floor(c.number(3, low));
                require(n >= 0 && n < kMaxCount && p >= 0 && p <= 1 && low >= 0 && low <= high && high <= n);
                if (high - low > 1000) return binomialCdf(high, n, p) - (low > 0 ? binomialCdf(low - 1, n, p) : 0);
                double total = 0;
                for (double k = low; k <= high; ++k) total += binomialPmf(k, n, p);
                return total;
            }},
        {"CRITBINOM", 3, 3, "V", binomialInverse},
        {"BINOM.INV", 3, 3, "V", binomialInverse},
        {"NEGBINOMDIST", 3, 3, "V",
            [](Call& c) -> Value {
                const double f = std::floor(c.number(0)), s = std::floor(c.number(1)), p = c.number(2);
                require(f >= 0 && s >= 1 && p > 0 && p < 1);
                return negativeBinomialPmf(f, s, p);
            }},
        {"NEGBINOM.DIST", 4, 4, "V",
            [](Call& c) -> Value {
                const double f = std::floor(c.number(0)), s = std::floor(c.number(1)), p = c.number(2);
                require(f >= 0 && s >= 1 && p > 0 && p < 1);
                return c.boolean(3) ? betaRegularized(p, s, f + 1) : negativeBinomialPmf(f, s, p);
            }},
        {"HYPGEOMDIST", 4, 4, "V", hypergeometric},
        {"HYPGEOM.DIST", 5, 5, "V", hypergeometric},
        {"POISSON", 3, 3, "V", poisson},
        {"POISSON.DIST", 3, 3, "V", poisson},

        {"EXPONDIST", 3, 3, "V", exponential},
        {"EXPON.DIST", 3, 3, "V", exponential},
        {"WEIBULL", 4, 4, "V", weibull},
        {"WEIBULL.DIST", 4, 4, "V", weibull},
        {"GAMMA", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                if (x <= 0 && x == std::floor(x)) return ErrorCode::Num;
                return std::tgamma(x);
            }},
        {"GAMMALN", 1, 1, "V", kLogGamma},
        {"GAMMALN.PRECISE", 1, 1, "V", kLogGamma},
        {"GAMMADIST", 4, 4, "V", gammaDistribution},
        {"GAMMA.DIST", 4, 4, "V", gammaDistribution},
        {"GAMMAINV", 3, 3, "V", gammaInv},
        {"GAMMA.INV", 3, 3, "V", gammaInv},
        {"BETADIST", 3, 5, "V", [](Call& c) -> Value { return betaDistribution(c, true, 3); }},
        {"BETA.DIST", 4, 6, "V", [](Call& c) -> Value { return betaDistribution(c, c.boolean(3), 4); }},
        {"BETAINV", 3, 5, "V", betaInv},
        {"BETA.INV", 3, 5, "V", betaInv},

        {"CHIDIST", 2, 2, "V", chiUpper},
        {"CHISQ.DIST.RT", 2, 2, "V", chiUpper},
        {"CHISQ.DIST", 3, 3, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), df = degrees(c.number(1));
                require(x >= 0);
                return c.boolean(2) ? gammaP(df / 2, x / 2) : gammaDensity(x, df / 2, 2);
            }},
        {"CHIINV", 2, 2, "V", chiUpperInv},
        {"CHISQ.INV.RT", 2, 2, "V", chiUpperInv},
        {"CHISQ.INV", 2, 2, "V",
            [](Call& c) -> Value {
                const double p = c.number(0), df = degrees(c.number(1));
                require(p >= 0 && p < 1);
                return p == 0 ? 0 : gammaInverse(p, df / 2, 2);
            }},

        {"FDIST", 3, 3, "V", fUpperTail},
        {"F.DIST.RT", 3, 3, "V", fUpperTail},
        {"F.DIST", 4, 4, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), d1 = degrees(c.number(1)), d2 = degrees(c.number(2));
                require(x >= 0);
                if (c.boolean(3)) return x == 0 ? 0 : betaRegularized(d1 * x / (d1 * x + d2), d1 / 2, d2 / 2);
                if (x == 0) return d1 < 2 ? Value(ErrorCode::Num) : Value(d1 == 2 ? 1 : 0);
                return std::exp(std::lgamma((d1 + d2) / 2) - std::lgamma(d1 / 2) - std::lgamma(d2 / 2) +
                    d1 / 2 * std::log(d1 / d2) + (d1 / 2 - 1) * std::log(x) - (d1 + d2) / 2 * std::log1p(d1 * x / d2));
            }},
        {"FINV", 3, 3, "V", fUpperInv},
        {"F.INV.RT", 3, 3, "V", fUpperInv},
        {"F.INV", 3, 3, "V",
            [](Call& c) -> Value {
                const double p = c.number(0), d1 = degrees(c.number(1)), d2 = degrees(c.number(2));
                require(p >= 0 && p < 1);
                // The lower tail of the F distribution is the inverse of the upper tail with the degrees of
                // freedom swapped.
                return p == 0 ? 0 : 1 / fUpperInverse(p, d2, d1);
            }},

        {"TDIST", 3, 3, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), df = degrees(c.number(1));
                const int tails = c.integer(2);
                require(x >= 0 && (tails == 1 || tails == 2));
                return tails * studentUpper(x, df);
            }},
        {"T.DIST", 3, 3, "V",
            [](Call& c) -> Value {
                const double x = c.number(0), df = degrees(c.number(1));
                if (c.boolean(2)) return studentCdf(x, df);
                return std::exp(
                           std::lgamma((df + 1) / 2) - std::lgamma(df / 2) - (df + 1) / 2 * std::log1p(x * x / df)) /
                    std::sqrt(df * kPi);
            }},
        {"T.DIST.RT", 2, 2, "V", [](Call& c) -> Value { return studentUpper(c.number(0), degrees(c.number(1))); }},
        {"T.DIST.2T", 2, 2, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                require(x >= 0);
                return 2 * studentUpper(x, degrees(c.number(1)));
            }},
        {"TINV", 2, 2, "V", studentTwoTailInv},
        {"T.INV.2T", 2, 2, "V", studentTwoTailInv},
        {"T.INV", 2, 2, "V",
            [](Call& c) -> Value { return -studentUpperInverse(probability(c.number(0)), degrees(c.number(1))); }},

        {"FISHER", 1, 1, "V",
            [](Call& c) -> Value {
                const double x = c.number(0);
                require(x > -1 && x < 1);
                return std::atanh(x);
            }},
        {"FISHERINV", 1, 1, "V", [](Call& c) -> Value { return std::tanh(c.number(0)); }},
        {"PERMUT", 2, 2, "V",
            [](Call& c) -> Value {
                const double n = std::floor(c.number(0)), k = std::floor(c.number(1));
                require(n > 0 && k >= 0 && k <= n && k < 1e6);
                double r = 1;
                for (double i = 0; i < k && std::isfinite(r); ++i) r *= n - i;
                return r;
            }},
        {"PERMUTATIONA", 2, 2, "V",
            [](Call& c) -> Value {
                const double n = std::floor(c.number(0)), k = std::floor(c.number(1));
                require(n >= 0 && k >= 0);
                return std::pow(n, k);
            }},
    };
}

}  // namespace sharpexcel::calc
