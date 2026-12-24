// Date and time functions.
#include <algorithm>
#include <cmath>
#include <set>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

using namespace numeric;

namespace {

bool is1904(const Call& c) { return c.context.engine.workbook().isDate1904(); }

double serialOf(const Call& c, std::size_t i) {
    const double v = c.number(i);
    if (v < 0 || v >= 2958466) fail(ErrorCode::Num);
    return v;
}

DateTime dateOf(const Call& c, std::size_t i) { return Date::fromSerial(serialOf(c, i), is1904(c)); }

/// Time functions round to the nearest second.
DateTime timeOf(const Call& c, std::size_t i) {
    const double v = serialOf(c, i);
    return Date::fromSerial(std::round(v * 86400) / 86400, is1904(c));
}

/// Weekend days: index 0 = Monday
std::vector<bool> weekendMask(const Call& c, std::size_t i) {
    std::vector<bool> mask(7);
    if (!c.has(i)) {
        mask[5] = mask[6] = true;
        return mask;
    }
    const Value v = c.scalar(i);
    if (v.isString()) {
        const std::string& s = v.string();
        if (s.size() != 7 || s.find_first_not_of("01") != std::string::npos || s == "1111111") fail(ErrorCode::Value);
        for (std::size_t k = 0; k < 7; ++k) mask[k] = s[k] == '1';
        return mask;
    }
    const int code = c.integer(i);
    if (code >= 1 && code <= 7) {
        // 1: Sat-Sun, 2: Sun-Mon, 3: Mon-Tue ...
        mask[static_cast<std::size_t>((code + 4) % 7)] = mask[static_cast<std::size_t>((code + 5) % 7)] = true;
    } else if (code >= 11 && code <= 17) {
        mask[static_cast<std::size_t>((code - 11 + 6) % 7)] = true;
    } else {
        fail(ErrorCode::Num);
    }
    return mask;
}

/// "12/2008" (month/year), "5/13" (13 May of this year) and "10/32" (October 1932)
Value shortDate(std::string_view input, bool dayFirst, bool date1904) {
    const std::string_view s = text::trim(input);
    const std::size_t at = s.find_first_of("/-");
    if (at == std::string_view::npos || at < 1 || at > 2) return ErrorCode::Value;
    const auto a = text::parseInteger(s.substr(0, at)), b = text::parseInteger(s.substr(at + 1));
    const std::size_t digits = s.size() - at - 1;
    if (!a || !b || *a < 1 || *b < 0 || (digits != 1 && digits != 2 && digits != 4)) return ErrorCode::Value;
    auto day = static_cast<int>(dayFirst ? *a : *b), month = static_cast<int>(dayFirst ? *b : *a);
    int year = Date::fromSerial(Date::now()).year;
    if (month > 12 && day <= 12) std::swap(day, month);
    if (digits == 4 || month < 1 || month > 12 || day < 1 || day > Date::daysInMonth(year, month)) {
        month = static_cast<int>(*a);
        year = static_cast<int>(digits == 4 ? *b : *b < 30 ? 2000 + *b : 1900 + *b);
        day = 1;
    }
    if (month > 12 || year < (date1904 ? 1904 : 1900) || year > 9999) return ErrorCode::Value;
    return Date::toSerial(year, month, day, 0, 0, 0, date1904);
}

std::set<double> holidays(const Call& c, std::size_t i) {
    std::set<double> days;
    if (!c.has(i)) return days;
    c.forEach(i, [&](const Value& v, bool) {
        if (v.isError()) fail(v.error());
        days.insert(c.day(v));
    });
    return days;
}

bool isWeekend(double day, const std::vector<bool>& mask) {
    return mask[static_cast<std::size_t>((Date::weekday(day) + 5) % 7)];
}

Value networkDays(Call& c, const std::vector<bool>& mask, std::size_t holidayArgument) {
    double from = c.day(0), to = c.day(1);
    const double sign = from <= to ? 1 : -1;
    if (from > to) std::swap(from, to);
    const auto workingDays = static_cast<double>(std::count(mask.begin(), mask.end(), false));
    const double weeks = std::floor((to - from + 1) / 7);
    double total = weeks * workingDays;
    for (double d = from + weeks * 7; d <= to; ++d) total += isWeekend(d, mask) ? 0 : 1;
    for (double d : holidays(c, holidayArgument)) {
        if (d >= from && d <= to && !isWeekend(d, mask)) --total;
    }
    return sign * total;
}

Value workDay(Call& c, const std::vector<bool>& mask, std::size_t holidayArgument) {
    double day = c.day(0), remaining = c.integer(1);
    const int step = remaining < 0 ? -1 : 1;
    const std::set<double> free = holidays(c, holidayArgument);
    remaining = std::fabs(remaining);
    // Whole weeks are skipped in one step; holidays within the skipped range are added to the remaining days.
    const auto workingDays = static_cast<double>(std::count(mask.begin(), mask.end(), false));
    while (remaining > workingDays) {
        const double weeks = std::floor((remaining - 1) / workingDays);
        const double next = day + step * 7 * weeks;
        if (next < 0 || next > 2958465) return ErrorCode::Num;
        remaining -= weeks * workingDays;
        const auto last = step > 0 ? free.upper_bound(next) : free.lower_bound(day);
        for (auto it = step > 0 ? free.upper_bound(day) : free.lower_bound(next); it != last; ++it)
            remaining += isWeekend(*it, mask) ? 0 : 1;
        day = next;
    }
    while (remaining > 0) {
        day += step;
        if (day < 0 || day > 2958465) return ErrorCode::Num;
        if (!isWeekend(day, mask) && !free.count(day)) --remaining;
    }
    return c.fromDay(day);
}

double isoWeek(double serial) {
    // An ISO week belongs to the year its Thursday falls in.
    const double day = std::floor(serial);
    const int fromMonday = (Date::weekday(day) + 5) % 7;
    const double thursday = day - fromMonday + 3;
    const int year = Date::fromSerial(thursday).year;
    return std::floor((thursday - Date::toSerial(year, 1, 1)) / 7) + 1;
}

Value dateDifference(Call& c) {
    const double from = c.day(0), to = c.day(1);
    if (from > to) return ErrorCode::Num;
    const DateTime a = Date::fromSerial(from), b = Date::fromSerial(to);
    std::string unit = c.text(2);
    std::transform(unit.begin(), unit.end(), unit.begin(),
        [](char ch) { return static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch); });
    int months = (b.year - a.year) * 12 + b.month - a.month;
    if (b.day < a.day) --months;
    if (unit == "d") return to - from;
    if (unit == "m") return months;
    if (unit == "y") return months / 12;
    if (unit == "ym") return months % 12;
    if (unit == "md") {
        if (b.day >= a.day) return b.day - a.day;
        const int previous = b.month == 1 ? 12 : b.month - 1;
        return Date::daysInMonth(b.month == 1 ? b.year - 1 : b.year, previous) - a.day + b.day;
    }
    if (unit == "yd") {
        // The end is moved to the first anniversary after the start. As in Excel, a 29 February in between does
        // not count if neither of the two given years is a leap year.
        const bool passed = b.month > a.month || (b.month == a.month && b.day >= a.day);
        const int year = passed ? a.year : a.year + 1;
        const double days = Date::toSerial(year, b.month, b.day) - from;
        const bool extra =
            Date::isLeapYear(year) && b.month > 2 && !Date::isLeapYear(a.year) && !Date::isLeapYear(b.year);
        return days - (extra ? 1 : 0);
    }
    return ErrorCode::Num;
}

}  // namespace

