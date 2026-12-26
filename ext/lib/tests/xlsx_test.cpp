// The xlsx format in detail: every setting survives, and files are read that this library does not write itself.
#include <functional>

#include "check.hpp"
#include "util/text.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

std::string save(Workbook& wb) { return IOFactory::createWriter(wb, "Xlsx")->saveToMemory(); }
std::unique_ptr<Workbook> reload(Workbook& wb) { return XlsxReader().loadFromMemory(save(wb)); }

/// Writes the workbook, changes one of the parts and reads the file.
class Package {
public:
    explicit Package(Workbook& wb) {
        const std::string file = save(wb);
        const zip::ZipReader reader(file);
        for (const std::string& name : reader.names()) parts_.emplace_back(name, reader.read(name));
    }
    Package& replace(const std::string& name, const std::string& from, const std::string& to) {
        for (auto& [part, content] : parts_) {
            if (part != name) continue;
            const std::size_t at = content.find(from);
            if (at == std::string::npos) check::fail(__FILE__, __LINE__, name + " does not contain " + from);
            else content.replace(at, from.size(), to);
            return *this;
        }
        check::fail(__FILE__, __LINE__, "no part " + name);
        return *this;
    }
    Package& add(const std::string& name, const std::string& content) {
        parts_.emplace_back(name, content);
        return *this;
    }
    std::string part(const std::string& name) const {
        for (const auto& [part, content] : parts_) {
            if (part == name) return content;
        }
        return "";
    }
    std::string bytes() const {
        zip::ZipWriter out;
        for (const auto& [name, content] : parts_) out.add(name, content);
        return out.finish();
    }
    std::unique_ptr<Workbook> load() const { return XlsxReader().loadFromMemory(bytes()); }

private:
    std::vector<std::pair<std::string, std::string>> parts_;
};

constexpr const char* kSheet = "xl/worksheets/sheet1.xml";

}  // namespace

