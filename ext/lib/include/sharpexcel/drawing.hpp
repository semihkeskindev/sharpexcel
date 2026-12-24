// Pictures and charts placed on a sheet.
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

/// Picture. Sizes are in pixels at 96 DPI.
class Drawing {
public:
    /// PNG, JPEG, GIF or BMP; type and size are read from the content.
    static Drawing fromFile(const std::filesystem::path& path);
    static Drawing fromMemory(std::string bytes);

    Drawing& setName(std::string value) {
        name = std::move(value);
        return *this;
    }
    Drawing& setDescription(std::string value) {
        description = std::move(value);
        return *this;
    }
    Drawing& setCoordinates(std::string_view cell) {
        anchor = CellAddress::parse(cell);
        return *this;
    }
    Drawing& setOffset(int x, int y) {
        offsetX = x;
        offsetY = y;
        return *this;
    }
    Drawing& setRotation(int degrees) {
        rotation = degrees;
        return *this;
    }
    /// Scales while keeping the aspect ratio.
    Drawing& setWidth(int pixels);
    Drawing& setHeight(int pixels);
    /// Scales without keeping the aspect ratio.
    Drawing& setSize(int widthPixels, int heightPixels) {
        width = widthPixels;
        height = heightPixels;
        return *this;
    }

    std::string name;
    std::string description;
    std::string data;       ///< raw content of the file
    std::string extension;  ///< "png", "jpeg", "gif", "bmp"...
    CellAddress anchor;
    int offsetX = 0;
    int offsetY = 0;
    int width = 0;
    int height = 0;
    int rotation = 0;
};

enum class ChartType : std::uint8_t {
    Column,
    ColumnStacked,
    ColumnPercent,
    Bar,
    BarStacked,
    BarPercent,
    Line,
    LineMarkers,
    LineStacked,
    Area,
    AreaStacked,
    AreaPercent,
    Pie,
    Doughnut,
    Scatter,
    ScatterLines,
    ScatterSmooth,
    Radar,
    RadarFilled,
    Stock  ///< its series, in order: (open,) high, low, close
};

enum class LegendPosition : std::uint8_t { None, Right, Left, Top, Bottom, TopRight };

struct ChartSeries {
    std::string name;        ///< "Sales" or a cell reference: "Data!$B$1"
    std::string categories;  ///< "Data!$A$2:$A$5" (X values in a scatter chart)
    std::string values;      ///< "Data!$B$2:$B$5"
    std::optional<Color> color = {};
    /// The series' own type in a combination chart; column, line and area can share the same axes.
    std::optional<ChartType> type = {};
};

struct Chart {
    ChartType type = ChartType::Column;
    std::string title;
    std::vector<ChartSeries> series;
    std::string xAxisTitle;
    std::string yAxisTitle;
    std::string yAxisFormat;  ///< number format of the value axis; taken from the data if empty
    LegendPosition legend = LegendPosition::Right;
    bool showValues = false;
    bool showPercent = false;  ///< in pie and doughnut charts
    std::string name;
    CellAddress topLeft{1, 1};
    CellAddress bottomRight{9, 16};

    Chart() = default;
    Chart(ChartType chartType, std::string chartTitle) : type(chartType), title(std::move(chartTitle)) {}
    Chart& addSeries(ChartSeries s) {
        series.push_back(std::move(s));
        return *this;
    }
    /// The chart starts at the top left corner of the first cell and ends at the top left corner of the second:
    /// setPosition("E2", "M18") → covers E2:L17
    Chart& setPosition(std::string_view from, std::string_view to) {
        topLeft = CellAddress::parse(from);
        bottomRight = CellAddress::parse(to);
        return *this;
    }
};

}  // namespace sharpexcel
