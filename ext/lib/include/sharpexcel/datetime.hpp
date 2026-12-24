// Excel tarihleri: 1900-01-01'den (ya da 1904 takviminde 1904-01-01'den) beri geçen
// gün sayısı; saat, günün kesridir.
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

/// Ay ve gün taşmaları kabul edilir: toSerial(2026, 14, 1) = 1 Şubat 2027
double toSerial(int year, int month, int day, int hour = 0, int minute = 0, double second = 0,
                bool date1904 = false);
double toSerial(const DateTime& t, bool date1904 = false);

/// Milisaniye çözünürlüğünde çözer. Excel'deki hayali 29 Şubat 1900 (seri 60) korunur.
DateTime fromSerial(double serial, bool date1904 = false);

/// Unix zaman damgası (UTC) ↔ seri numarası
double fromTimestamp(std::time_t timestamp, bool date1904 = false);
std::time_t toTimestamp(double serial, bool date1904 = false);

/// Yerel saatle şu an.
double now(bool date1904 = false);

bool isLeapYear(int year) noexcept;
int daysInMonth(int year, int month) noexcept;
/// 1 = Pazar ... 7 = Cumartesi
int weekday(double serial, bool date1904 = false);

/// "2026-12-23", "23.12.2026 14:30", "23 Ara 2026", "14:30:05", "2:30 PM"...
/// Eğik çizgili tarihte (03/04/2026) sıra belirsizdir: dayFirst = false ise ay önce gelir.
std::optional<double> parse(std::string_view text, bool dayFirst = false, bool date1904 = false);

/// "2026-12-23T14:30:00Z" (belge özelliklerinde kullanılan biçim)
std::string toIso8601(std::time_t timestamp);
/// "2025-12-24T10:00:00Z" ya da "...+03:00"; dilim yoksa UTC sayılır.
std::optional<std::time_t> fromIso8601(std::string_view text);

}  // namespace Date
}  // namespace sharpexcel
