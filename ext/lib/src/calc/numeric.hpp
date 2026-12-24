// Numerical methods shared by the functions. They report Excel errors with FormulaError.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace sharpexcel::calc::numeric {

inline constexpr double kPi = 3.14159265358979323846;

/// Rounds to 15 significant digits; 3*0.1 = 0.30000000000000004 → 0.3
double tidy(double v);
/// Floor/ceiling that ignores the rounding residue of a division: 0.3/0.1 → 3
double stableFloor(double q);
double stableCeil(double q);
/// Rounds to places digits, towards zero (up=false) or away from zero (up=true).
double cutDecimal(double v, int places, bool up);

double factorial(double n);
double combinations(double n, double k);
/// ln(n!) — for large n
double logFactorial(double n);

// Probability distributions
double normalPdf(double z) noexcept;
double normalCdf(double z) noexcept;
double normalInverse(double p);
double gammaP(double a, double x);  ///< regularized lower incomplete gamma
double gammaQ(double a, double x);
double betaRegularized(double x, double a, double b);
double studentCdf(double t, double df);
double studentUpper(double t, double df);  ///< P(T > t)
double fUpper(double f, double d1, double d2);
/// Solves f(x) = target for a monotonic f; [low, high] is widened if necessary.
double invert(const std::function<double(double)>& f, double target, double low, double high, bool increasing);

// Descriptive statistics
double sum(const std::vector<double>& v) noexcept;  ///< Kahan summation
double mean(const std::vector<double>& v);
double sumOfSquaredDeviations(const std::vector<double>& v);
double percentileInclusive(std::vector<double> v, double k);
double percentileExclusive(std::vector<double> v, double k);

/// f(x) = 0 by Newton + bisection. #NUM! if not found
double solve(const std::function<double(double)>& f, double guess, double lowest);

/// Least squares: y ≈ X·b (row-major, n×k). The constant term, if requested, is appended at the end.
struct Regression {
    std::vector<double> coefficients;   ///< x1..xk, constant
    std::vector<double> standardErrors;
    double rSquared = 0;
    double standardError = 0;
    double fStatistic = 0;
    double degreesOfFreedom = 0;
    double regressionSum = 0;
    double residualSum = 0;
};
Regression regress(const std::vector<double>& y, const std::vector<double>& x, std::size_t k, bool constant);

/// Inverts the matrix (row-major n×n); false if it is singular.
bool invertMatrix(std::vector<double>& m, std::size_t n);
double determinant(std::vector<double> m, std::size_t n);

double besselJ(int n, double x);
double besselY(int n, double x);
double besselI(int n, double x);
double besselK(int n, double x);

// Date calculations (serial numbers of the 1900 calendar). #NUM! outside Excel's date range: without the check,
// a date such as 1E+300 would make calculations that count the years one by one run forever.
/// Drops the time of the day; #NUM! outside 0 – 9999-12-31
double requireDay(double serial);
/// 30/360 day count: the US (NASD) rule if europeanMethod = false
double days360(double start, double end, bool europeanMethod);
/// basis: 0 US 30/360, 1 actual/actual, 2 actual/360, 3 actual/365, 4 European 30/360
double yearFraction(double start, double end, int basis);
double addMonths(double serial, double months, bool endOfMonth);

}  // namespace sharpexcel::calc::numeric
