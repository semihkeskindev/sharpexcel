// Excel sayı biçimi kodlarını yorumlar: "#,##0.00", "dd.mm.yyyy", "[Red]-0;0"...
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "sharpexcel/style.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {

/// Biçimlendirilmiş metinde kullanılacak ayraçlar ve ay/gün adlarının dili.
struct FormatOptions {
    std::string decimalSeparator = ".";
    std::string thousandsSeparator = ",";
    std::string language = "en";  ///< en, tr, de, fr, es, it
    bool date1904 = false;
    /// Değerler PHP'nin metne çevirdiği gibi yazılır: General biçimli sayı 11 karaktere sığdırılmaz
    /// (8690123456789, Excel'de "8.69012E+12" görünür), DOĞRU "1", YANLIŞ "" olur. PHPExcel uyumu için.
    bool phpStyle = false;

    /// "tr" → ondalık virgül, binlik nokta, Türkçe ay adları
    static FormatOptions forLanguage(std::string_view language);
};

namespace NumberFormat {

inline constexpr char General[] = "General";
inline constexpr char Text[] = "@";
inline constexpr char Number[] = "0";
inline constexpr char Number00[] = "0.00";
inline constexpr char Comma[] = "#,##0";
inline constexpr char Comma00[] = "#,##0.00";
inline constexpr char Percent[] = "0%";
inline constexpr char Percent00[] = "0.00%";
inline constexpr char Scientific[] = "0.00E+00";
inline constexpr char CurrencyTry[] = "#,##0.00\\ \"₺\"";
inline constexpr char CurrencyUsd[] = "\"$\"#,##0.00";
inline constexpr char CurrencyEur[] = "#,##0.00\\ \"€\"";
inline constexpr char DateDmy[] = "dd.mm.yyyy";
inline constexpr char DateYmd[] = "yyyy-mm-dd";
/// Excel'in yerleşik 14 numaralı biçimi: görüntüleyen kişinin bölge ayarına göre değişir.
inline constexpr char DateSystem[] = "m/d/yyyy";
inline constexpr char DateLongTurkish[] = "[$-41F]d mmmm yyyy";
inline constexpr char Time[] = "h:mm";
inline constexpr char TimeSeconds[] = "h:mm:ss";
inline constexpr char DateTimeDmy[] = "dd.mm.yyyy hh:mm";
inline constexpr char Duration[] = "[h]:mm:ss";

struct Result {
    std::string text;
    std::optional<Color> color;  ///< kodda [Red] gibi bir renk varsa
};

Result format(const CellValue& value, std::string_view code, const FormatOptions& options = {});
std::string toText(double value, std::string_view code, const FormatOptions& options = {});

/// Kod bir tarih ya da saat mi gösteriyor?
bool isDate(std::string_view code);

/// Yerleşik biçim tablosu. Bilinmeyen numarada nullptr, bilinmeyen kodda -1 döner.
const char* builtinCode(int id) noexcept;
int builtinId(std::string_view code) noexcept;

}  // namespace NumberFormat
}  // namespace sharpexcel