TEST(xlsx_settings_of_sheet_and_workbook) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1);
    s.defaultColumnWidth = 20;
    s.defaultRowHeight = 25;
    s.summaryBelow = s.summaryRight = false;
    s.getStyle("7:7").getFont().setBold();
    s.getRowDimension(9).setVisible(false);
    s.protectedRanges = {{"Input", parseRangeList("A1:B2 D4"), "DAA7"}, {"Free", parseRangeList("F1")}};
    SheetProtection& p = s.getProtection();
    p.setSheet();
    p.algorithmName = "SHA-512", p.hashValue = "aGFzaA==", p.saltValue = "c2FsdA==", p.spinCount = 100000;
    s.getPageSetup()
        .setHorizontalCentered()
        .setVerticalCentered()
        .setPrintGridlines()
        .setPrintHeadings()
        .setFirstPageNumber(4)
        .setScale(80);
    s.getPageSetup().setRowsToRepeatAtTop(1, 2).setColumnsToRepeatAtLeft("A", "C");
    s.getHeaderFooter()
        .setOddHeader("a")
        .setOddFooter("b")
        .setEvenHeader("c")
        .setEvenFooter("d")
        .setFirstHeader("e")
        .setFirstFooter("f");
    s.addColumnBreak("D");
    s.setSelectedCells("C3:D4").freezePane("C5");
    s.viewMode = SheetViewMode::PageLayout;
    wb.getSecurity().lockStructure = wb.getSecurity().lockWindows = true;
    wb.getSecurity().setPassword("secret");
    wb.getProperties()
        .setCustomProperty("Day", DateProperty{1766534400})
        .setCustomProperty("Half", 0.5)
        .setCustomProperty("Digits", std::string("12"));
    wb.addDefinedName({"Hidden", "Sheet1!$A$1", nullptr, true, "a remark"});
    const auto back = reload(wb);
    const Worksheet& r = back->getSheet(0);
    EQUAL(r.defaultColumnWidth, 20);
    EQUAL(r.defaultRowHeight, 25);
    CHECK(!r.summaryBelow && !r.summaryRight);
    CHECK(back->getStyleByIndex(r.getRowDimensions().at(7).styleIndex).font.bold);
    CHECK(!r.getRowDimensions().at(9).visible);
    EQUAL(r.protectedRanges.size(), 2);
    EQUAL(r.protectedRanges.at(0).name + " " + rangeListToString(r.protectedRanges.at(0).ranges) + " " +
            r.protectedRanges.at(0).passwordHash,
        "Input A1:B2 D4 DAA7");
    EQUAL(r.getProtection().algorithmName + r.getProtection().hashValue + r.getProtection().saltValue,
        "SHA-512aGFzaA==c2FsdA==");
    EQUAL(r.getProtection().spinCount, 100000);
    const PageSetup& page = r.getPageSetup();
    CHECK(page.horizontalCentered && page.verticalCentered && page.printGridlines && page.printHeadings);
    EQUAL(page.firstPageNumber, 4);
    EQUAL(page.scale, 80);
    CHECK(page.repeatRows == std::pair(1u, 2u) && page.repeatColumns == std::pair(1u, 3u));
    const HeaderFooter& h = r.getHeaderFooter();
    EQUAL(h.oddHeader + h.oddFooter + h.evenHeader + h.evenFooter + h.firstHeader + h.firstFooter, "abcdef");
    CHECK(h.differentFirst && h.differentOddEven);
    EQUAL(r.columnBreaks.at(0), 4);
    EQUAL(r.selection.toString() + r.getFreezePane()->toString(), "C3:D4C5");
    EQUAL(r.viewMode, SheetViewMode::PageLayout);
    CHECK(back->getSecurity().lockStructure && back->getSecurity().lockWindows);
    EQUAL(back->getSecurity().passwordHash, "DAA7");
    EQUAL(std::get<DateProperty>(back->getProperties().custom.at("Day")).timestamp, 1766534400);
    EQUAL(std::get<double>(back->getProperties().custom.at("Half")), 0.5);
    EQUAL(std::get<std::string>(back->getProperties().custom.at("Digits")), "12");
    CHECK(back->getDefinedName("Hidden")->hidden && back->getDefinedName("Hidden")->comment == "a remark");
}

TEST(xlsx_styles) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    const auto style = [&](std::uint32_t row) -> StyleEditor { return s.getStyle(1, row); };
    style(1).getFont().setSuperscript().setColor(Color::theme(4, 0.4));
    style(2).getFont().setSubscript().setUnderline(Underline::SingleAccounting);
    style(3).getFill().setFillType(FillType::GradientPath).setStartColor(Color::red()).setEndColor(Color::indexed(12));
    style(4).getFill().setFillType(FillType::LightTrellis).setStartColor(Color::green()).setEndColor(Color::white());
    style(5).getBorders().getDiagonal().set(BorderStyle::SlantDashDot, Color::blue());
    style(5).getBorders().setDiagonalDirection(true, true);
    style(6)
        .getAlignment()
        .setHorizontal(HorizontalAlignment::Distributed)
        .setVertical(VerticalAlignment::Justify)
        .setIndent(2)
        .setReadingOrder(1);
    style(7).getProtection().setLocked(false).setHidden();
    style(7).setQuotePrefix();
    style(8).getNumberFormat().setFormatCode("[>=100]\"<&>\"0;General");
    const auto back = reload(wb);
    for (std::uint32_t row = 1; row <= 8; ++row)
        CHECK(back->getSheet(0).findCell({1, row})->getStyle() == s.findCell({1, row})->getStyle());
}

