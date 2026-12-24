#include "io/xlsx_chart.hpp"

#include <algorithm>
#include <optional>
#include <vector>

#include "io/ooxml.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"

namespace sharpexcel::io {

namespace {

enum class Family { Bar, Line, Area, Pie, Doughnut, Scatter, Radar, Stock };

struct TypeInfo {
    ChartType type;
    Family family;
    std::string_view grouping;  ///< bar/line/area: grouping; scatter/radar: subtype
    bool horizontal = false;
    bool markers = false;
    bool lines = true;
};

constexpr TypeInfo kTypes[] = {
    {ChartType::Column, Family::Bar, "clustered"},
    {ChartType::ColumnStacked, Family::Bar, "stacked"},
    {ChartType::ColumnPercent, Family::Bar, "percentStacked"},
    {ChartType::Bar, Family::Bar, "clustered", true},
    {ChartType::BarStacked, Family::Bar, "stacked", true},
    {ChartType::BarPercent, Family::Bar, "percentStacked", true},
    {ChartType::Line, Family::Line, "standard"},
    {ChartType::LineMarkers, Family::Line, "standard", false, true},
    {ChartType::LineStacked, Family::Line, "stacked"},
    {ChartType::Area, Family::Area, "standard"},
    {ChartType::AreaStacked, Family::Area, "stacked"},
    {ChartType::AreaPercent, Family::Area, "percentStacked"},
    {ChartType::Pie, Family::Pie, ""},
    {ChartType::Doughnut, Family::Doughnut, ""},
    {ChartType::Scatter, Family::Scatter, "lineMarker", false, true, false},
    {ChartType::ScatterLines, Family::Scatter, "lineMarker", false, true, true},
    {ChartType::ScatterSmooth, Family::Scatter, "smoothMarker", false, true, true},
    {ChartType::Radar, Family::Radar, "marker", false, true},
    {ChartType::RadarFilled, Family::Radar, "filled"},
    {ChartType::Stock, Family::Stock, "", false, false, false},
};

constexpr bool inOrder() {
    for (std::size_t i = 0; i < std::size(kTypes); ++i) {
        if (static_cast<std::size_t>(kTypes[i].type) != i) return false;
    }
    return true;
}
static_assert(inOrder(), "kTypes has to follow the order of ChartType");

const TypeInfo& infoOf(ChartType type) { return kTypes[static_cast<std::size_t>(type)]; }

constexpr std::string_view elementOf(Family family) {
    switch (family) {
        case Family::Bar: return "c:barChart";
        case Family::Line: return "c:lineChart";
        case Family::Area: return "c:areaChart";
        case Family::Pie: return "c:pieChart";
        case Family::Doughnut: return "c:doughnutChart";
        case Family::Scatter: return "c:scatterChart";
        case Family::Radar: return "c:radarChart";
        case Family::Stock: break;
    }
    return "c:stockChart";
}

constexpr std::string_view kLegendPositions[] = {"", "r", "l", "t", "b", "tr"};

struct Resolved {
    std::vector<CellValue> values;
    std::string format = "General";
    bool isReference = false;
};

/// Current values of the reference "Data!$B$2:$B$5" (for the cache of the chart).
Resolved resolve(const std::string& reference, Workbook& workbook) {
    Resolved out;
    const auto [sheetName, body] = splitSheetReference(reference);
    const Worksheet* sheet = workbook.getSheetByName(sheetName);
    const auto range = CellRange::tryParse(body);
    if (sheetName.empty() || !range) return out;
    out.isReference = true;
    if (!sheet || range->cellCount() > 100000) return out;
    for (std::uint32_t r = range->first.row; r <= range->last.row; ++r) {
        for (std::uint32_t c = range->first.column; c <= range->last.column; ++c) {
            const Cell* cell = sheet->findCell({c, r});
            CellValue value;
            if (cell) {
                try {
                    value = cell->getCalculatedValue();
                } catch (const CalculationException&) {
                }
                if (out.values.empty()) out.format = cell->getStyle().numberFormat;
            }
            out.values.push_back(std::move(value));
        }
    }
    return out;
}

class ChartWriter {
public:
    ChartWriter(const Chart& chart, Workbook& workbook)
        : chart_(chart), workbook_(workbook), info_(infoOf(chart.type)) {
        for (std::size_t i = 0; i < chart.series.size(); ++i) {
            const TypeInfo* own = &infoOf(chart.series[i].type.value_or(chart.type));
            if (!combines(*own) || !combines(info_)) own = &info_;
            auto group = groups_.begin();
            while (group != groups_.end() && group->first != own) ++group;
            if (group == groups_.end()) group = groups_.insert(groups_.end(), {own, {}});
            group->second.push_back(i);
        }
    }

