// AutoFilter: hides the rows that do not match the criteria.
#include <algorithm>
#include <cmath>
#include <optional>

#include "core/input.hpp"
#include "sharpexcel/datetime.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/workbook.hpp"
#include "sharpexcel/worksheet.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

using Op = DataValidation::Operator;

bool holds(const AutoFilter::Condition& condition, const detail::Wildcard& pattern, const CellValue& value,
    const std::string& shown) {
    const auto number = text::parseNumber(condition.value);
    if (number && value.isNumber()) {
        const double v = value.number();
        switch (condition.op) {
            case Op::Equal: return v == *number;
            case Op::NotEqual: return v != *number;
            case Op::Greater: return v > *number;
            case Op::GreaterOrEqual: return v >= *number;
            case Op::Less: return v < *number;
            case Op::LessOrEqual: return v <= *number;
            default: return true;
        }
    }
    if (condition.op == Op::Equal) return pattern.matches(shown);
    if (condition.op == Op::NotEqual) return !pattern.matches(shown);
    if (!value.isString() || number) return false;
    const int order = text::compare(shown, condition.value);
    if (condition.op == Op::Greater) return order > 0;
    if (condition.op == Op::GreaterOrEqual) return order >= 0;
    return condition.op == Op::Less ? order < 0 : order <= 0;
}

/// A criterion that requires looking at the whole column: the interval a number has to fall in, or a
/// month/quarter.
struct NumberTest {
    double low = -HUGE_VAL, high = HUGE_VAL;
    bool lowOpen = false, highOpen = false;
    int month = 0, quarter = 0;
    bool date1904 = false;

    bool operator()(double v) const {
        if (month > 0 || quarter > 0) {
            if (v < 0 || v >= 2958466) return false;
            const int m = Date::fromSerial(v, date1904).month;
            return month > 0 ? m == month : (m + 2) / 3 == quarter;
        }
        return (lowOpen ? v > low : v >= low) && (highOpen ? v < high : v <= high);
    }
};

/// "thisMonth", "lastWeek"... → [start, end). The week starts on Sunday (as in Excel).
std::optional<NumberTest> dateSpan(const std::string& type, bool date1904) {
    const double today = std::floor(Date::now(date1904));
    const DateTime t = Date::fromSerial(today, date1904);
    const auto at = [&](int year, int month, int day) { return Date::toSerial(year, month, day, 0, 0, 0, date1904); };
    const auto span = [](double low, double high) {
        NumberTest test;
        test.low = low;
        test.high = high;
        test.highOpen = true;
        return test;
    };
    const int shift = text::startsWith(type, "last") ? -1 : text::startsWith(type, "next") ? 1 : 0;
    if (type == "today") return span(today, today + 1);
    if (type == "yesterday") return span(today - 1, today);
    if (type == "tomorrow") return span(today + 1, today + 2);
    if (type == "yearToDate") return span(at(t.year, 1, 1), today + 1);
    if (text::endsWith(type, "Week")) {
        const double sunday = today - (Date::weekday(today, date1904) - 1) + 7 * shift;
        return span(sunday, sunday + 7);
    }
    if (text::endsWith(type, "Month")) return span(at(t.year, t.month + shift, 1), at(t.year, t.month + shift + 1, 1));
    if (text::endsWith(type, "Quarter")) {
        const int first = (t.month - 1) / 3 * 3 + 1 + 3 * shift;
        return span(at(t.year, first, 1), at(t.year, first + 3, 1));
    }
    if (text::endsWith(type, "Year")) return span(at(t.year + shift, 1, 1), at(t.year + shift + 1, 1, 1));
    const auto index = type.size() >= 2 ? text::parseInteger(std::string_view(type).substr(1)) : std::nullopt;
    if (!index) return std::nullopt;
    NumberTest test;
    test.date1904 = date1904;
    if (type[0] == 'M' && *index >= 1 && *index <= 12) test.month = static_cast<int>(*index);
    else if (type[0] == 'Q' && *index >= 1 && *index <= 4) test.quarter = static_cast<int>(*index);
    else return std::nullopt;
    return test;
}

NumberTest averageTest(const std::vector<double>& numbers, bool above) {
    double sum = 0;
    for (double v : numbers) sum += v;
    NumberTest test;
    const double average = numbers.empty() ? 0 : sum / static_cast<double>(numbers.size());
    (above ? test.low : test.high) = average;
    (above ? test.lowOpen : test.highOpen) = true;
    return test;
}