TEST(xlsx_rules_filters_and_validations) {
    using Rule = ConditionalRule;
    using Op = Rule::Operator;
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    DifferentialStyle style;
    style.numberFormat = "0.0";
    style.underline = Underline::Double;
    style.italic = false;
    std::vector<Rule> rules;
    for (int type = 0; type <= static_cast<int>(Rule::Type::AboveAverage); ++type) {
        Rule rule;
        rule.type = static_cast<Rule::Type>(type);
        rule.style = style;
        if (rule.type == Rule::Type::CellIs) rule.op = Op::NotBetween, rule.formulas = {"1", "2"};
        if (rule.type == Rule::Type::Expression) rule.formulas = {"A1>1"};
        rule.text = type >= 2 && type <= 5 ? "a<b" : "";
        rule.rank = 3, rule.percent = rule.bottom = rule.type == Rule::Type::Top10;
        rule.aboveAverage = rule.type != Rule::Type::AboveAverage,
        rule.equalAverage = rule.type == Rule::Type::AboveAverage;
        rule.stopIfTrue = true;
        rules.push_back(rule);
        s.addConditionalRule("A1:A9", rule);
    }
    AutoFilter& filter = s.setAutoFilter("C1:G9");
    filter.column("C").dynamic = "thisMonth";
    filter.column("D").conditions = {{Op::GreaterOrEqual, "5"}, {Op::Equal, "x*"}};
    filter.column("D").matchAll = true;
    filter.column("E").top = AutoFilter::Top{3, true, true};
    filter.column("F").values = {"a", "b & c"};
    filter.column("F").includeBlank = true;
    filter.column("F").dateGroups = {{2025, 12, 24, 1, 2, 3}, {2024}, {2023, 5}};
    DataValidation validation = DataValidation::decimal(1, 2);
    validation.op = Op::NotBetween;
    validation.errorStyle = DataValidation::ErrorStyle::Information;
    validation.showDropDown = validation.allowBlank = false;
    validation.promptTitle = "Hint", validation.prompt = "line 1\nline 2";
    s.addDataValidation("J1:J5 L1", validation);
    const auto back = reload(wb);
    const Worksheet& r = back->getSheet(0);
    EQUAL(r.getConditionalFormats().size(), 1);
    EQUAL(r.getConditionalFormats().at(0).rules.size(), rules.size());
    for (std::size_t i = 0; i < rules.size(); ++i) {
        const Rule& rule = r.getConditionalFormats().at(0).rules.at(i);
        EQUAL(rule.type, rules[i].type);
        CHECK(rule.style == style && rule.stopIfTrue);
        EQUAL(rule.text, rules[i].text);
        if (rule.type == Rule::Type::CellIs) CHECK(rule.op == Op::NotBetween && rule.formulas == rules[i].formulas);
        if (rule.type == Rule::Type::Top10) CHECK(rule.rank == 3 && rule.percent && rule.bottom);
        if (rule.type == Rule::Type::AboveAverage) CHECK(!rule.aboveAverage && rule.equalAverage);
    }
    const auto& columns = r.getAutoFilter()->columns;
    EQUAL(columns.at(3).dynamic, "thisMonth");
    CHECK(columns.at(4).matchAll && columns.at(4).conditions.size() == 2);
    EQUAL(columns.at(4).conditions.at(0).op, Op::GreaterOrEqual);
    EQUAL(columns.at(4).conditions.at(1).value, "x*");
    CHECK(columns.at(5).top->count == 3 && columns.at(5).top->percent && columns.at(5).top->bottom);
    CHECK(columns.at(6).values == filter.column("F").values && columns.at(6).includeBlank);
    EQUAL(columns.at(6).dateGroups.at(0).second, 3);
    CHECK(columns.at(6).dateGroups.at(1).year == 2024 && columns.at(6).dateGroups.at(1).month == -1);
    CHECK(columns.at(6).dateGroups.at(2).month == 5 && columns.at(6).dateGroups.at(2).day == -1);
    const DataValidation& v = r.getDataValidations().at(0).second;
    EQUAL(rangeListToString(r.getDataValidations().at(0).first), "J1:J5 L1");
    CHECK(v.type == DataValidation::Type::Decimal && v.op == Op::NotBetween &&
        v.errorStyle == DataValidation::ErrorStyle::Information && !v.showDropDown && !v.allowBlank);
    EQUAL(v.prompt, "line 1\nline 2");
}

