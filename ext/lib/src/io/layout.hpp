// Hücre ızgarası ↔ piksel dönüşümü (resim, grafik ve yorum yerleşimi için).
#pragma once

#include <cstdint>
#include <map>
#include <vector>

#include "sharpexcel/workbook.hpp"
#include "sharpexcel/worksheet.hpp"

namespace sharpexcel::io {

constexpr double kMaxRowPoints = 409.5;       ///< Excel'in kabul ettiği en büyük satır yüksekliği
constexpr double kMaxColumnCharacters = 255;  ///< ve sütun genişliği

double defaultRowPoints(const Worksheet& sheet);

/// Dosyada yazan ama elle verilmemiş (otomatik) satır yükseklikleri. RowDimension'a
/// aktarılmazlar; yalnızca çizimlerin boyutu hesaplanırken gerekirler.
using RowHeights = std::map<std::uint32_t, double>;

struct GridPoint {
    std::uint32_t column = 1, row = 1;  ///< hücre
    int x = 0, y = 0;                   ///< hücrenin sol üstünden uzaklık (piksel)
};

/// Satır ve sütunların piksel boyları. Sayfadaki bütün çizimler için bir kez kurulur; aramalar
/// satır sayısından bağımsızdır: gizli satırlarla dolu bir dosyada her yorum için bir milyon
/// satır gezilmez.
class Grid {
public:
    explicit Grid(const Worksheet& sheet, const RowHeights* automatic = nullptr);

    int columnWidth(std::uint32_t column) const { return columns_.size(column); }
    int rowHeight(std::uint32_t row) const { return rows_.size(row); }
    /// Bir noktadan sağa ve aşağıya verilen kadar ilerler.
    GridPoint advance(GridPoint from, int width, int height) const;
    /// İki nokta arasındaki piksel uzaklığı.
    void distance(const GridPoint& a, const GridPoint& b, int& width, int& height) const;

private:
    class Axis {
    public:
        void reset(int normal, std::uint32_t count) { normal_ = normal, count_ = count; }
        /// Boyu olağandan farklı satır/sütun; artan sırada eklenir.
        void add(std::uint32_t index, int size);
        int size(std::uint32_t index) const;
        std::int64_t start(std::uint32_t index) const;
        /// Pikseli içeren satır/sütun; offset kendi başlangıcından uzaklığa çevrilir.
        std::uint32_t locate(std::int64_t& offset) const;

    private:
        struct Special {
            std::uint32_t index;
            int size;
            std::int64_t start;
        };
        int normal_ = 0;
        std::uint32_t count_ = 0;
        std::vector<Special> specials_;
    };
    Axis columns_, rows_;
};

/// HTML gibi her hücrenin yazıldığı çıktılar için: tek hücresi XFD1048576'da olan küçücük bir
/// dosya milyarlarca boş hücre üretmesin. Alan çok büyük ve neredeyse boşsa WriterException.
void requireDenseArea(const Worksheet& sheet, std::uint64_t rows, std::uint64_t columns, std::uint64_t allowance);

}  // namespace sharpexcel::io