    std::string run() {
        w_.declaration();
        w_.open("c:chartSpace")
            .attr("xmlns:c", ooxml::kChart)
            .attr("xmlns:a", ooxml::kDrawingMain)
            .attr("xmlns:r", ooxml::kRelationships);
        value("c:roundedCorners", "0");
        w_.open("c:chart");
        if (!chart_.title.empty()) title(chart_.title, 1400);
        value("c:autoTitleDeleted", chart_.title.empty() ? "1" : "0");
        w_.open("c:plotArea");
        w_.open("c:layout").close();
        for (const auto& [info, members] : groups_) plot(*info, members);
        if (hasAxes()) axes();
        w_.close();
        if (chart_.legend != LegendPosition::None) {
            w_.open("c:legend");
            value("c:legendPos", kLegendPositions[static_cast<std::size_t>(chart_.legend)]);
            value("c:overlay", "0");
            w_.close();
        }
        value("c:plotVisOnly", "1");
        value("c:dispBlanksAs", "gap");
        w_.close();
        w_.close();
        return w_.take();
    }

private:
    bool hasAxes() const { return info_.family != Family::Pie && info_.family != Family::Doughnut; }
    /// Types that can share the same pair of axes.
    static bool combines(const TypeInfo& info) {
        return (info.family == Family::Bar && !info.horizontal) || info.family == Family::Line ||
            info.family == Family::Area;
    }

    void value(std::string_view element, std::string_view v) { w_.open(element).attr("val", v).close(); }

    void title(const std::string& text, int size) {
        w_.open("c:title").open("c:tx").open("c:rich");
        w_.open("a:bodyPr").close();
        w_.open("a:lstStyle").close();
        w_.open("a:p").open("a:pPr").open("a:defRPr").attr("sz", size).attr("b", "1").close().close();
        w_.open("a:r").open("a:rPr").attr("lang", "tr-TR").attr("sz", size).attr("b", "1").close();
        w_.element("a:t", text).close().close();
        w_.close().close();
        value("c:overlay", "0");
        w_.close();
    }

    void plot(const TypeInfo& info, const std::vector<std::size_t>& members) {
        w_.open(elementOf(info.family));
        switch (info.family) {
            case Family::Bar:
                value("c:barDir", info.horizontal ? "bar" : "col");
                value("c:grouping", info.grouping);
                value("c:varyColors", "0");
                break;
            case Family::Line:
            case Family::Area:
                value("c:grouping", info.grouping);
                value("c:varyColors", "0");
                break;
            case Family::Stock: break;
            case Family::Pie:
            case Family::Doughnut: value("c:varyColors", "1"); break;
            case Family::Scatter:
                value("c:scatterStyle", info.grouping);
                value("c:varyColors", "0");
                break;
            case Family::Radar:
                value("c:radarStyle", info.grouping);
                value("c:varyColors", "0");
                break;
        }
        for (const std::size_t i : members) series(info, chart_.series[i], i);
        if (info.family == Family::Bar) {
            value("c:gapWidth", "150");
            if (info.grouping != "clustered") value("c:overlap", "100");
        }
        if (info.family == Family::Line) value("c:marker", "1");
        if (info.family == Family::Stock) {
            w_.open("c:hiLowLines").close();
            if (members.size() == 4) {
                w_.open("c:upDownBars");
                value("c:gapWidth", "150");
                w_.open("c:upBars").close().open("c:downBars").close().close();
            }
        }
        if (!hasAxes()) value("c:firstSliceAng", "0");
        if (info.family == Family::Doughnut) value("c:holeSize", "50");
        if (hasAxes()) {
            value("c:axId", "111111111");
            value("c:axId", "222222222");
        }
        w_.close();
    }