TEST(xlsx_comments) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Comment comment("text", "Ann");
    comment.width = 300, comment.height = 200, comment.visible = true, comment.fillColor = Color("CCFFCC");
    s.getComment("B2") = comment;
    s.getComment("C1") = Comment("plain");
    Package package(wb);
    const auto check = [](const Workbook& back, int width, int height, bool visible, const char* color) {
        const Comment& c = back.getSheet(0).getComments().at({2, 2});
        EQUAL(c.author + c.text.plainText(), "Anntext");
        EQUAL(c.width, width);
        EQUAL(c.height, height);
        EQUAL(c.visible, visible);
        EQUAL(c.fillColor.toHex(), color);
        EQUAL(back.getSheet(0).getComments().at({3, 1}).width, 144);
    };
    check(*package.load(), 300, 200, true, "FFCCFFCC");
    const std::string vml = "xl/drawings/vmlDrawing1.vml";
    check(*Package(package)
              .replace(vml, "width:225pt;height:150pt", "width:50px; height : 1in;margin")
              .replace(vml, "visibility:visible", "visibility:hidden")
              .replace(vml, "fillcolor=\"#ccffcc\"", "fillcolor=\"#112233 [80]\"")
              .load(),
        50, 79, false, "FF112233");
    check(*Package(package).replace(vml, "fillcolor=\"#ccffcc\"", "fillcolor=\"infoBackground [80]\"").load(), 300, 200,
        true, "FFFFFFE1");
    // Excel itself writes <br> without closing it.
    check(*Package(package).replace(vml, "<x:ClientData", "<br><x:ClientData").load(), 144, 79, false, "FFFFFFE1");
    check(*Package(package).replace(vml, "<x:Column>1</x:Column>", "<x:Column>99999</x:Column>").load(), 144, 79, false,
        "FFFFFFE1");
}

