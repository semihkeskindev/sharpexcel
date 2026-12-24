// Okuyucuların ortak yardımcıları.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/workbook.hpp"
#include "util/guard.hpp"

namespace sharpexcel::io {

/// Yeni kitabın ilk boş sayfasını yeniden kullanarak dosyadaki sayfaları ekler.
class SheetSet {
public:
    SheetSet(Workbook& workbook, detail::Budget& budget) : workbook_(workbook), budget_(budget) {}
    /// Başka programların ürettiği geçersiz ya da yinelenen adları düzeltir.
    Worksheet& add(const std::string& name);
    bool empty() const noexcept { return count_ == 0; }

private:
    Workbook& workbook_;
    detail::Budget& budget_;
    std::size_t count_ = 0;
    std::map<std::string, int> repeated_;  ///< yinelenen ad → son verilen sıra numarası
};

/// Biçim kodu ve yazı tipi adı, dosyadaki her stil kaydına kopyalanır; Excel'in sınırlarını
/// (255 ve 31 karakter) kat kat aşanlar bellek şişirmesin diye kullanılmaz.
std::string usableFormat(std::string code);
std::string usableFontName(std::string name);

/// Resim türü baytlarından bulunur. Dosyadaki uzantıya güvenilmez: HTML çıktısındaki
/// data: adresine ve xlsx içindeki parça adlarına yazılır.
std::string imageExtension(std::string_view data, std::string_view path);

/// Dosyadaki birleştirmeleri, hücre değerlerine dokunmadan sayfaya işler. Tek hücrelik ve
/// birbiriyle çakışan aralıklar atlanır (Excel de onarırken siler).
void setMerges(Worksheet& sheet, std::vector<CellRange> ranges);
/// Dizi formüllerinin kapladığı alanlar.
void setArrays(Worksheet& sheet, std::vector<CellRange> ranges);
/// "Son görünür sayfa" denetimi olmadan durum atar; dosyada ne varsa o.
void setState(Worksheet& sheet, SheetState state);

/// Print_Area, Print_Titles: "'Sayfa 1'!$A$1:$D$20,'Sayfa 1'!$F$1:$G$5"
void applyBuiltinName(std::string_view name, const std::string& formula, Worksheet& sheet);

/// Parantez ya da tırnağı kapanmamış formül Excel'de "dosya bozuk" uyarısı verir;
/// böyle bir dosya üretmek yerine hücreyi belirterek WriterException fırlatır.
void requireBalanced(const Cell& cell);

/// Şifreli OOXML dosyaları OLE kabına sarılıdır; anlaşılır bir hata ver.
void rejectEncrypted(std::string_view data);

}  // namespace sharpexcel::io
