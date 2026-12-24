// Financial functions: annuities, cash flows, depreciation, bonds and discounted securities.
#include <algorithm>
#include <cmath>

#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/guard.hpp"

namespace sharpexcel::calc {

using namespace numeric;

namespace {

/// Upper limit for functions calculated period by period; Excel gives no result at this size either.
constexpr double kMaxPeriods = 1e6;

void require(bool ok) {
    if (!ok) fail(ErrorCode::Num);
}

// --- Annuities ----------------------------------------------------------------------
// Common equation: pv·q^n + pmt·(1 + r·type)·(q^n − 1)/r + fv = 0,  q = 1 + r

double growth(double rate, double n) { return std::pow(1 + rate, n); }
/// (q^n − 1)/r; precise for small rates too.
double annuity(double rate, double n) { return rate == 0 ? n : std::expm1(n * std::log1p(rate)) / rate; }

double futureValue(double rate, double n, double pmt, double pv, double type) {
    return -(pv * growth(rate, n) + pmt * (1 + rate * type) * annuity(rate, n));
}
double presentValue(double rate, double n, double pmt, double fv, double type) {
    return -(fv + pmt * (1 + rate * type) * annuity(rate, n)) / growth(rate, n);
}
double payment(double rate, double n, double pv, double fv, double type) {
    require(n != 0);
    return -(pv * growth(rate, n) + fv) / ((1 + rate * type) * annuity(rate, n));
}
/// interest of one period of a loan repaid with pmt
double interestAt(double rate, double period, double pmt, double pv, double type) {
    if (type != 0 && period == 1) return 0;
    const double interest = futureValue(rate, period - 1, pmt, pv, type) * rate;
    return type != 0 ? interest / (1 + rate) : interest;
}
double interestPart(double rate, double period, double n, double pv, double fv, double type) {
    return interestAt(rate, period, payment(rate, n, pv, fv, type), pv, type);
}

double paymentType(const Call& c, std::size_t i) { return c.number(i, 0) != 0 ? 1 : 0; }

struct LoanPeriod {
    double rate, period, n, pv, fv, type;
};
LoanPeriod loanPeriod(const Call& c) {
    LoanPeriod p{c.number(0), c.number(1), c.number(2), c.number(3), c.number(4, 0), paymentType(c, 5)};
    require(p.period >= 1 && p.period < p.n + 1);
    return p;
}

double cumulative(const Call& c, bool interest) {
    const double rate = c.number(0), n = c.number(1), pv = c.number(2), type = paymentType(c, 5);
    const double first = std::ceil(c.number(3)), last = std::floor(c.number(4));
    require(rate > 0 && n > 0 && pv > 0 && first >= 1 && last >= first && last <= n && last - first < kMaxPeriods);
    const double pmt = payment(rate, n, pv, 0, type);
    const int count =
        static_cast<int>(last - first) + 1;  // beyond 1E+300, k + 1 == k: the counter has to be an integer
    detail::Poll poll;
    double total = 0;
    for (int k = 0; k < count; ++k) {
        poll(8);
        const double i = interestAt(rate, first + k, pmt, pv, type);
        total += interest ? i : pmt - i;
    }
    return total;
}

// --- Cash flows -------------------------------------------------------------------------

double netPresentValue(double rate, const std::vector<double>& flows, double firstPeriod) {
    double total = 0, discount = std::pow(1 + rate, firstPeriod);
    for (double v : flows) {
        total += v / discount;
        discount *= 1 + rate;
    }
    return total;
}

void requireMixedSigns(const std::vector<double>& v) {
    const bool positive = std::any_of(v.begin(), v.end(), [](double x) { return x > 0; });
    const bool negative = std::any_of(v.begin(), v.end(), [](double x) { return x < 0; });
    require(positive && negative);
}

struct DatedFlows {
    std::vector<double> amounts, years;
};
DatedFlows datedFlows(const Call& c, std::size_t values, std::size_t dates, bool ordered) {
    // Unlike in the summing functions, text in between is not skipped here; it gives #VALUE!.
    DatedFlows f;
    std::vector<double> days;
    c.forEach(values, [&](const Value& v, bool) { f.amounts.push_back(toNumber(v)); });
    c.forEach(dates, [&](const Value& v, bool) { days.push_back(c.day(v)); });
    require(!days.empty() && days.size() == f.amounts.size());
    for (double d : days) {
        require(!ordered || d >= days[0]);
        f.years.push_back((d - days[0]) / 365);
    }
    return f;
}
double netPresentValue(double rate, const DatedFlows& f) {
    double total = 0;
    for (std::size_t i = 0; i < f.amounts.size(); ++i) total += f.amounts[i] / std::pow(1 + rate, f.years[i]);
    return total;
}

// --- Depreciation --------------------------------------------------------------------------

double decliningBalance(double cost, double salvage, double life, double period, double factor) {
    const double rate = factor / life;
    double before = 0, after = 0;
    if (rate < 1) {
        before = cost * std::pow(1 - rate, period - 1);
        after = cost * std::pow(1 - rate, period);
    } else if (period == 1) {
        before = cost;
    }
    return std::max(0.0, before - std::max(after, salvage));
}

/// Declining balance; switches to the straight-line method as soon as that gives more. Excel aligns the periods
/// to a fractional start: a calculation starting at 3.5 goes [0, 0.5], [0.5, 1.5], [1.5, 2.5]...
double variableDeclining(
    double cost, double salvage, double life, double from, double to, double factor, bool noSwitch) {
    const double rate = std::min(factor / life, 1.0);
    const double fraction = from - std::floor(from);
    detail::Poll poll;
    double value = cost, total = 0, at = 0;
    for (double step = 0; at < to; ++step) {
        poll();
        const double end = std::min(fraction > 0 ? step + fraction : step + 1, to);
        const double straight = (value - salvage) / (life - at);
        const double yearly = noSwitch ? value * rate : std::max(value * rate, straight);
        const double amount = std::max(0.0, std::min(yearly * (end - at), value - salvage));
        value -= amount;
        if (at >= from) total += amount;
        at = end;
    }
    return total;
}

Value amortizationLinear(Call& c) {
    const double cost = c.number(0), salvage = c.number(3), period = std::floor(c.number(4)), rate = c.number(5);
    const int basis = c.integer(6, 0);
    require(cost >= 0 && salvage >= 0 && salvage <= cost && period >= 0 && rate > 0 && basis != 2);
    const double first = cost * rate * yearFraction(c.day(1), c.day(2), basis);
    const double full = cost * rate;
    const double depreciable = cost - salvage;
    if (period == 0) return std::min(first, depreciable);
    const double left = depreciable - first - full * (period - 1);
    return std::max(0.0, std::min(full, left));
}

Value amortizationDegressive(Call& c) {
    double cost = c.number(0);
    const double salvage = c.number(3), period = std::floor(c.number(4));
    double rate = c.number(5);
    const int basis = c.integer(6, 0);
    require(cost > 0 && salvage >= 0 && salvage <= cost && period >= 0 && rate > 0 && basis != 2);
    const double life = 1 / rate;
    require(life >= 3 && !(life > 4 && life < 5));
    rate *= life < 5 ? 1.5 : life <= 6 ? 2 : 2.5;
    double amount = std::round(yearFraction(c.day(1), c.day(2), basis) * rate * cost);
    cost -= amount;
    double rest = cost - salvage;
    for (double k = 0; k < period; ++k) {
        require(k < kMaxPeriods);
        amount = std::round(rate * cost);
        if (amount == 0) return 0;  // the remaining value no longer decreases
        rest -= amount;
        if (rest < 0) return period - k <= 1 ? std::round(cost * 0.5) : 0.0;
        cost -= amount;
    }
    return amount;
}

// --- Coupon bonds ------------------------------------------------------------------------------

struct Coupon {
    double settlement, maturity, previous, next, count;
    int frequency, basis;

