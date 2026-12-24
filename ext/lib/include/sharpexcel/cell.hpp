// Hücre ve hücre deposu.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/style.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {

class Workbook;
class Worksheet;
namespace detail {
class CellStore;
struct Access;
}

/// Bir sayfanın hücresi. Kopyalanamaz; `Cell& c = sheet.getCell("A1")` olarak tutun.
/// Hücre silinmedikçe referans geçerli kalır (araya satır eklenmesi dahil).
class Cell {
public:
    Cell(Worksheet& sheet, std::uint32_t column, std::uint32_t row, std::uint32_t style) noexcept
        : sheet_(&sheet), column_(column), row_(row), style_(style) {}
    Cell(const Cell&) = delete;
    Cell& operator=(const Cell&) = delete;

    std::uint32_t getColumn() const noexcept { return column_; }
    std::uint32_t getRow() const noexcept { return row_; }
    CellAddress getAddress() const noexcept { return {column_, row_}; }
    std::string getCoordinate() const { return getAddress().toString(); }
    Worksheet& getWorksheet() const noexcept { return *sheet_; }

    const CellValue& getValue() const noexcept { return value_; }
    DataType getDataType() const noexcept { return value_.type(); }
    bool isFormula() const noexcept { return value_.isFormula(); }

    /// "=" ile başlayan metin formül olur; diğer değerler türünü korur. Sayı içeren
    /// metinler ("00123") metin kalır; otomatik dönüşüm için AdvancedValueBinder kullanın.
    Cell& setValue(CellValue value);
    /// Değeri verilen türde saklar: setValueExplicit("=x", DataType::String)
    Cell& setValueExplicit(const CellValue& value, DataType type);

    /// Formülse hesaplar, değilse değerin kendisini döndürür.
    CellValue getCalculatedValue() const;
    /// Formülün dosyada kayıtlı (yeniden hesaplanmamış) son sonucu.
    CellValue getOldCalculatedValue() const;
    /// Kayıtlı sonucu değiştirir; hücre formül içermiyorsa istisna fırlatır.
    Cell& setOldCalculatedValue(Formula::Result result);
    /// Hücrenin sayı biçimiyle, ekranda görünen metni.
    std::string getFormattedValue() const;

    const Style& getStyle() const;
    std::uint32_t getStyleIndex() const noexcept { return style_; }
    Cell& setStyleIndex(std::uint32_t index);

private:
    friend class Workbook;
    friend class Worksheet;
    friend class detail::CellStore;
    Worksheet* sheet_;
    std::uint32_t column_;
    std::uint32_t row_;
    std::uint32_t style_;
    CellValue value_;
};

/// Kullanıcı girdisini hücre değerine çeviren kural. Workbook::setValueBinder ile değiştirilir.
class ValueBinder {
public:
    virtual ~ValueBinder() = default;
    virtual void bind(Cell& cell, CellValue value) const;
};

/// Metinleri Excel'e elle yazılmış gibi yorumlar: "12,5%", "₺1.250,00", "23.12.2026",
/// "14:30", "TRUE" sayıya/tarihe/mantıksala çevrilir ve uygun sayı biçimi atanır.
class AdvancedValueBinder : public ValueBinder {
public:
    /// language: ondalık ve binlik ayraçları ile tarih sırasını belirler ("tr": 1.250,00)
    explicit AdvancedValueBinder(std::string language = "en") : language_(std::move(language)) {}
    void bind(Cell& cell, CellValue value) const override;

private:
    std::string language_;
};

namespace detail {

/// Hücreleri satır sıralı tutar; adresleri sabittir.
class CellStore {
public:
    struct Slot {
        std::uint32_t column;
        Cell* cell;
    };
    using Row = std::vector<Slot>;
    using Rows = std::map<std::uint32_t, Row>;

    Cell* find(std::uint32_t column, std::uint32_t row) const noexcept;
    Cell& obtain(Worksheet& sheet, std::uint32_t column, std::uint32_t row, std::uint32_t style);
    void erase(std::uint32_t column, std::uint32_t row);
    void clear();

    const Rows& rows() const noexcept { return rows_; }
    std::size_t size() const noexcept { return count_; }
    /// Dolu ilk ve son sütun; hücre yoksa {1, 1}. Satır sayısından bağımsız hızdadır.
    std::pair<std::uint32_t, std::uint32_t> columnBounds() const noexcept;

    /// Konumları toplu değiştirir; move nullopt dönerse hücre silinir.
    template <class F>
    void relocate(F&& move) {
        Rows moved;
        std::vector<Cell*> dropped;
        std::vector<std::uint32_t> columns;
        for (const auto& [index, row] : rows_) {
            for (const Slot& slot : row) {
                if (const auto to = move(CellAddress{slot.column, index})) {
                    moved[to->row].push_back({to->column, slot.cell});
                    if (columns.size() < to->column) columns.resize(to->column);
                    ++columns[to->column - 1];
                } else {
                    dropped.push_back(slot.cell);
                }
            }
        }
        free_.reserve(free_.size() + dropped.size());
        // Buradan sonrası istisna fırlatmaz: ya hepsi taşınır ya hiçbiri.
        for (auto& [index, row] : moved) {
            for (Slot& slot : row) {
                slot.cell->column_ = slot.column;
                slot.cell->row_ = index;
            }
        }
        for (Cell* cell : dropped) recycle(cell);
        rows_.swap(moved);
        columns_.swap(columns);
        last_ = nullptr;
    }

private:
    void recycle(Cell* cell) noexcept;

    Rows rows_;
    std::deque<Cell> pool_;
    std::vector<Cell*> free_;
    std::vector<std::uint32_t> columns_;  ///< sütun başına hücre sayısı; sondaki sıfırlar tutulmaz
    std::size_t count_ = 0;
    // Ardışık erişimler çoğunlukla aynı satırdadır; son satırı hatırla.
    mutable Row* last_ = nullptr;
    mutable std::uint32_t lastRow_ = 0;
};

}  // namespace detail

}  // namespace sharpexcel