TEST(xlsx_charts) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Data").fromArray({{"x", "a", "b", "c", "d"}, {1, 2, 3, 4, 5}, {2, 3, 4, 5, 6}});
    const auto range = [](char column) { return std::string("Data!$") + column + "$2:$" + column + "$3"; };
    const int types = static_cast<int>(ChartType::Stock);
    for (int type = 0; type <= types; ++type) {
        Chart chart(static_cast<ChartType>(type), "Title " + std::to_string(type));
        chart.name = "Chart " + std::to_string(type);
        for (char column = 'B'; column <= (chart.type == ChartType::Stock ? 'E' : 'C'); ++column)
            chart.addSeries({std::string("Data!$") + column + "$1", range('A'), range(column)});
        if (chart.type != ChartType::Stock) chart.series[1].color = Color("336699");
        chart.setPosition("G2", "N17");
        chart.xAxisTitle = "X", chart.yAxisTitle = "Y", chart.yAxisFormat = "0.0";
        chart.legend = static_cast<LegendPosition>(type % 6);
        chart.showValues = type % 2 == 0, chart.showPercent = chart.type == ChartType::Pie;
        s.addChart(chart);
    }
    Chart combined(ChartType::Column, "Combined");
    combined.addSeries({"Fixed name", "", range('B')})
        .addSeries({"", "", range('C'), Color::theme(5), ChartType::Line})
        .addSeries({"", "", range('D'), {}, ChartType::Area});
    s.addChart(combined);
    Package package(wb);
    const auto back = package.load();
    const auto& charts = back->getSheet(0).getCharts();
    EQUAL(charts.size(), static_cast<std::size_t>(types) + 2);
    for (int type = 0; type <= types; ++type) {
        const Chart& chart = charts.at(static_cast<std::size_t>(type));
        const Chart& original = s.getCharts().at(static_cast<std::size_t>(type));
        EQUAL(chart.type, original.type);
        EQUAL(chart.title + chart.name, original.title + original.name);
        EQUAL(chart.legend, original.legend);
        EQUAL(chart.showValues, original.showValues);
        EQUAL(chart.showPercent, original.showPercent);
        EQUAL(chart.topLeft.toString() + chart.bottomRight.toString(), "G2N17");
        EQUAL(chart.series.size(), original.series.size());
        for (std::size_t i = 0; i < chart.series.size(); ++i) {
            EQUAL(chart.series[i].name, original.series[i].name);
            EQUAL(chart.series[i].values, original.series[i].values);
            EQUAL(chart.series[i].categories, original.series[i].categories);
            CHECK(!original.series[i].color || chart.series[i].color == original.series[i].color);
        }
        const bool axes = chart.type != ChartType::Pie && chart.type != ChartType::Doughnut;
        EQUAL(chart.xAxisTitle + chart.yAxisTitle + chart.yAxisFormat, axes ? "XY0.0" : "");
    }
    const Chart& last = charts.back();
    EQUAL(last.series.at(0).name, "Fixed name");
    CHECK(last.series.at(1).type == ChartType::Line && last.series.at(2).type == ChartType::Area);

    // What other programs write: names as text, theme colors, labels of a single series, charts we do not know
    const std::string part = "xl/charts/chart1.xml";
    const std::size_t at = package.part(part).find("<c:spPr>");
    CHECK(at != std::string::npos);
    const auto changed =
        Package(package).replace(part, "<a:srgbClr val=\"336699\"/>", "<a:schemeClr val=\"accent3\"/>").load();
    CHECK(changed->getSheet(0).getCharts().at(0).series.at(1).color == Color::theme(6));
    const auto labels =
        Package(package)
            .replace(part, "<c:gapWidth val=\"150\"/>",
                "<c:dLbls><c:showVal val=\"1\"/><c:showPercent val=\"1\"/></c:dLbls><c:gapWidth val=\"150\"/>")
            .replace(part, "<c:f>Data!$B$1</c:f>", "<c:f>\"A name\"</c:f>")
            .load();
    CHECK(labels->getSheet(0).getCharts().at(0).showValues && labels->getSheet(0).getCharts().at(0).showPercent);
    EQUAL(labels->getSheet(0).getCharts().at(0).series.at(0).name, "A name");  // as LibreOffice writes it
    // The color of the points is that of the series only if there is nothing else to see.
    const std::string scatter = "xl/charts/chart" + std::to_string(static_cast<int>(ChartType::Scatter) + 1) + ".xml";
    CHECK(Package(package)
              .replace(scatter, "<a:noFill/>", "")
              .replace(scatter, "<a:noFill/>", "")
              .load()
              ->getSheet(0)
              .getCharts()
              .at(static_cast<std::size_t>(ChartType::Scatter))
              .series.at(1)
              .color == std::nullopt);
    const auto unknown = Package(package)
                             .replace(part, "<c:barChart>", "<c:bubbleChart>")
                             .replace(part, "</c:barChart>", "</c:bubbleChart>")
                             .load();
    EQUAL(unknown->getSheet(0).getCharts().size(), charts.size() - 1);
}