    void series(const TypeInfo& info, const ChartSeries& s, std::size_t index) {
        const std::string number = std::to_string(index);
        w_.open("c:ser");
        value("c:idx", number);
        value("c:order", number);
        if (!s.name.empty()) {
            const Resolved name = resolve(s.name, workbook_);
            w_.open("c:tx");
            if (name.isReference) strings("c:strRef", s.name, name);
            else w_.element("c:v", s.name);
            w_.close();
        }
        const bool scatter = info.family == Family::Scatter;
        const bool hidden = !info.lines;  // only the markers (or the high-low lines of a stock chart) are visible
        const bool line = info.family == Family::Line || info.family == Family::Stock || scatter ||
            (info.family == Family::Radar && info.markers);
        if (s.color || hidden) {
            w_.open("c:spPr");
            const auto solid = [&] {
                w_.open("a:solidFill")
                    .open("a:srgbClr")
                    .attr("val", s.color->toHex(workbook_.theme.colors.data()).substr(2))
                    .close()
                    .close();
            };
            if (line) {
                w_.open("a:ln").attr("w", 28575);
                if (hidden) w_.open("a:noFill").close();
                else solid();
                w_.close();
            } else {
                solid();
            }
            w_.close();
        }
        if (info.family == Family::Bar) value("c:invertIfNegative", "0");
        if (line) {
            w_.open("c:marker");
            if (!info.markers) {
                value("c:symbol", "none");
            } else {
                value("c:symbol", "circle");
                value("c:size", "6");
                if (s.color) {
                    const std::string rgb = s.color->toHex(workbook_.theme.colors.data()).substr(2);
                    w_.open("c:spPr").open("a:solidFill").open("a:srgbClr").attr("val", rgb).close().close().close();
                }
            }
            w_.close();
        }
        if (chart_.showValues || chart_.showPercent) {
            w_.open("c:dLbls");
            value("c:showLegendKey", "0");
            value("c:showVal", chart_.showValues ? "1" : "0");
            value("c:showCatName", "0");
            value("c:showSerName", "0");
            value("c:showPercent", chart_.showPercent && !hasAxes() ? "1" : "0");
            value("c:showBubbleSize", "0");
            w_.close();
        }
        if (!s.categories.empty()) {
            const Resolved categories = resolve(s.categories, workbook_);
            bool numeric = !categories.values.empty();
            for (const CellValue& v : categories.values) numeric = numeric && (v.isNumber() || v.isNull());
            w_.open(scatter ? "c:xVal" : "c:cat");
            if (numeric) numbers(s.categories, categories);
            else strings("c:strRef", s.categories, categories);
            w_.close();
        }
        w_.open(scatter ? "c:yVal" : "c:val");
        numbers(s.values, resolve(s.values, workbook_));
        w_.close();
        if (info.family == Family::Line || info.family == Family::Stock) value("c:smooth", "0");
        if (scatter) value("c:smooth", chart_.type == ChartType::ScatterSmooth ? "1" : "0");
        w_.close();
    }

    void strings(std::string_view element, const std::string& reference, const Resolved& data) {
        w_.open(element).element("c:f", reference).open("c:strCache");
        value("c:ptCount", std::to_string(data.values.size()));
        for (std::size_t i = 0; i < data.values.size(); ++i) {
            if (data.values[i].isNull()) continue;
            w_.open("c:pt").attr("idx", i).element("c:v", data.values[i].toString()).close();
        }
        w_.close().close();
    }

    void numbers(const std::string& reference, const Resolved& data) {
        w_.open("c:numRef").element("c:f", reference).open("c:numCache");
        w_.element("c:formatCode", data.format);
        value("c:ptCount", std::to_string(data.values.size()));
        for (std::size_t i = 0; i < data.values.size(); ++i) {
            if (!data.values[i].isNumber()) continue;
            w_.open("c:pt").attr("idx", i).element("c:v", text::numberToString(data.values[i].number())).close();
        }
        w_.close().close();
    }

    void axes() {
        const bool scatter = info_.family == Family::Scatter;
        const std::string_view first = info_.horizontal ? "l" : "b";
        const std::string_view second = info_.horizontal ? "b" : "l";
        w_.open(scatter ? "c:valAx" : "c:catAx");
        axisCommon("111111111", first, chart_.xAxisTitle, false, "General");
        value("c:crossAx", "222222222");
        value("c:crosses", "autoZero");
        if (scatter) {
            value("c:crossBetween", "midCat");
        } else {
            value("c:auto", "1");
            value("c:lblAlgn", "ctr");
            value("c:lblOffset", "100");
            value("c:noMultiLvlLbl", "0");
        }
        w_.close();
        w_.open("c:valAx");
        const bool percent = info_.grouping == "percentStacked";
        axisCommon("222222222", second, chart_.yAxisTitle, true,
            !chart_.yAxisFormat.empty() ? chart_.yAxisFormat
                : percent               ? "0%"
                                        : "General");
        value("c:crossAx", "111111111");
        value("c:crosses", "autoZero");
        value("c:crossBetween", scatter || info_.family == Family::Area ? "midCat" : "between");
        w_.close();
    }