    double daysInPeriod() const {
        if (basis == 1) return next - previous;
        return (basis == 3 ? 365.0 : 360.0) / frequency;
    }
    double daysBefore() const {
        return basis == 0 || basis == 4 ? days360(previous, settlement, basis == 4) : settlement - previous;
    }
    double daysAfter() const { return basis == 0 || basis == 4 ? daysInPeriod() - daysBefore() : next - settlement; }
    /// Share of the remaining days in the period. For prices and durations Excel uses the difference E-A, not
    /// the actual number of days.
    double remainingShare() const { return 1 - daysBefore() / daysInPeriod(); }
};

Coupon coupon(const Call& c, std::size_t frequencyAt, std::size_t basisAt) {
    Coupon p{};
    p.settlement = c.day(0);
    p.maturity = c.day(1);
    p.frequency = c.integer(frequencyAt);
    p.basis = c.integer(basisAt, 0);
    require(p.settlement >= 1 && p.settlement < p.maturity && p.basis >= 0 && p.basis <= 4 &&
        (p.frequency == 1 || p.frequency == 2 || p.frequency == 4));
    const DateTime m = Date::fromSerial(p.maturity);
    const bool monthEnd = m.day == Date::daysInMonth(m.year, m.month);
    const int step = 12 / p.frequency;
    // Most periods are found from the months; comparing days is only needed in the last one or two.
    const DateTime s = Date::fromSerial(p.settlement);
    p.count = std::max(0, ((m.year - s.year) * 12 + m.month - s.month) / step - 1);
    p.next = p.count > 0 ? addMonths(p.maturity, -p.count * step, monthEnd) : p.maturity;
    while (true) {
        ++p.count;
        p.previous = addMonths(p.maturity, -p.count * step, monthEnd);
        if (p.previous <= p.settlement) break;
        p.next = p.previous;
    }
    return p;
}

double bondPrice(const Coupon& p, double rate, double yield, double redemption) {
    const double accrued = p.daysBefore() / p.daysInPeriod(), left = p.remainingShare();
    const double cash = 100 * rate / p.frequency;
    if (p.count == 1) return (redemption + cash) / (1 + left * yield / p.frequency) - cash * accrued;
    const double q = 1 + yield / p.frequency;
    double total = redemption / std::pow(q, p.count - 1 + left);
    for (double k = 0; k < p.count; ++k) total += cash / std::pow(q, k + left);
    return total - cash * accrued;
}

double macaulayDuration(const Coupon& p, double rate, double yield) {
    const double q = 1 + yield / p.frequency, cash = 100 * rate / p.frequency;
    const double offset = p.remainingShare();
    double weighted = 0, total = 0;
    for (double k = 0; k < p.count; ++k) {
        const double t = k + offset;
        const double value = (cash + (k + 1 == p.count ? 100 : 0)) / std::pow(q, t);
        weighted += t * value;
        total += value;
    }
    return weighted / total / p.frequency;
}

/// Discounted security: time left to maturity (years)
double term(const Call& c, std::size_t basisAt) {
    const double settlement = c.day(0), maturity = c.day(1);
    require(settlement < maturity);
    return yearFraction(settlement, maturity, c.integer(basisAt, 0));
}

double billDays(const Call& c) {
    const double days = c.day(1) - c.day(0);
    require(days > 0 && days <= 366 && c.number(2) > 0);
    return days;
}

}  // namespace

std::vector<FunctionInfo> financialFunctions() {
    return {
        {"PV", 3, 5, "V",
            [](Call& c) -> Value {
                return presentValue(c.number(0), c.number(1), c.number(2), c.number(3, 0), paymentType(c, 4));
            }},
        {"FV", 3, 5, "V",
            [](Call& c) -> Value {
                return futureValue(c.number(0), c.number(1), c.number(2), c.number(3, 0), paymentType(c, 4));
            }},
        {"PMT", 3, 5, "V",
            [](Call& c) -> Value {
                return payment(c.number(0), c.number(1), c.number(2), c.number(3, 0), paymentType(c, 4));
            }},
        {"NPER", 3, 5, "V",
            [](Call& c) -> Value {
                const double r = c.number(0), pmt = c.number(1), pv = c.number(2), fv = c.number(3, 0),
                             type = paymentType(c, 4);
                if (r == 0) return pmt == 0 ? Value(ErrorCode::Num) : Value(-(pv + fv) / pmt);
                const double k = pmt * (1 + r * type) / r;
                return std::log((k - fv) / (k + pv)) / std::log1p(r);
            }},
        {"RATE", 3, 6, "V",
            [](Call& c) -> Value {
                const double n = c.number(0), pmt = c.number(1), pv = c.number(2), fv = c.number(3, 0),
                             type = paymentType(c, 4);
                require(n > 0);
                return solve([&](double r) { return pv * growth(r, n) + pmt * (1 + r * type) * annuity(r, n) + fv; },
                    c.number(5, 0.1), -1);
            }},
        {"IPMT", 4, 6, "V",
            [](Call& c) -> Value {
                const LoanPeriod p = loanPeriod(c);
                return interestPart(p.rate, p.period, p.n, p.pv, p.fv, p.type);
            }},
        {"PPMT", 4, 6, "V",
            [](Call& c) -> Value {
                const LoanPeriod p = loanPeriod(c);
                return payment(p.rate, p.n, p.pv, p.fv, p.type) -
                    interestPart(p.rate, p.period, p.n, p.pv, p.fv, p.type);
            }},
        {"ISPMT", 4, 4, "V",
            [](Call& c) -> Value { return c.number(3) * c.number(0) * (c.number(1) / c.number(2) - 1); }},
        {"CUMIPMT", 6, 6, "V", [](Call& c) -> Value { return cumulative(c, true); }},
        {"CUMPRINC", 6, 6, "V", [](Call& c) -> Value { return cumulative(c, false); }},
        {"EFFECT", 2, 2, "V",
            [](Call& c) -> Value {
                const double rate = c.number(0), n = std::trunc(c.number(1));
                require(rate > 0 && n >= 1);
                return std::pow(1 + rate / n, n) - 1;
            }},
        {"NOMINAL", 2, 2, "V",
            [](Call& c) -> Value {
                const double rate = c.number(0), n = std::trunc(c.number(1));
                require(rate > 0 && n >= 1);
                return n * (std::pow(1 + rate, 1 / n) - 1);
            }},
        {"PDURATION", 3, 3, "V",
            [](Call& c) -> Value {
                const double r = c.number(0), pv = c.number(1), fv = c.number(2);
                require(r > 0 && pv > 0 && fv > 0);
                return (std::log(fv) - std::log(pv)) / std::log1p(r);
            }},
        {"RRI", 3, 3, "V",
            [](Call& c) -> Value {
                const double n = c.number(0), pv = c.number(1), fv = c.number(2);
                require(n > 0 && pv != 0);
                return std::pow(fv / pv, 1 / n) - 1;
            }},
        {"FVSCHEDULE", 2, 2, "VR",
            [](Call& c) -> Value {
                double v = c.number(0);
                c.forEach(1, [&](const Value& r, bool) { v *= 1 + toNumber(r); });
                return v;
            }},

        {"NPV", 2, -1, "VR",
            [](Call& c) -> Value {
                const double rate = c.number(0);
                return rate == -1 ? Value(ErrorCode::Div0) : Value(netPresentValue(rate, c.numbers(1), 1));
            }},
        {"IRR", 1, 2, "RV",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers(0, 1);
                requireMixedSigns(v);
                return solve([&](double r) { return netPresentValue(r, v, 0); }, c.number(1, 0.1), -1);
            }},
        {"MIRR", 3, 3, "RVV",
            [](Call& c) -> Value {
                const std::vector<double> v = c.numbers(0, 1);
                const double finance = 1 + c.number(1), reinvest = 1 + c.number(2);
                const auto n = static_cast<double>(v.size());
                double paid = 0, earned = 0;
                for (std::size_t i = 0; i < v.size(); ++i) {
                    const auto k = static_cast<double>(i);
                    if (v[i] < 0) paid += v[i] / std::pow(finance, k);
                    else earned += v[i] * std::pow(reinvest, n - 1 - k);
                }
                if (paid == 0 || earned == 0 || n < 2) return ErrorCode::Div0;
                return std::pow(-earned / paid, 1 / (n - 1)) - 1;
            }},
        {"XNPV", 3, 3, "VRR",
            [](Call& c) -> Value {
                const double rate = c.number(0);
                require(rate > -1);
                return netPresentValue(rate, datedFlows(c, 1, 2, true));
            }},
        {"XIRR", 2, 3, "RRV",
            [](Call& c) -> Value {
                const DatedFlows f = datedFlows(c, 0, 1, false);  // here Excel accepts dates before the first one too
                requireMixedSigns(f.amounts);
                return solve([&](double r) { return netPresentValue(r, f); }, c.number(2, 0.1), -1);
            }},

        {"SLN", 3, 3, "V",
            [](Call& c) -> Value {
                const double life = c.number(2);
                return life == 0 ? Value(ErrorCode::Div0) : Value((c.number(0) - c.number(1)) / life);
            }},
        {"SYD", 4, 4, "V",
            [](Call& c) -> Value {
                const double life = c.number(2), period = c.number(3);
                require(life > 0 && period >= 1 && period <= life);
                return (c.number(0) - c.number(1)) * (life - period + 1) * 2 / (life * (life + 1));
            }},
        {"DB", 4, 5, "V",
            [](Call& c) -> Value {
                const double cost = c.number(0), salvage = c.number(1), life = c.number(2),
                             period = std::floor(c.number(3));
                const double months = std::floor(c.number(4, 12));
                require(cost >= 0 && salvage >= 0 && life > 0 && period >= 1 && months >= 1 && months <= 12 &&
                    period <= life + (months < 12 ? 1 : 0) && period < kMaxPeriods);
                if (cost == 0) return 0;
                const double rate = std::round((1 - std::pow(salvage / cost, 1 / life)) * 1000) / 1000;
                double total = cost * rate * months / 12, amount = total;
                for (double k = 2; k <= period; ++k) {
                    amount = (cost - total) * rate * (k > life ? (12 - months) / 12 : 1);
                    total += amount;
                }
                return amount;
            }},
        {"DDB", 4, 5, "V",
            [](Call& c) -> Value {
                const double cost = c.number(0), salvage = c.number(1), life = c.number(2), period = c.number(3),
                             factor = c.number(4, 2);
                require(cost >= 0 && salvage >= 0 && life > 0 && period > 0 && period <= life && factor > 0);
                return decliningBalance(cost, salvage, life, period, factor);
            }},
        {"VDB", 5, 7, "V",
            [](Call& c) -> Value {
                const double cost = c.number(0), salvage = c.number(1), life = c.number(2), from = c.number(3),
                             to = c.number(4);
                const double factor = c.number(5, 2);
                const bool noSwitch = c.boolean(6, false);
                require(cost >= 0 && salvage >= 0 && life > 0 && from >= 0 && to >= from && to <= life && factor >= 0 &&
                    to <= kMaxPeriods);
                return variableDeclining(cost, salvage, life, from, to, factor, noSwitch);
            }},
        {"AMORLINC", 6, 7, "V", amortizationLinear},
        {"AMORDEGRC", 6, 7, "V", amortizationDegressive},

        {"DOLLARDE", 2, 2, "V",
            [](Call& c) -> Value {
                const double v = c.number(0), f = std::trunc(c.number(1));
                require(f >= 0);
                if (f < 1) return ErrorCode::Div0;
                const double whole = std::trunc(v);
                return tidy(whole + (v - whole) * std::pow(10.0, std::ceil(std::log10(f))) / f);
            }},
        {"DOLLARFR", 2, 2, "V",
            [](Call& c) -> Value {
                const double v = c.number(0), f = std::trunc(c.number(1));
                require(f >= 0);
                if (f < 1) return ErrorCode::Div0;
                const double whole = std::trunc(v);
                return tidy(whole + (v - whole) * f / std::pow(10.0, std::ceil(std::log10(f))));
            }},

        // --- Discounted securities ---
        {"DISC", 4, 5, "V",
            [](Call& c) -> Value {
                const double price = c.number(2), redemption = c.number(3);
                require(price > 0 && redemption > 0);
                return (redemption - price) / redemption / term(c, 4);
            }},
        {"INTRATE", 4, 5, "V",
            [](Call& c) -> Value {
                const double investment = c.number(2), redemption = c.number(3);
                require(investment > 0 && redemption > 0);
                return (redemption - investment) / investment / term(c, 4);
            }},
        {"RECEIVED", 4, 5, "V",
            [](Call& c) -> Value {
                const double investment = c.number(2), discount = c.number(3);
                require(investment > 0 && discount > 0);
                return investment / (1 - discount * term(c, 4));
            }},
        {"PRICEDISC", 4, 5, "V",
            [](Call& c) -> Value {
                const double discount = c.number(2), redemption = c.number(3);
                require(discount > 0 && redemption > 0);
                return redemption * (1 - discount * term(c, 4));
            }},
        {"YIELDDISC", 4, 5, "V",
            [](Call& c) -> Value {
                const double price = c.number(2), redemption = c.number(3);
                require(price > 0 && redemption > 0);
                return (redemption - price) / price / term(c, 4);
            }},
        {"PRICEMAT", 5, 6, "V",
            [](Call& c) -> Value {
                const double issue = c.day(2), rate = c.number(3), yield = c.number(4);
                const int basis = c.integer(5, 0);
                require(rate >= 0 && yield >= 0);
                const double accrued = yearFraction(issue, c.day(0), basis) * rate;
                const double whole = yearFraction(issue, c.day(1), basis) * rate;
                return ((1 + whole) / (1 + term(c, 5) * yield) - accrued) * 100;
            }},
        {"YIELDMAT", 5, 6, "V",
            [](Call& c) -> Value {
                const double issue = c.day(2), rate = c.number(3), price = c.number(4);
                const int basis = c.integer(5, 0);
                require(rate >= 0 && price > 0);
                const double accrued = yearFraction(issue, c.day(0), basis) * rate;
                const double whole = yearFraction(issue, c.day(1), basis) * rate;
                return ((1 + whole) / (price / 100 + accrued) - 1) / term(c, 5);
            }},
        {"ACCRINT", 6, 8, "V",
            [](Call& c) -> Value {
                const double issue = c.day(0), settlement = c.day(2), rate = c.number(3);
                const double par = c.number(4, 1000);
                require(rate > 0 && par > 0 && issue < settlement);
                return par * rate * yearFraction(issue, settlement, c.integer(6, 0));
            }},
        {"ACCRINTM", 3, 5, "V",
            [](Call& c) -> Value {
                const double issue = c.day(0), settlement = c.day(1), rate = c.number(2);
                const double par = c.number(3, 1000);
                require(rate > 0 && par > 0 && issue < settlement);
                return par * rate * yearFraction(issue, settlement, c.integer(4, 0));
            }},
        {"TBILLPRICE", 3, 3, "V", [](Call& c) -> Value { return 100 * (1 - c.number(2) * billDays(c) / 360); }},
        {"TBILLYIELD", 3, 3, "V",
            [](Call& c) -> Value {
                const double days = billDays(c), price = c.number(2);
                return (100 - price) / price * 360 / days;
            }},
        {"TBILLEQ", 3, 3, "V",
            [](Call& c) -> Value {
                const double days = billDays(c), discount = c.number(2);
                if (days <= 182) return 365 * discount / (360 - discount * days);
                const double price = 1 - discount * days / 360;
                const double t = days / (days == 366 ? 366 : 365);
                return 2 * (std::sqrt(t * t - (2 * t - 1) * (1 - 1 / price)) - t) / (2 * t - 1);
            }},

        // --- Coupon bonds --------
        {"COUPPCD", 3, 4, "V", [](Call& c) -> Value { return c.fromDay(coupon(c, 2, 3).previous); }},
        {"COUPNCD", 3, 4, "V", [](Call& c) -> Value { return c.fromDay(coupon(c, 2, 3).next); }},
        {"COUPNUM", 3, 4, "V", [](Call& c) -> Value { return coupon(c, 2, 3).count; }},
        {"COUPDAYS", 3, 4, "V", [](Call& c) -> Value { return coupon(c, 2, 3).daysInPeriod(); }},
        {"COUPDAYBS", 3, 4, "V", [](Call& c) -> Value { return coupon(c, 2, 3).daysBefore(); }},
        {"COUPDAYSNC", 3, 4, "V", [](Call& c) -> Value { return coupon(c, 2, 3).daysAfter(); }},
        {"PRICE", 6, 7, "V",
            [](Call& c) -> Value {
                const double rate = c.number(2), yield = c.number(3), redemption = c.number(4);
                require(rate >= 0 && yield >= 0 && redemption > 0);
                return bondPrice(coupon(c, 5, 6), rate, yield, redemption);
            }},
        {"YIELD", 6, 7, "V",
            [](Call& c) -> Value {
                const double rate = c.number(2), price = c.number(3), redemption = c.number(4);
                require(rate >= 0 && price > 0 && redemption > 0);
                const Coupon p = coupon(c, 5, 6);
                return solve([&](double y) { return bondPrice(p, rate, y, redemption) - price; },
                    rate > 0 ? rate : 0.05, -p.frequency);
            }},
        {"DURATION", 5, 6, "V",
            [](Call& c) -> Value {
                const double rate = c.number(2), yield = c.number(3);
                require(rate >= 0 && yield >= 0);
                return macaulayDuration(coupon(c, 4, 5), rate, yield);
            }},
        {"MDURATION", 5, 6, "V",
            [](Call& c) -> Value {
                const double rate = c.number(2), yield = c.number(3);
                require(rate >= 0 && yield >= 0);
                const Coupon p = coupon(c, 4, 5);
                return macaulayDuration(p, rate, yield) / (1 + yield / p.frequency);
            }},
    };
}

}  // namespace sharpexcel::calc