TEST(xlsx_of_other_programs) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "Amount")
        .setCellValue("A2", 5)
        .setCellValue("A3", 7)
        .setCellValue("B1", 1)
        .setCellValue("B2", 2)
        .setCellValue("C1", "=A2")
        .setCellValue("D1", "x");
    s.getStyle("D1").getFill().setSolid(Color::red());
    s.getStyle("D1").getFont().setColor(Color::blue());
    const Package plain(wb);
    const auto sheet = [&](const std::string& from, const std::string& to) {
        return Package(plain).replace(kSheet, from, to).load();
    };
    const auto cell = [](const std::unique_ptr<Workbook>& book, const char* address) {
        return book->getSheet(0).getCell(address).getValue();
    };

    // Dates as text, booleans as words, unknown errors, rich text in the cell, numbers that are none
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c r=\"B1\" t=\"d\"><v>2025-12-24T12:00:00</v>"), "B1"), 46015.5);
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c r=\"B1\" t=\"d\"><v>soon</v>"), "B1"), "soon");
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c r=\"B1\" t=\"b\"><v>true</v>"), "B1"), true);
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c r=\"B1\" t=\"e\"><v>#SPILL!</v>"), "B1"), ErrorCode::NA);
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c r=\"B1\" t=\"inlineStr\"><is><t>in_x0041_line</t></is>"), "B1"),
        "inAline");
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c r=\"B1\"><v>one</v>"), "B1"), "one");
    EQUAL(cell(sheet("<c r=\"B1\"><v>1</v>", "<c><v>3</v>"), "B1"), 3);  // without an address: the next cell
    EQUAL(sheet("<sheetData>", "<sheetData><unknown/>")->getSheet(0).getCellCount(), 7);
    EQUAL(sheet("<c r=\"B1\">", "<unknown/><c r=\"B1\">")->getSheet(0).getCellCount(), 7);
    const auto formula = sheet("<f>A2</f>", "<f>A2=5</f>");
    EQUAL(formula->getSheet(0).getCell("C1").getCalculatedValue(), true);
    const auto cached = Package(plain)
                            .replace(kSheet, "<c r=\"C1\"><f>A2</f><v>5</v>", "<c r=\"C1\" t=\"b\"><f>A2=5</f><v>1</v>")
                            .load();
    EQUAL(cached->getSheet(0).getCell("C1").getOldCalculatedValue(), true);

    // Rows and columns that do not exist
    THROWS(sheet("<row r=\"1\"", "<row r=\"1048577\""), ReaderException);
    THROWS(sheet("<row r=\"1\"", "<row r=\"0\""), ReaderException);
    {
        std::string cells;
        for (int i = 0; i < 16385; ++i) cells += "<c><v>1</v></c>";
        THROWS(sheet("<c r=\"A1\"", cells + "<c r=\"A1\""), ReaderException);
    }
    // Panes, filters, columns and merges that make no sense are skipped.
    s.freezePane("B2");
    s.setAutoFilter("A1:B3").column("A").values = {"5"};
    s.mergeCells("F1:G1");
    const Package rich(wb);
    CHECK(!Package(rich)
            .replace(kSheet, "xSplit=\"1\" ySplit=\"1\"", "xSplit=\"99999\" ySplit=\"1\"")
            .load()
            ->getSheet(0)
            .getFreezePane());
    CHECK(!Package(rich).replace(kSheet, "state=\"frozen\"", "state=\"split\"").load()->getSheet(0).getFreezePane());
    CHECK(!Package(rich)
            .replace(kSheet, "<autoFilter ref=\"A1:B3\"", "<autoFilter ref=\"?\"")
            .load()
            ->getSheet(0)
            .getAutoFilter());
    CHECK(Package(rich)
              .replace(kSheet, "<filterColumn colId=\"0\">",
                  "<extLst/><filterColumn colId=\"0\"><colorFilter/></filterColumn><filterColumn colId=\"1\">")
              .load()
              ->getSheet(0)
              .getAutoFilter()
              ->columns.size() == 2);
    CHECK(Package(rich)
            .replace(kSheet, "<mergeCell ref=\"F1:G1\"/>", "<mergeCell ref=\"x\"/>")
            .load()
            ->getSheet(0)
            .getMergedCells()
            .empty());
    CHECK(
        Package(rich)
            .replace(kSheet, "<sheetData>",
                "<cols><col min=\"5\" max=\"2\"/><col min=\"0\" max=\"2\"/><col min=\"3\" max=\"99999\" width=\"5\" customWidth=\"1\"/></cols><sheetData>")
            .load()
            ->getSheet(0)
            .getColumnDimensions()
            .size() == 16382);

    // Colors: a palette of the file's own, colors without alpha, values that are not colors
    const std::string styles = "xl/styles.xml";
    const auto fill = [&](const std::string& to) {
        return Package(plain)
            .replace(styles, "<fgColor rgb=\"FFFF0000\"/>", to)
            .load()
            ->getSheet(0)
            .getCell("D1")
            .getStyle()
            .fill.startColor;
    };
    EQUAL(fill("<fgColor rgb=\"0000FF00\"/>").toHex(), "FF00FF00");
    CHECK(fill("<fgColor rgb=\"nothing!\"/>").isAuto());
    CHECK(fill("<fgColor rgb=\"123\"/>").isAuto());
    CHECK(fill("<fgColor indexed=\"99\"/>").isAuto());
    EQUAL(fill("<fgColor indexed=\"10\"/>").toHex(), "FFFF0000");
    const auto palette =
        Package(plain)
            .replace(styles, "<fgColor rgb=\"FFFF0000\"/>", "<fgColor indexed=\"1\"/>")
            .replace(styles, "</styleSheet>",
                "<colors><indexedColors><rgbColor rgb=\"wrong\"/><rgbColor rgb=\"00123456\"/></indexedColors></colors></styleSheet>")
            .load();
    EQUAL(palette->getSheet(0).getCell("D1").getStyle().fill.startColor.toHex(), "FF123456");

    // Tables: their columns can be used in formulas.
    const std::string relations =
        "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId9\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/table\" Target=\"../tables/table1.xml\"/></Relationships>";
    const std::string table =
        "<table xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" id=\"1\" name=\"Sales\" displayName=\"Sales\" ref=\"A1:A3\"><tableColumns count=\"1\"><tableColumn id=\"1\" name=\"Amount\"/></tableColumns></table>";
    const auto withTable = Package(plain)
                               .add("xl/worksheets/_rels/sheet1.xml.rels", relations)
                               .add("xl/tables/table1.xml", table)
                               .replace(kSheet, "<f>A2</f>", "<f>SUM(Sales[Amount])</f>")
                               .load();
    EQUAL(withTable->getSheet(0).getCell("C1").getCalculatedValue(), 12);

    // Rules, validations and names with something that this library does not know
    s.addConditionalRule("B1", ConditionalRule::expression("B1>1", {}));
    s.addDataValidation("B1", DataValidation::whole(1, 2));
    s.getComment("B1") = Comment("note");
    s.getPageSetup().setPrintArea("A1:B2");
    const Package more(wb);
    const auto changed =
        Package(more)
            .replace(kSheet, "<cfRule ", "<cfRule type=\"timePeriod\" priority=\"9\"/><other/><cfRule ")
            .replace(kSheet, "<formula1>", "<other/><formula1>")
            .replace(kSheet, "sqref=\"A1\"", "sqref=\"nowhere\"")
            .replace("xl/comments1.xml", "<text>", "<other/><text>")
            .replace("xl/workbook.xml", "Sheet1!$A$1:$B$2", "'Sheet1!$A$1")
            .replace(styles, "patternType=\"solid\"", "patternType=\"dotted\"")
            .load();
    const Worksheet& c = changed->getSheet(0);
    CHECK(c.getConditionalFormats().at(0).rules.size() == 1 && c.getDataValidations().size() == 1 &&
        c.getPageSetup().printArea.empty());
    EQUAL(c.getComments().at({2, 1}).text.plainText(), "note");
    EQUAL(c.selection.toString(), "A1");
    CHECK(c.findCell("D1")->getStyle().fill.type == FillType::None);
    const auto theme = Package(more)
                           .replace("xl/theme/theme1.xml", "<a:accent1><a:srgbClr val=\"4F81BD\"/>",
                               "<a:accent1><a:srgbClr val=\"nocolr\"/>")
                           .load();
    EQUAL(theme->theme.colors[4], wb.theme.colors[4]);
    // A workbook whose sheets are missing, and an archive with something else
    zip::ZipWriter other;
    other.add("word/document.xml", "<w/>");
    THROWS(XlsxReader().loadFromMemory(other.finish()), ReaderException);
    THROWS(Package(plain)
               .replace("xl/_rels/workbook.xml.rels", "relationships/worksheet\"", "relationships/chartsheet\"")
               .load(),
        ReaderException);
}

