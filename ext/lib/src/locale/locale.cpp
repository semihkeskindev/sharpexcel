#include "locale/locale.hpp"

#include <algorithm>

#include "util/text.hpp"

namespace sharpexcel::detail {

extern const Locale kBg, kCs, kDa, kDe, kEs, kFi, kFr, kHu, kIt, kNb, kNl, kPl, kPt, kPtBr, kRu, kSv, kTr;

namespace {

constexpr Locale english(std::string_view code, std::uint16_t lcid, std::string_view country) {
    return {code, lcid, country, ".", ",", ",;", "",
        {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November",
            "December"},
        {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"},
        {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"},
        {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, {"FALSE", "TRUE"},
        {"#NULL!", "#DIV/0!", "#VALUE!", "#REF!", "#NAME?", "#NUM!", "#N/A"}, ""};
}

constexpr Locale kEn = english("en", 0x0409, "US");
/// Only the order of the day and the month differs.
constexpr Locale kEnGb = english("en-gb", 0x0809, "GB");

/// "de_DE" → "de-de"
std::string normalized(std::string_view language) {
    std::string code = text::lower(language);
    std::replace(code.begin(), code.end(), '_', '-');
    if (code == "en-uk") return "en-gb";
    const std::string primary = code.substr(0, code.find('-'));
    if (primary == "no" || primary == "nn") return "nb";
    return code;
}

}  // namespace

const std::vector<const Locale*>& allLocales() {
    static const std::vector<const Locale*> locales = {&kEn, &kEnGb, &kBg, &kCs, &kDa, &kDe, &kEs, &kFi, &kFr, &kHu,
        &kIt, &kNb, &kNl, &kPl, &kPt, &kPtBr, &kRu, &kSv, &kTr};
    return locales;
}

const Locale* findLocale(std::string_view language) {
    const std::string code = normalized(language);
    const std::string primary = code.substr(0, code.find('-'));
    const Locale* found = nullptr;
    for (const Locale* locale : allLocales()) {
        if (locale->code == code) return locale;
        if (locale->code == primary) found = locale;
    }
    return found;
}

const Locale& localeOrEnglish(std::string_view language) {
    const Locale* locale = findLocale(language);
    return locale ? *locale : kEn;
}

const Locale* localeOfLcid(unsigned lcid) {
    const Locale* found = nullptr;
    for (const Locale* locale : allLocales()) {
        if (locale->lcid == (lcid & 0xFFFF)) return locale;
        // The low ten bits are the language, the rest is the country.
        if (!found && (locale->lcid & 0x3FF) == (lcid & 0x3FF)) found = locale;
    }
    return found;
}

std::string localKey(std::string_view name) {
    std::string out;
    for (char32_t c : text::toUtf32(name)) {
        if (c == U'I' || c == U'\u0130' || c == U'\u0131') c = U'i';
        text::appendUtf8(out, c);
    }
    return text::lower(out);
}

}  // namespace sharpexcel::detail