std::vector<FunctionInfo> dateFunctions() {
    return {
        {"DATE", 3, 3, "V",
            [](Call& c) -> Value {
                int year = c.integer(0);
                if (year >= 0 && year < 1900) year += 1900;
                if (year < 1900 || year > 9999) return ErrorCode::Num;
                const int month = c.integer(1), day = c.integer(2);
                if (std::abs(month) > 120000 || std::abs(day) > 4000000) return ErrorCode::Num;
                const double serial = Date::toSerial(year, month, day, 0, 0, 0, is1904(c));
                return serial < 0 || serial > 2958465 ? Value(ErrorCode::Num) : Value(serial);
            }},
        {"DATEVALUE", 1, 1, "V",
            [](Call& c) -> Value {
                const FormatOptions& options = c.context.engine.workbook().getFormatOptions();
                const std::string s = c.text(0);
                const auto serial = Date::parse(s, options.language != "en", options.date1904, options.language);
                if (serial) return std::floor(*serial);
                return shortDate(s, options.language != "en", is1904(c));
            }},
        {"TIMEVALUE", 1, 1, "V",
            [](Call& c) -> Value {
                const auto serial = Date::parse(c.text(0));
                return serial ? Value(*serial - std::floor(*serial)) : Value(ErrorCode::Value);
            }},
        {"TIME", 3, 3, "V",
            [](Call& c) -> Value {
                const double seconds = c.integer(0) * 3600.0 + c.integer(1) * 60.0 + c.integer(2);
                if (seconds < 0) return ErrorCode::Num;
                return std::fmod(seconds, 86400) / 86400;
            }},
        {"NOW", 0, 0, "", [](Call& c) -> Value { return c.context.engine.now(); }},
        {"TODAY", 0, 0, "", [](Call& c) -> Value { return std::floor(c.context.engine.now()); }},
        {"YEAR", 1, 1, "V", [](Call& c) -> Value { return dateOf(c, 0).year; }},
        {"MONTH", 1, 1, "V", [](Call& c) -> Value { return dateOf(c, 0).month; }},
        {"DAY", 1, 1, "V", [](Call& c) -> Value { return dateOf(c, 0).day; }},
        {"HOUR", 1, 1, "V", [](Call& c) -> Value { return timeOf(c, 0).hour; }},
        {"MINUTE", 1, 1, "V", [](Call& c) -> Value { return timeOf(c, 0).minute; }},
        {"SECOND", 1, 1, "V", [](Call& c) -> Value { return std::round(timeOf(c, 0).second); }},
        {"WEEKDAY", 1, 2, "V",
            [](Call& c) -> Value {
                const int sundayFirst = Date::weekday(serialOf(c, 0), is1904(c));  // 1 = Sunday
                const int type = c.given(1) ? c.integer(1) : 1;
                if (type == 1) return sundayFirst;
                if (type == 2) return (sundayFirst + 5) % 7 + 1;
                if (type == 3) return (sundayFirst + 5) % 7;
                if (type >= 11 && type <= 17) return (sundayFirst + 5 - (type - 11) + 7) % 7 + 1;
                return ErrorCode::Num;
            }},
        {"WEEKNUM", 1, 2, "V",
            [](Call& c) -> Value {
                const double day = c.day(0);
                const int type = c.given(1) ? c.integer(1) : 1;
                if (type == 21) return isoWeek(day);
                int firstDay = 0;  // 0 = Sunday
                if (type == 2 || type == 11) firstDay = 1;
                else if (type >= 12 && type <= 17) firstDay = (type - 10) % 7;
                else if (type != 1) return ErrorCode::Num;
                const double newYear = Date::toSerial(Date::fromSerial(day).year, 1, 1);
                const int lead = (Date::weekday(newYear) - 1 - firstDay + 7) % 7;
                return std::floor((day - newYear + lead) / 7) + 1;
            },
            FunctionInfo::NoBooleans},
        {"ISOWEEKNUM", 1, 1, "V", [](Call& c) -> Value { return isoWeek(c.day(0)); }},
        {"DAYS", 2, 2, "V", [](Call& c) -> Value { return c.day(0) - c.day(1); }},
        {"DAYS360", 2, 3, "V", [](Call& c) -> Value { return days360(c.day(0), c.day(1), c.boolean(2, false)); }},
        {"DATEDIF", 3, 3, "V", dateDifference},
        {"EDATE", 2, 2, "V", [](Call& c) -> Value { return c.fromDay(addMonths(c.day(0), c.number(1), false)); },
            FunctionInfo::NoBooleans},
        {"EOMONTH", 2, 2, "V", [](Call& c) -> Value { return c.fromDay(addMonths(c.day(0), c.number(1), true)); },
            FunctionInfo::NoBooleans},
        {"YEARFRAC", 2, 3, "V", [](Call& c) -> Value { return yearFraction(c.day(0), c.day(1), c.integer(2, 0)); }},
        {"NETWORKDAYS", 2, 3, "VVR", [](Call& c) -> Value { return networkDays(c, weekendMask(c, 99), 2); }},
        {"NETWORKDAYS.INTL", 2, 4, "VVVR", [](Call& c) -> Value { return networkDays(c, weekendMask(c, 2), 3); }},
        {"WORKDAY", 2, 3, "VVR", [](Call& c) -> Value { return workDay(c, weekendMask(c, 99), 2); }},
        {"WORKDAY.INTL", 2, 4, "VVVR", [](Call& c) -> Value { return workDay(c, weekendMask(c, 2), 3); }},
    };
}

}  // namespace sharpexcel::calc
