// Çakışmayan aralıklar kümesi (dizi formüllerinin kapladığı alanlar için).
#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "sharpexcel/coordinate.hpp"

namespace sharpexcel::detail {

/// Hücreden aralığa arama, aralık sayısından bağımsız hızdadır: her aralığın satırları, boyu
/// ikinin kuvveti olan bloklara bölünür; arama bir satırı içeren en çok 21 bloğa bakar.
class RangeSet {
public:
    const std::vector<CellRange>& items() const noexcept { return items_; }
    bool empty() const noexcept { return items_.empty(); }
    void add(const CellRange& range);
    void assign(std::vector<CellRange> items);
    /// Aralık kümedeyse çıkarır; sondaki öğe onun yerine geçer.
    void erase(const CellRange& range);
    /// Verilen aralıkla çakışan bir öğe; yoksa nullptr.
    const CellRange* overlapping(const CellRange& range) const noexcept;
    /// Hücreyi içeren aralık; yoksa nullptr. Küme değişene kadar geçerlidir.
    const CellRange* find(CellAddress address) const noexcept;

private:
    void index(std::size_t item);
    void unindex(std::size_t item);
    std::vector<CellRange> items_;
    std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> blocks_;  ///< blok → sütuna göre sıralı öğeler
    std::uint32_t levels_ = 0;  ///< kullanılan blok boylarının bit maskesi
};

/// Çakışanlardan ilk gelen satırdakini tutar; kalanların sırası korunur.
std::vector<CellRange> keepDisjoint(std::vector<CellRange> ranges);

}  // namespace sharpexcel::detail
