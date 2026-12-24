// Excel dates: days elapsed since 1900-01-01 (or 1904-01-01 in the 1904 calendar); the time is the fraction of
// the day.
#pragma once

#include <ctime>
#include <optional>
#include <string>
#include <string_view>

namespace sharpexcel {

struct DateTime {
    int year = 1900;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    double second = 0;
};

namespace Date {

/// Months and days may overflow: toSerial(2026, 14, 1) = 1 February 2027
double toSerial(int year, int month, int day, int hour = 0, int minute = 0, double second = 0,
                bool date1904 = false);
double toSerial(const DateTime& t, bool date1904 = false);

/// Resolves to the millisecond. Excel's fictitious 29 February 1900 (serial 60) is preserved.
DateTime fromSerial(double serial, bool date1904 = false);

/// Unix timestamp (UTC) ↔ serial number
double fromTimestamp(std::time_t timestamp, bool date1904 = false);
std::time_t toTimestamp(double serial, bool date1904 = false);

/// The current time in the local time zone.
double now(bool date1904 = false);

bool isLeapYear(int year) noexcept;
int daysInMonth(int year, int month) noexcept;
/// 1 = Sunday ... 7 = Saturday
int weekday(double serial, bool date1904 = false);

/// "2026-12-23", "23.12.2026 14:30", "23 Dec 2026", "14:30:05", "2:30 PM"...
/// Dates with slashes (03/04/2026) are ambiguous: with dayFirst = false the month comes first.
/// Month names are understood in English and in the given language ("de": "23. Dezember 2026").
std::optional<double> parse(
    std::string_view text, bool dayFirst = false, bool date1904 = false, std::string_view language = "en");

/// "2026-12-23T14:30:00Z" (the format used in document properties)
std::string toIso8601(std::time_t timestamp);
/// "2025-12-24T10:00:00Z" or "...+03:00"; UTC is assumed if there is no offset.
std::optional<std::time_t> fromIso8601(std::string_view text);

}  // namespace Date
}  // namespace sharpexcel