    void axisCommon(std::string_view id, std::string_view position, const std::string& name, bool gridlines,
        const std::string& format) {
        value("c:axId", id);
        w_.open("c:scaling");
        value("c:orientation", "minMax");
        w_.close();
        value("c:delete", "0");
        value("c:axPos", position);
        if (gridlines) {
            w_.open("c:majorGridlines").open("c:spPr").open("a:ln").attr("w", 9525);
            w_.open("a:solidFill").open("a:srgbClr").attr("val", "D9D9D9").close().close().close().close().close();
        }
        if (!name.empty()) title(name, 1000);
        w_.open("c:numFmt").attr("formatCode", format).attr("sourceLinked", format == "General").close();
        value("c:majorTickMark", "out");
        value("c:minorTickMark", "none");
        value("c:tickLblPos", "nextTo");
    }

    const Chart& chart_;
    Workbook& workbook_;
    const TypeInfo& info_;
    std::vector<std::pair<const TypeInfo*, std::vector<std::size_t>>> groups_;  ///< type → order of the series
    xml::Writer w_;
};

/// Plain text or a cell reference inside c:tx.
std::string readTextOrReference(xml::Reader& r) {
    const int depth = r.depth();
    std::string reference, text;
    while (true) {
        const auto event = r.next();
        if (event == xml::Reader::Event::Eof || (event == xml::Reader::Event::End && r.depth() < depth)) break;
        if (event != xml::Reader::Event::Start) continue;
        if (r.name() == "f") reference = r.readText();
        else if (r.name() == "t" || (r.name() == "v" && reference.empty())) text += r.readText();
        else if (r.name() == "strCache") r.skip();
    }
    // LibreOffice writes a constant name as "\"Name\"" instead of a reference.
    if (reference.size() > 1 && reference.front() == '"' && reference.back() == '"')
        return reference.substr(1, reference.size() - 2);
    return reference.empty() ? text : reference;
}

std::string readReference(xml::Reader& r) {
    const int depth = r.depth();
    std::string reference;
    while (r.nextChild(depth)) {
        const int inner = r.depth();
        while (r.nextChild(inner)) {
            if (r.name() == "f") reference = r.readText();
            else r.skip();
        }
    }
    return reference;
}

}  // namespace

std::string writeChart(const Chart& chart, Workbook& workbook) { return ChartWriter(chart, workbook).run(); }

namespace {

/// A plot group in the file (c:barChart, c:lineChart...).
struct Plot {
    std::string family, grouping, direction;
    bool markers = false, smooth = false, noLine = false;
    std::vector<std::size_t> series;