NumberTest topTest(std::vector<double> numbers, const AutoFilter::Top& top) {
    NumberTest test;
    if (numbers.empty()) return test;
    const double share =
        top.percent ? static_cast<double>(numbers.size()) * std::clamp(top.count, 0.0, 100.0) / 100 : top.count;
    const auto count = static_cast<std::size_t>(std::clamp(share, 1.0, static_cast<double>(numbers.size())));
    std::sort(numbers.begin(), numbers.end());
    if (top.bottom) test.high = numbers[count - 1];
    else test.low = numbers[numbers.size() - count];
    return test;
}

bool inGroup(const AutoFilter::DateGroup& group, const DateTime& t) {
    return group.year == t.year && (group.month < 0 || group.month == t.month) &&
        (group.day < 0 || group.day == t.day) && (group.hour < 0 || group.hour == t.hour) &&
        (group.minute < 0 || group.minute == t.minute) &&
        (group.second < 0 || group.second == static_cast<int>(t.second));
}

}  // namespace

void Worksheet::applyAutoFilter() {
    if (!autoFilter_) return;
    const CellRange range = autoFilter_->range;
    const std::uint32_t last = std::min(range.last.row, getHighestRow());
    const bool date1904 = workbook_->isDate1904();
    detail::Poll poll;

    // Criteria such as averages and top N have to see the whole column first.
    std::map<std::uint32_t, NumberTest> tests;
    std::map<std::uint32_t, std::vector<detail::Wildcard>> patterns;
    for (const auto& [column, rule] : autoFilter_->columns) {
        for (const auto& condition : rule.conditions) patterns[column].emplace_back(condition.value);
        if (column < range.first.column || column > range.last.column) continue;
        const bool average = rule.dynamic == "aboveAverage" || rule.dynamic == "belowAverage";
        if (rule.top || average) {
            std::vector<double> numbers;
            for (const auto& row : rows(range.first.row + 1, last)) {
                poll();
                const Cell* cell = findCell({column, row.getRowIndex()});
                if (!cell) continue;
                const CellValue value = cell->getCalculatedValue();
                if (value.isNumber()) numbers.push_back(value.number());
            }
            tests[column] = rule.top ? topTest(std::move(numbers), *rule.top)
                                     : averageTest(numbers, rule.dynamic == "aboveAverage");
        } else if (!rule.dynamic.empty()) {
            const auto test = dateSpan(rule.dynamic, date1904);
            if (!test) throw Exception("Unknown dynamic filter type: '" + rule.dynamic + "'");
            tests[column] = *test;
        }
    }

    for (std::uint32_t row = range.first.row + 1; row <= last; ++row) {
        poll(8);
        bool visible = true;
        for (const auto& [column, rule] : autoFilter_->columns) {
            if (!rule.active() || column < range.first.column || column > range.last.column) continue;
            const Cell* cell = findCell({column, row});
            const CellValue value = cell ? cell->getCalculatedValue() : CellValue();
            bool match = false;
            if (const auto test = tests.find(column); test != tests.end()) {
                match = value.isNumber() && test->second(value.number());
            } else {
                const std::string shown = cell ? cell->getFormattedValue() : "";
                if (!rule.conditions.empty()) {
                    match = rule.matchAll;
                    const std::vector<detail::Wildcard>& compiled = patterns[column];
                    for (std::size_t i = 0; i < rule.conditions.size(); ++i) {
                        const bool ok = holds(rule.conditions[i], compiled[i], value, shown);
                        match = rule.matchAll ? match && ok : match || ok;
                    }
                } else {
                    match = shown.empty() ? rule.includeBlank : false;
                    for (const std::string& candidate : rule.values) {
                        if (!shown.empty() && text::compare(candidate, shown) == 0) match = true;
                    }
                    if (!match && !rule.dateGroups.empty() && value.isNumber() && value.number() >= 0 &&
                        value.number() < 2958466) {
                        const DateTime t = Date::fromSerial(value.number(), date1904);
                        match = std::any_of(rule.dateGroups.begin(), rule.dateGroups.end(),
                            [&](const auto& group) { return inGroup(group, t); });
                    }
                }
            }
            visible = visible && match;
        }
        if (!visible) rowDimensions_[row].visible = false;
        else if (const auto it = rowDimensions_.find(row); it != rowDimensions_.end()) it->second.visible = true;
    }
    touch();
}

}  // namespace sharpexcel
