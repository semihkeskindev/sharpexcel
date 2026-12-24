// What differs between languages: separators, names of months and days, and the names Excel gives to
// functions, booleans and errors. There is one file per language; to add one, copy an existing file and list
// it in locale.cpp.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sharpexcel::detail {

struct Locale {
    std::string_view code;     ///< "de", "pt-br"
    std::uint16_t lcid;        ///< language code of Windows: 0x0407
    std::string_view country;  ///< the main country of the language: "DE"
    std::string_view decimalSeparator;
    std::string_view thousandsSeparator;
    std::string_view arraySeparators;  ///< between the columns and the rows of an array: ".;" for {1.2;3.4}
    std::string_view currency;         ///< currency written in letters, such as "kr"; empty if there is none
    std::string_view months[12];
    std::string_view shortMonths[12];
    std::string_view days[7];  ///< starts with Sunday
    std::string_view shortDays[7];
    std::string_view booleans[2];  ///< FALSE, TRUE
    std::string_view errors[7];    ///< in the order of ErrorCode
    /// Functions whose names differ from English, one "SUM=SUMME" per line. The names come from PhpSpreadsheet
    /// (see ext/THIRD-PARTY.md); functions that are not listed keep their English names.
    std::string_view functions;

    /// Between the arguments of a function; a comma would clash with a decimal comma.
    char argumentSeparator() const noexcept { return decimalSeparator == "," ? ';' : ','; }
};

const std::vector<const Locale*>& allLocales();
/// Accepts "de", "de-DE" and "de_de"; nullptr if the language is not known.
const Locale* findLocale(std::string_view language);
/// Like findLocale, but returns English for an unknown language.
const Locale& localeOrEnglish(std::string_view language);
/// By the language code of Windows (LCID): 0x407 → German. nullptr if it is not known.
const Locale* localeOfLcid(unsigned lcid);

/// For comparing localized names: ignores case and, for Turkish, the difference between ı and i, so that
/// "eğer", "MİN" and "MIN" are all found.
std::string localKey(std::string_view name);

}  // namespace sharpexcel::detail
