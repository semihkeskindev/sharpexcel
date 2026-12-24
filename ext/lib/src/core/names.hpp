// Month and day names. English is used if the language is not found.
#pragma once

#include <string_view>

namespace sharpexcel::detail {

struct CalendarNames {
    std::string_view language;
    std::string_view months[12];
    std::string_view shortMonths[12];
    std::string_view days[7];  ///< starts with Sunday
    std::string_view shortDays[7];
};

const CalendarNames& calendarNames(std::string_view language) noexcept;
/// Language of a Windows language code (LCID): 0x407 → "de". Empty if unknown.
std::string_view languageFromLcid(unsigned lcid) noexcept;

/// Error names in Turkish Excel, in the order of ErrorCode.
inline constexpr std::string_view kTurkishErrors[] = {"#BOŞ!", "#SAYI/0!", "#DEĞER!", "#BAŞV!", "#AD?", "#SAYI!", "#YOK"};

}  // namespace sharpexcel::detail
