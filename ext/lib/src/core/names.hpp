// Ay ve gün adları. Dil bulunamazsa İngilizce kullanılır.
#pragma once

#include <string_view>

namespace sharpexcel::detail {

struct CalendarNames {
    std::string_view language;
    std::string_view months[12];
    std::string_view shortMonths[12];
    std::string_view days[7];  ///< Pazar'dan başlar
    std::string_view shortDays[7];
};

const CalendarNames& calendarNames(std::string_view language) noexcept;
/// Windows dil kodundan (LCID) dil: 0x41F → "tr". Bilinmiyorsa boş.
std::string_view languageFromLcid(unsigned lcid) noexcept;

/// ErrorCode sırasıyla Türkçe Excel'deki hata adları.
inline constexpr std::string_view kTurkishErrors[] = {"#BOŞ!", "#SAYI/0!", "#DEĞER!", "#BAŞV!", "#AD?", "#SAYI!", "#YOK"};

}  // namespace sharpexcel::detail