TEST(xlsx_strict_variant) {
    // What is written back unchanged from a "Strict Open XML Spreadsheet" has to suit an ordinary file.
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", 1);
    const std::string file = "xl/theme/theme1.xml";
    const Package plain(wb);
    const auto theme = [&](const std::string& from, const std::string& to) {
        const auto book = Package(plain).replace(file, from, to).load();
        return Package(*book).part(file);
    };
    const std::string main = "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" name=\"SharpExcel\"";
    const auto strict = [&](const std::string& attributes) {
        return theme(main, "xmlns:a=\"http://purl.oclc.org/ooxml/drawingml/main\" name=\"Mine\" " + attributes);
    };
    const auto start = [](const std::string& xml) {
        const std::size_t at = xml.find("<a:theme ");
        return xml.substr(at, xml.find('>', at) - at + 1);
    };
    EQUAL(start(strict("a=\"50%\" b=\"-12.5%\" c=\"x%\" d=\"%\" e=\"1e9%\"")),
        "<a:theme xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" name=\"Mine\" a=\"50000\" b=\"-12500\" c=\"x%\" d=\"%\" e=\"1e9%\">");
    // An ordinary theme stays exactly as it is.
    CHECK(theme(main, main + " a=\"50%\"").find("a=\"50%\"") != std::string::npos);
    // Pictures of a theme are not kept, so neither is the theme itself; its colors are.
    for (const std::string reference : {"r:embed", "r:link", "r:id"}) {
        const std::string blue = "<a:accent1><a:srgbClr val=\"4F81BD\"/>";
        const auto book = Package(plain)
                              .replace(file, main, main + " xmlns:r=\"x\" " + reference + "=\"rId1\"")
                              .replace(file, blue, "<a:accent1><a:srgbClr val=\"123456\"/>")
                              .load();
        const std::string written = Package(*book).part(file);
        CHECK(written.find(reference) == std::string::npos && written.find("123456") != std::string::npos);
    }
}

TEST(xlsx_names_of_pictures_and_charts) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"x", 1}, {"y", 2}});
    Drawing picture;
    picture.data = "\x89PNG";
    s.addDrawing(picture);
    Chart chart;
    chart.series.emplace_back();
    chart.series.back().values = "Sheet1!$B$1:$B$2";
    s.addChart(chart);
    const std::string xml = Package(wb).part("xl/drawings/drawing1.xml");
    CHECK(xml.find("name=\"Picture 1\"") != std::string::npos && xml.find("name=\"Chart 2\"") != std::string::npos);
}

TEST(xlsx_text_limits) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("My sheet").setCellValue("B2", std::string(32768, 'x'));
    try {
        save(wb);
        check::fail(__FILE__, __LINE__, "text that is too long was written");
    } catch (const WriterException& e) {
        EQUAL(std::string(e.what()), "'My sheet'!B2: text is longer than Excel's limit of 32767 characters");
    }
    // Control characters and text that looks like an escape
    s.setCellValue("B2",
        std::string("a\x01"
                    "b_x0041_c_xZZZZ_"));
    EQUAL(reload(wb)->getSheet(0).getCell("B2").getValue(),
        std::string("a\x01"
                    "b_x0041_c_xZZZZ_"));
}
