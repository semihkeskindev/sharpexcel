#include "sharpexcel/datetime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/names.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace detail {

namespace {

constexpr CalendarNames kCalendars[] = {
    {"en",
     {"January", "February", "March", "April", "May", "June", "July", "August", "September",
      "October", "November", "December"},
     {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
     {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
     {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}},
    {"tr",
     {"Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran", "Temmuz", "Ağustos", "Eylül", "Ekim",
      "Kasım", "Aralık"},
     {"Oca", "Şub", "Mar", "Nis", "May", "Haz", "Tem", "Ağu", "Eyl", "Eki", "Kas", "Ara"},
     {"Pazar", "Pazartesi", "Salı", "Çarşamba", "Perşembe", "Cuma", "Cumartesi"},
     {"Paz", "Pzt", "Sal", "Çar", "Per", "Cum", "Cmt"}},
    {"de",
     {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober",
      "November", "Dezember"},
     {"Jan", "Feb", "Mrz", "Apr", "Mai", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"},
     {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"},
     {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"}},
    {"fr",
     {"janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre",
      "octobre", "novembre", "décembre"},
     {"janv.", "févr.", "mars", "avr.", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.",
      "déc."},
     {"dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi"},
     {"dim.", "lun.", "mar.", "mer.", "jeu.", "ven.", "sam."}},
    {"es",
     {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre",
      "octubre", "noviembre", "diciembre"},
     {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"},
     {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"},
     {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"}},
    {"it",
     {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre",
      "ottobre", "novembre", "dicembre"},
     {"gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic"},
     {"domenica", "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato"},
     {"dom", "lun", "mar", "mer", "gio", "ven", "sab"}},
};

}  // namespace

const CalendarNames& calendarNames(std::string_view language) noexcept {
    for (const CalendarNames& names : kCalendars) {
        if (text::iequals(names.language, language.substr(0, 2))) return names;
    }
    return kCalendars[0];
}

std::string_view languageFromLcid(unsigned lcid) noexcept {
    switch (lcid & 0x3FF) {
        case 0x09: return "en";
        case 0x1F: return "tr";
        case 0x07: return "de";
        case 0x0C: return "fr";
        case 0x0A: return "es";
        case 0x10: return "it";
        default: return "";
    }
}

}  // namespace detail

namespace Date {

namespace {

/// Days since 1970-01-01 (proleptic Gregorian). With the year starting in March, the leap day becomes the last
/// day of the year and the month lengths reduce to a single formula.
std::int64_t daysFromCivil(std::int64_t year, int month, int day) noexcept {
    if (month <= 2) --year;
    const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
    const std::int64_t yearOfEra = year - era * 400;
    const std::int64_t shifted = month > 2 ? month - 3 : month + 9;
    const std::int64_t dayOfYear = (153 * shifted + 2) / 5 + day - 1;
    const std::int64_t dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return era * 146097 + dayOfEra - 719468;
}

void civilFromDays(std::int64_t days, int& year, int& month, int& day) noexcept {
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const std::int64_t dayOfEra = days - era * 146097;
    const std::int64_t yearOfEra =
        (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const std::int64_t dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const std::int64_t shifted = (5 * dayOfYear + 2) / 153;
    day = static_cast<int>(dayOfYear - (153 * shifted + 2) / 5 + 1);
    month = static_cast<int>(shifted < 10 ? shifted + 3 : shifted - 9);
    year = static_cast<int>(yearOfEra + era * 400 + (month <= 2 ? 1 : 0));
}

const std::int64_t kEpoch1900 = daysFromCivil(1899, 12, 30);
const std::int64_t kEpoch1904 = daysFromCivil(1904, 1, 1);

std::int64_t serialDay(std::int64_t days, bool date1904) noexcept {
    if (date1904) return days - kEpoch1904;
    const std::int64_t serial = days - kEpoch1900;
    return serial <= 60 ? serial - 1 : serial;  // the 29 February that 1900 did not have
}

}  // namespace

bool isLeapYear(int year) noexcept { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int daysInMonth(int year, int month) noexcept {
    static constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && isLeapYear(year) ? 29 : kDays[(month - 1) % 12];
}

double toSerial(int year, int month, int day, int hour, int minute, double second, bool date1904) {
    std::int64_t y = year;
    std::int64_t m = static_cast<std::int64_t>(month) - 1;
    y += m >= 0 ? m / 12 : -((11 - m) / 12);
    m = ((m % 12) + 12) % 12;
    // The day is added to the serial number of the first of the month, so that 29 February 1900 becomes 60, as
    // in Excel.
    const std::int64_t first = serialDay(daysFromCivil(y, static_cast<int>(m) + 1, 1), date1904);
    return static_cast<double>(first + day - 1) +
           (hour * 3600.0 + minute * 60.0 + second) / 86400.0;
}

double toSerial(const DateTime& t, bool date1904) {
    return toSerial(t.year, t.month, t.day, t.hour, t.minute, t.second, date1904);
}

DateTime fromSerial(double serial, bool date1904) {
    DateTime t;
    double day = std::floor(serial);
    double milliseconds = std::round((serial - day) * 86400000.0);
    if (milliseconds >= 86400000.0) {
        milliseconds = 0;
        day += 1;
    }
    const auto ms = static_cast<std::int64_t>(milliseconds);
    t.hour = static_cast<int>(ms / 3600000);
    t.minute = static_cast<int>(ms / 60000 % 60);
    t.second = static_cast<double>(ms % 60000) / 1000.0;

    auto days = static_cast<std::int64_t>(day);
    if (date1904) {
        civilFromDays(days + kEpoch1904, t.year, t.month, t.day);
        return t;
    }
    if (days == 60) {
        t.year = 1900, t.month = 2, t.day = 29;
    } else if (days == 0) {
        t.year = 1900, t.month = 1, t.day = 0;  // Excel shows "0 January 1900" too
    } else {
        if (days < 60) ++days;
        civilFromDays(days + kEpoch1900, t.year, t.month, t.day);
    }
    return t;
}

double fromTimestamp(std::time_t timestamp, bool date1904) {
    const auto seconds = static_cast<std::int64_t>(timestamp);
    const std::int64_t days = seconds >= 0 ? seconds / 86400 : -((86399 - seconds) / 86400);
    return static_cast<double>(serialDay(days, date1904)) +
           static_cast<double>(seconds - days * 86400) / 86400.0;
}

std::time_t toTimestamp(double serial, bool date1904) {
    const DateTime t = fromSerial(serial, date1904);
    const std::int64_t days = daysFromCivil(t.year, t.month, t.day);
    return static_cast<std::time_t>(days * 86400 + t.hour * 3600 + t.minute * 60 +
                                    static_cast<std::int64_t>(std::llround(t.second)));
}

double now(bool date1904) {
    const auto clock = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(clock);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    return toSerial(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min,
                    local.tm_sec, date1904);
}

int weekday(double serial, bool date1904) {
    auto day = static_cast<std::int64_t>(std::floor(serial));
    if (date1904) day += 1462;
    return static_cast<int>(((day - 1) % 7 + 7) % 7) + 1;
}

namespace {

std::optional<int> monthFromName(std::string_view word) {
    while (!word.empty() && word.back() == '.') word.remove_suffix(1);
    if (text::length(word) < 3) return std::nullopt;
    const std::string key = text::lower(word);
    for (std::string_view language : {"en", "tr", "de", "fr", "es", "it"}) {
        const detail::CalendarNames& names = detail::calendarNames(language);
        for (int m = 0; m < 12; ++m) {
            std::string shortName = text::lower(names.shortMonths[m]);
            if (!shortName.empty() && shortName.back() == '.') shortName.pop_back();
            if (key == text::lower(names.months[m]) || key == shortName) return m + 1;
        }
    }
    return std::nullopt;
}

std::optional<double> parseTime(std::string_view s) {
    s = text::trim(s);
    bool pm = false;
    bool twelveHour = false;
    if (s.size() > 2) {
        const std::string_view suffix = s.substr(s.size() - 2);
        if (text::iequals(suffix, "am") || text::iequals(suffix, "pm")) {
            twelveHour = true;
            pm = text::iequals(suffix, "pm");
            s = text::trim(s.substr(0, s.size() - 2));
        }
    }
    const auto parts = text::split(s, ':');
    if (parts.size() > 3 || (parts.size() < 2 && !twelveHour)) return std::nullopt;
    double values[3] = {};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const bool last = i == 2;
        if (parts[i].empty() || (!last && parts[i].size() > 4)) return std::nullopt;
        for (char c : parts[i]) {
            if (!text::isDigit(c) && !(last && c == '.')) return std::nullopt;
        }
        const auto v = text::parseNumber(parts[i]);
        if (!v) return std::nullopt;
        values[i] = *v;
    }
    if (values[1] >= 60 || values[2] >= 60) return std::nullopt;
    if (twelveHour) {
        if (values[0] < 1 || values[0] > 12) return std::nullopt;
        if (values[0] == 12) values[0] = 0;
        if (pm) values[0] += 12;
    }
    return (values[0] * 3600 + values[1] * 60 + values[2]) / 86400.0;
}

int expandYear(int year, std::size_t digits) noexcept {
    if (digits > 2) return year;
    return year < 30 ? 2000 + year : 1900 + year;
}

}  // namespace

std::optional<double> parse(std::string_view input, bool dayFirst, bool date1904) {
    std::string_view s = text::trim(input);
    if (s.empty() || s.size() > 64) return std::nullopt;

    // Split off the time: "2026-12-23T14:30:00Z" or "23.12.2026 14:30"
    double time = 0;
    const std::size_t colon = s.find(':');
    if (colon != std::string_view::npos) {
        std::size_t split = s.find_last_of(" T", colon);
        if (split == std::string_view::npos) return parseTime(s);
        std::string_view clock = s.substr(split + 1);
        if (!clock.empty() && (clock.back() == 'Z' || clock.back() == 'z')) clock.remove_suffix(1);
        const auto parsed = parseTime(clock);
        if (!parsed) return std::nullopt;
        time = *parsed;
        s = text::trim(s.substr(0, split));
    } else if (const auto clock = parseTime(s)) {
        return clock;  // "2 PM"
    }

    // Split the date into numbers and words.
    struct Part {
        std::string_view text;
        bool numeric;
    };
    std::vector<Part> parts;
    char separator = 0;
    for (std::size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '-' || c == '/' || c == '.' || c == ' ' || c == ',') {
            if (separator == 0 && c != ' ' && c != ',') separator = c;
            ++i;
            continue;
        }
        const std::size_t start = i;
        const bool numeric = text::isDigit(c);
        while (i < s.size() && s[i] != '-' && s[i] != '/' && s[i] != '.' && s[i] != ' ' && s[i] != ',' &&
               text::isDigit(s[i]) == numeric)
            ++i;
        parts.push_back({s.substr(start, i - start), numeric});
    }
    if (parts.size() < 2 || parts.size() > 3) return std::nullopt;

    int year = 0, month = 0, day = 0;
    const auto number = [](const Part& p) { return static_cast<int>(text::parseInteger(p.text).value_or(-1)); };
    int nameAt = -1;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].numeric) {
            if (parts[i].text.size() > 4) return std::nullopt;
        } else if (nameAt >= 0) {
            return std::nullopt;
        } else {
            nameAt = static_cast<int>(i);
        }
    }
    if (nameAt >= 0) {
        const auto named = monthFromName(parts[static_cast<std::size_t>(nameAt)].text);
        if (!named) return std::nullopt;
        month = *named;
        std::vector<Part> numbers;
        for (const Part& p : parts) {
            if (p.numeric) numbers.push_back(p);
        }
        if (numbers.size() == 2) {
            const bool yearFirst = numbers[0].text.size() == 4;
            day = number(numbers[yearFirst ? 1 : 0]);
            const Part& y = numbers[yearFirst ? 0 : 1];
            year = expandYear(number(y), y.text.size());
        } else if (numbers[0].text.size() == 4) {
            year = number(numbers[0]);
            day = 1;
        } else {
            day = number(numbers[0]);
            year = fromSerial(now()).year;
        }
    } else {
        // Do not mistake text such as "1.2.3" or "1.25,0" for a date: a single kind of separator, a year of 2
        // or 4 digits.
        if (separator == 0 || parts.size() != 3 || std::count(s.begin(), s.end(), separator) != 2) return std::nullopt;
        if (s.size() != parts[0].text.size() + parts[1].text.size() + parts[2].text.size() + 2) return std::nullopt;
        const bool yearFirst = parts[0].text.size() == 4;
        const std::size_t yearDigits = parts[yearFirst ? 0 : 2].text.size();
        if ((yearDigits != 2 && yearDigits != 4) || parts[1].text.size() > 2 || parts[yearFirst ? 2 : 0].text.size() > 2) return std::nullopt;
        if (yearFirst) {
            year = number(parts[0]);
            month = number(parts[1]);
            day = number(parts[2]);
        } else {
            const bool dayLeads = separator != '/' || dayFirst;
            day = number(parts[dayLeads ? 0 : 1]);
            month = number(parts[dayLeads ? 1 : 0]);
            if (month > 12 && day <= 12) std::swap(month, day);
            year = expandYear(number(parts[2]), parts[2].text.size());
        }
    }
    const int lastDay = month < 1 || month > 12 ? 0 : year == 1900 && month == 2 ? 29 : daysInMonth(year, month);
    if (year < (date1904 ? 1904 : 1900) || year > 9999 || day < 1 || day > lastDay)
        return std::nullopt;
    return toSerial(year, month, day, 0, 0, 0, date1904) + time;
}

std::optional<std::time_t> fromIso8601(std::string_view input) {
    std::string_view s = text::trim(input);
    double offset = 0;  // UTC offset (days)
    const std::size_t zone = s.size() > 6 ? s.size() - 6 : 0;
    if (zone > 10 && (s[zone] == '+' || s[zone] == '-') && s[zone + 3] == ':') {
        const auto parsed = parseTime(s.substr(zone + 1));
        if (!parsed) return std::nullopt;
        offset = s[zone] == '-' ? -*parsed : *parsed;
        s = s.substr(0, zone);
    }
    const auto serial = parse(s);
    if (!serial || *serial < 1) return std::nullopt;
    return toTimestamp(*serial - offset);
}

std::string toIso8601(std::time_t timestamp) {
    const DateTime t = fromSerial(fromTimestamp(timestamp));
    char buffer[80];
    std::snprintf(buffer, sizeof buffer, "%04d-%02d-%02dT%02d:%02d:%02dZ", t.year, t.month, t.day, t.hour,
                  t.minute, static_cast<int>(std::lround(t.second)));
    return buffer;
}

}  // namespace Date
}  // namespace sharpexcel
