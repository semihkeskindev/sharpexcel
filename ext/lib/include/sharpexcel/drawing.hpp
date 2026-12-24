// Sayfaya yerleştirilen resimler ve grafikler.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/style.hpp"

namespace sharpexcel {

/// Resim. Ölçüler 96 DPI'da pikseldir.
class Drawing {
public:
    /// PNG, JPEG, GIF ya da BMP; tür ve boyut içerikten okunur.
    static Drawing fromFile(const std::filesystem::path& path);
    static Drawing fromMemory(std::string bytes);

    Drawing& setName(std::string value) { name = std::move(value); return *this; }
    Drawing& setDescription(std::string value) { description = std::move(value); return *this; }
    Drawing& setCoordinates(std::string_view cell) { anchor = CellAddress::parse(cell); return *this; }
    Drawing& setOffset(int x, int y) { offsetX = x; offsetY = y; return *this; }
    Drawing& setRotation(int degrees) { rotation = degrees; return *this; }
    /// En-boy oranını koruyarak ölçekler.
    Drawing& setWidth(int pixels);
    Drawing& setHeight(int pixels);
    /// Oranı korumadan ölçekler.
    Drawing& setSize(int widthPixels, int heightPixels) { width = widthPixels; height = heightPixels; return *this; }

    std::string name;
    std::string description;
    std::string data;       ///< dosyanın ham içeriği
    std::string extension;  ///< "png", "jpeg", "gif", "bmp"...
    CellAddress anchor;
    int offsetX = 0;
    int offsetY = 0;
    int width = 0;
    int height = 0;
    int rotation = 0;
};

enum class ChartType : std::uint8_t {
    Column, ColumnStacked, ColumnPercent, Bar, BarStacked, BarPercent,
    Line, LineMarkers, LineStacked, Area, AreaStacked, AreaPercent,
    Pie, Doughnut, Scatter, ScatterLines, ScatterSmooth, Radar, RadarFilled,
    Stock  ///< serileri sırasıyla: (açılış,) en yüksek, en düşük, kapanış
};

enum class LegendPosition : std::uint8_t { None, Right, Left, Top, Bottom, TopRight };

struct ChartSeries {
    std::string name;        ///< "Satış" ya da hücre başvurusu: "Veri!$B$1"
    std::string categories;  ///< "Veri!$A$2:$A$5" (dağılım grafiğinde X değerleri)
    std::string values;      ///< "Veri!$B$2:$B$5"
    std::optional<Color> color = {};
    /// Karma grafikte serinin kendi türü; sütun, çizgi ve alan aynı eksenlerde birleşebilir.
    std::optional<ChartType> type = {};
};

struct Chart {
    ChartType type = ChartType::Column;
    std::string title;
    std::vector<ChartSeries> series;
    std::string xAxisTitle;
    std::string yAxisTitle;
    std::string yAxisFormat;  ///< değer ekseninin sayı biçimi; boşsa veriden alınır
    LegendPosition legend = LegendPosition::Right;
    bool showValues = false;
    bool showPercent = false;  ///< pasta ve halka grafiklerinde
    std::string name;
    CellAddress topLeft{1, 1};
    CellAddress bottomRight{9, 16};

    Chart() = default;
    Chart(ChartType chartType, std::string chartTitle) : type(chartType), title(std::move(chartTitle)) {}
    Chart& addSeries(ChartSeries s) { series.push_back(std::move(s)); return *this; }
    /// Grafik ilk hücrenin sol üst köşesinde başlar, ikinci hücrenin sol üst köşesinde biter:
    /// setPosition("E2", "M18") → E2:L17 alanı
    Chart& setPosition(std::string_view from, std::string_view to) {
        topLeft = CellAddress::parse(from);
        bottomRight = CellAddress::parse(to);
        return *this;
    }
};

}  // namespace sharpexcel
