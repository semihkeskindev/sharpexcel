// Formül metnini, başvurular dışında tek karakterine dokunmadan yeniden yazar.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/coordinate.hpp"

namespace sharpexcel::formula {

/// Bir sayfada satır ya da sütun ekleme/silme işlemi.
struct StructuralEdit {
    std::string sheet;
    bool rows = true;        ///< false: sütun
    std::uint32_t at = 1;    ///< işlemin başladığı satır/sütun
    std::uint32_t count = 1;
    bool insert = true;      ///< false: silme

    /// Tek konumu taşır; konum silindiyse ya da sayfadan taştıysa nullopt.
    std::optional<std::uint32_t> moved(std::uint32_t position) const noexcept;
    std::optional<CellAddress> moved(CellAddress cell) const noexcept;
    /// Aralığı büyütür, daraltır ya da taşır; tamamen silindiyse nullopt.
    std::optional<CellRange> moved(const CellRange& range) const noexcept;
};

/// Satır/sütun işlemini formüldeki başvurulara uygular. ownSheet: formülün bulunduğu sayfa.
std::string applyEdit(std::string_view formula, std::string_view ownSheet, const StructuralEdit& edit);

/// Göreli başvuruları kaydırır (formülü başka hücreye kopyalamak gibi).
std::string shiftReferences(std::string_view formula, std::int64_t columns, std::int64_t rows);

std::string renameSheet(std::string_view formula, std::string_view from, std::string_view to);
/// Silinen sayfaya giden başvuruları #REF! yapar.
std::string removeSheet(std::string_view formula, std::string_view name);

/// Excel 2010+ fonksiyonlarının dosyada istediği ön ek: CONCAT( → _xlfn.CONCAT(
std::string addFunctionPrefixes(std::string_view formula);
std::string stripFunctionPrefixes(std::string_view formula);

/// Formüldeki en büyük dış dosya numarası: [2]Sayfa1!A1 → 2; dış başvuru yoksa 0.
int externalLinkOf(std::string_view formula);

/// Excel tablosu (ListObject). Kitap modelinde yer almaz; yalnızca SharpExcel1[Sütun] biçimindeki
/// başvuruları okurken normal aralığa çevirmeye yarar.
struct Table {
    std::string name, sheet;
    CellRange range;
    std::uint32_t headerRows = 1, totalsRows = 0;
    std::map<std::string, std::uint32_t> columns;  ///< küçük harfli sütun adı → tablo içindeki sırası
};

class TableSet {
public:
    void add(Table table);
    bool empty() const noexcept { return tables_.empty(); }
    const Table* find(std::string_view name) const;

private:
    std::map<std::string, Table> tables_;  ///< anahtar: küçük harfli ad
};

/// SharpExcel1[Tutar] → Veri!$D$2:$D$20, SharpExcel1[[#This Row],[Adet]] → $C5. cell: formülün hücresi.
std::string resolveTables(std::string_view formula, const TableSet& tables, std::string_view ownSheet, const std::optional<CellAddress>& cell);

}  // namespace sharpexcel::formula