    std::optional<ChartType> type() const {
        static constexpr std::pair<std::string_view, Family> kFamilies[] = {{"barChart", Family::Bar},
            {"lineChart", Family::Line}, {"areaChart", Family::Area}, {"pieChart", Family::Pie},
            {"ofPieChart", Family::Pie}, {"doughnutChart", Family::Doughnut}, {"scatterChart", Family::Scatter},
            {"radarChart", Family::Radar}, {"stockChart", Family::Stock}};
        const auto known =
            std::find_if(std::begin(kFamilies), std::end(kFamilies), [&](const auto& f) { return f.first == family; });
        if (known == std::end(kFamilies)) return std::nullopt;  // bubble and surface charts
        const Family kind = known->second;
        if (kind == Family::Scatter)
            return smooth ? ChartType::ScatterSmooth : noLine ? ChartType::Scatter : ChartType::ScatterLines;
        std::optional<ChartType> closest;
        for (const TypeInfo& info : kTypes) {
            if (info.family != kind) continue;
            closest = info.type;
            const bool sameGrouping = info.grouping.empty() || grouping.empty() || info.grouping == grouping ||
                (kind == Family::Radar && (grouping == "filled") == (info.grouping == "filled"));
            if (sameGrouping && (kind != Family::Bar || info.horizontal == (direction == "bar")) &&
                (kind != Family::Line || grouping == "stacked" || info.markers == markers))
                break;
        }
        return closest;
    }
};

/// Takes the first color from c:spPr; true if there is a part without fill (such as a hidden line).
bool readShape(xml::Reader& r, std::optional<Color>& color) {
    using Event = xml::Reader::Event;
    bool noFill = false;
    const int depth = r.depth();
    while (true) {
        const Event event = r.next();
        if (event == Event::Eof || (event == Event::End && r.depth() < depth)) return noFill;
        if (event != Event::Start) continue;
        if (r.name() == "noFill") noFill = true;
        if (color) continue;
        const std::string value = r.attr("val", "");
        if (r.name() == "srgbClr") {
            if (value.size() == 6 && value.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos)
                color = Color(value);
        } else if (r.name() == "schemeClr") {
            if (value.size() == 7 && text::startsWith(value, "accent") && value[6] >= '1' && value[6] <= '6')
                color = Color::theme(value[6] - '1' + 4);
        }
    }
}

}  // namespace

bool readChart(std::string_view xml, Chart& chart) {
    using Event = xml::Reader::Event;
    xml::Reader r(xml);
    std::vector<Plot> plots;
    bool inAxis = false, inLabels = false;
    int axisIndex = 0;
    chart.legend = LegendPosition::None;
    while (true) {
        const Event event = r.next();
        if (event == Event::Eof) break;
        const std::string_view name = r.name();
        if (event == Event::End) {
            if (name == "catAx" || name == "valAx" || name == "dateAx") inAxis = false;
            if (name == "dLbls") inLabels = false;
            continue;
        }
        if (event != Event::Start) continue;
        if (name.size() > 5 && text::endsWith(name, "Chart")) {
            plots.emplace_back();
            plots.back().family = text::replaceAll(
                std::string(name), "3D", "");  // three-dimensional types are read as their flat counterparts
        } else if (!plots.empty() && (name == "grouping" || name == "scatterStyle" || name == "radarStyle")) {
            plots.back().grouping = r.attr("val", "");
        } else if (!plots.empty() && name == "barDir") {
            plots.back().direction = r.attr("val", "col");
        } else if (name == "title") {
            const std::string text = readTextOrReference(r);
            if (!inAxis) chart.title = text;
            else (axisIndex == 1 ? chart.xAxisTitle : chart.yAxisTitle) = text;
        } else if (name == "catAx" || name == "valAx" || name == "dateAx") {
            inAxis = true;
            ++axisIndex;
        } else if (inAxis && axisIndex == 2 && name == "numFmt" && !r.boolAttr("sourceLinked", false)) {
            chart.yAxisFormat = r.attr("formatCode", "");
        } else if (name == "legend") {
            chart.legend = LegendPosition::Right;
        } else if (name == "legendPos") {
            chart.legend = ooxml::fromName(kLegendPositions, r.attr("val", "r"), LegendPosition::Right);
        } else if (name == "dLbls") {
            inLabels = true;
        } else if (inLabels && name == "showVal") {
            chart.showValues |= r.boolAttr("val", true);
        } else if (inLabels && name == "showPercent") {
            chart.showPercent |= r.boolAttr("val", true);
        } else if (name == "ser" && !plots.empty()) {
            Plot& plot = plots.back();
            ChartSeries s;
            std::optional<Color> markerColor;
            bool hidden = false;  // the line between the points
            const int depth = r.depth();
            while (r.nextChild(depth)) {
                if (r.name() == "tx") s.name = readTextOrReference(r);
                else if (r.name() == "cat" || r.name() == "xVal") s.categories = readReference(r);
                else if (r.name() == "val" || r.name() == "yVal") s.values = readReference(r);
                else if (r.name() == "smooth") plot.smooth = r.boolAttr("val", true);
                else if (r.name() == "marker") {
                    const int inner = r.depth();
                    bool visible = true;
                    while (r.nextChild(inner)) {
                        if (r.name() == "symbol" && r.attr("val", "") == "none") visible = false;
                        if (r.name() == "spPr") readShape(r, markerColor);
                        else r.skip();
                    }
                    plot.markers |= visible;
                } else if (r.name() == "dLbls") {
                    const int inner = r.depth();
                    while (r.nextChild(inner)) {
                        if (r.name() == "showVal") chart.showValues |= r.boolAttr("val", true);
                        if (r.name() == "showPercent") chart.showPercent |= r.boolAttr("val", true);
                        r.skip();
                    }
                } else if (r.name() == "spPr") {
                    hidden = readShape(r, s.color);
                    plot.noLine |= hidden;
                } else {
                    r.skip();
                }
            }
            if (!s.color && hidden) s.color = markerColor;  // only the points are visible
            plot.series.push_back(chart.series.size());
            chart.series.push_back(std::move(s));
        }
    }
    if (chart.series.empty()) return false;
    const auto type = plots.front().type();
    if (!type) return false;
    chart.type = *type;
    for (std::size_t i = 1; i < plots.size(); ++i) {
        const auto own = plots[i].type();
        for (const std::size_t index : plots[i].series) {
            if (own && *own != chart.type) chart.series[index].type = own;
        }
    }
    return true;
}

}  // namespace sharpexcel::io
