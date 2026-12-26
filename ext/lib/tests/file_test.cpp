// File formats: write → read comparisons and files produced by other programs.
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

#include "check.hpp"
#include "io/common.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

/// PNG of 1×1 pixel
const std::string kPng(
    "\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x01\0\0\0\x01\x08\x02\0\0\0\x90wS\xde\0\0\0\x0cIDATx\x9c"
    "c\xf8\xcf\xc0\0\0\x03\x01\x01\0\xc9\xfe\x92\xef\0\0\0\0IEND\xae"
    "B`\x82",
    69);

void fill(Workbook& wb) {
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Köln & Zürich");
    s.fromArray({{"Product", "Quantity", "Price", "Amount"}, {"Thé", 3, 12.5, "=B2*C2"}, {"Sugar", 10, 4.25, "=B3*C3"},
        {"Total", nullptr, nullptr, "=SUM(D2:D3)"}});
    s.setCellValue("A6", true)
        .setCellValue("A7", ErrorCode::NA)
        .setCellValue("A8", 1e-10)
        .setCellValue("A9", "  spaces  ")
        .setCellValue("A10", "two\nlines");
    s.setCellValue("A11", "=\"a\"&\"b\"")
        .setCellValue("A12", "=1/0")
        .setCellValue("A13", Date::toSerial(2026, 12, 23, 14, 30))
        .setCellValue("A14", 0.75);
    s.setCellValueExplicit("A15", "=text", DataType::String);
    s.getStyle("A15").setQuotePrefix();
    s.getStyle("A13").getNumberFormat().setFormatCode("dd.mm.yyyy hh:mm");
    s.getStyle("A14").getNumberFormat().setFormatCode("hh:mm");
    RichText rich;
    rich.addText("plain ");
    Font& bold = rich.addRun("bold");
    bold.bold = true;
    bold.color = Color("C00000");
    s.setCellValue("B6", rich);
    s.setArrayFormula("F2:F3", "=B2:B3*2");

    auto header = s.getStyle("A1:D1");
    header.getFont().setName("Arial").setSize(12).setBold().setItalic().setUnderline().setColor("FFFFFF");
    header.getFill().setSolid("1F4E78");
    header.getAlignment()
        .setHorizontal(HorizontalAlignment::Center)
        .setVertical(VerticalAlignment::Center)
        .setWrapText();
    s.getStyle("A2:D4").getBorders().getAllBorders().set(BorderStyle::Thin, "808080");
    s.getStyle("C2:D4").getNumberFormat().setFormatCode("#,##0.00\\ \"₺\"");
    s.getStyle("B2").getProtection().setLocked(false);
    s.getStyle("A8").getAlignment().setTextRotation(45);
    s.getStyle("A9").getAlignment().setHorizontal(HorizontalAlignment::Left).setIndent(2);
    s.getColumnDimension("A").setWidth(24.7109375);
    s.getColumnDimension("E").setVisible(false);
    s.getRowDimension(1).setRowHeight(30);
    s.getRowDimension(9).setVisible(false);
    s.mergeCells("A16:C17");
    s.freezePane("B2");
    s.setHyperlink("A2", {"https://example.com/?a=1&b=2"});
    s.setHyperlink("A3", {"sheet://'Другой лист'!B2"});
    s.getComment("B2") = Comment("Comment\ntext", "José");
    s.addDrawing(Drawing::fromMemory(kPng)).setCoordinates("H3").setOffset(4, 6).setSize(80, 40).setName("Logo");
    s.setAutoFilter("A1:D3");
    s.getPageSetup().setPrintArea("A1:F20");
    s.zoomScale = 90;

    Worksheet& other = wb.createSheet("Другой лист");
    other.setCellValue("B2", "='Köln & Zürich'!D4*VAT");
    other.showGridlines = false;
    wb.createSheet("Hidden").setSheetState(SheetState::Hidden);
    wb.addDefinedName({"VAT", "0.2"});
    wb.addNamedRange("Amounts", s, "D2:D3");
    wb.getProperties().setTitle("Título").setCreator("Test");
}

/// Everything that all three formats have to preserve.
void verifyCommon(const Workbook& wb, bool styles = true) {
    EQUAL(wb.getSheetCount(), 3);
    EQUAL(wb.getSheet(0).getTitle(), "Köln & Zürich");
    const Worksheet& s = wb.getSheet(0);
    const auto value = [&](const char* c) {
        return s.findCell(c) ? s.findCell(c)->getOldCalculatedValue() : CellValue();
    };
    EQUAL(value("A2"), "Thé");
    EQUAL(value("C3"), 4.25);
    EQUAL(s.findCell("D4")->getValue().toString(), "=SUM(D2:D3)");
    EQUAL(value("D4"), 80);
    EQUAL(value("A6"), true);
    EQUAL(value("A7"), ErrorCode::NA);
    EQUAL(value("A8"), 1e-10);
    EQUAL(value("A9"), "  spaces  ");
    EQUAL(value("A10"), "two\nlines");
    EQUAL(value("A11"), "ab");
    EQUAL(value("A12"), ErrorCode::Div0);
    NEAR(value("A13").toNumber(), Date::toSerial(2026, 12, 23, 14, 30));
    EQUAL(value("A14"), 0.75);
    EQUAL(value("A15"), "=text");
    CHECK(!s.findCell("A15")->isFormula());
    EQUAL(value("F3"), 20);
    EQUAL(s.findCell("B6")->getValue().toString(), "plain bold");
    EQUAL(wb.getSheet(1).findCell("B2")->getCalculatedValue(), 16);
    if (!styles) return;

    const Style& header = s.findCell("A1")->getStyle();
    EQUAL(header.font.name, "Arial");
    EQUAL(header.font.size, 12);
    CHECK(header.font.bold && header.font.italic);
    EQUAL(header.font.underline, Underline::Single);
    EQUAL(header.font.color.toHex(), "FFFFFFFF");
    EQUAL(header.fill.type, FillType::Solid);
    EQUAL(header.fill.startColor.toHex(), "FF1F4E78");
    EQUAL(header.alignment.horizontal, HorizontalAlignment::Center);
    EQUAL(header.alignment.vertical, VerticalAlignment::Center);
    CHECK(header.alignment.wrapText);
    EQUAL(s.findCell("B3")->getStyle().borders.left.style, BorderStyle::Thin);
    EQUAL(s.findCell("B3")->getStyle().borders.left.color.toHex(), "FF808080");
    EQUAL(s.findCell("D4")->getFormattedValue(), "80.00 ₺");
    EQUAL(s.findCell("A13")->getFormattedValue(), "23.12.2026 14:30");
    EQUAL(s.findCell("A14")->getFormattedValue(), "18:00");
    CHECK(!s.findCell("B2")->getStyle().protection.locked);
    CHECK(s.findCell("B3")->getStyle().protection.locked);
    EQUAL(s.findCell("A8")->getStyle().alignment.textRotation, 45);
    EQUAL(s.findCell("A9")->getStyle().alignment.indent, 2);
    CHECK(s.findCell("B6")->getValue().isRichText());
    if (s.findCell("B6")->getValue().isRichText()) {
        const auto& runs = s.findCell("B6")->getValue().richText().runs();
        EQUAL(runs.size(), 2);
        CHECK(runs[1].font && runs[1].font->bold);
        EQUAL(runs[1].font->color.toHex(), "FFC00000");
    }
    check::near(__FILE__, __LINE__, "width of A", s.getColumnDimensions().at(1).width, 24.7109375, 0.01);
    CHECK(!s.getColumnDimensions().at(5).visible);
    EQUAL(s.getRowDimensions().at(1).height, 30);
    CHECK(!s.getRowDimensions().at(9).visible);
    EQUAL(s.getMergedCells().size(), 1);
    EQUAL(s.getMergedCells().at(0).toString(), "A16:C17");
    EQUAL(s.getFreezePane()->toString(), "B2");
    EQUAL(s.getHyperlinks().at(CellAddress::parse("A2")).url, "https://example.com/?a=1&b=2");
    EQUAL(s.getHyperlinks().at(CellAddress::parse("A3")).url, "sheet://'Другой лист'!B2");
    EQUAL(s.getComments().at(CellAddress::parse("B2")).text.plainText(), "Comment\ntext");
    EQUAL(s.getComments().at(CellAddress::parse("B2")).author, "José");
    EQUAL(s.getDrawings().size(), 1);
    if (!s.getDrawings().empty()) {
        const Drawing& d = s.getDrawings().front();
        CHECK(d.data == kPng);
        EQUAL(d.anchor.toString(), "H3");
        CHECK(std::abs(d.width - 80) <= 1 && std::abs(d.height - 40) <= 1);
        CHECK(std::abs(d.offsetX - 4) <= 1 && std::abs(d.offsetY - 6) <= 1);
    }
    EQUAL(s.getAutoFilter()->range.toString(), "A1:D3");
    EQUAL(s.getPageSetup().printArea.at(0).toString(), "A1:F20");
    EQUAL(s.zoomScale, 90);
    CHECK(!wb.getSheet(1).showGridlines);
    EQUAL(wb.getSheet(2).getSheetState(), SheetState::Hidden);
    EQUAL(wb.getDefinedName("VAT")->formula, "0.2");
    EQUAL(wb.getDefinedName("Amounts")->formula, "'Köln & Zürich'!$D$2:$D$3");
    EQUAL(wb.getProperties().title, "Título");
    EQUAL(wb.getProperties().creator, "Test");
}

/// Write, read, check; then write and read the result once more to see that losses do not add up.
void roundTrip(FileFormat format) {
    Workbook wb;
    fill(wb);
    const std::string file = IOFactory::createWriter(wb, format)->saveToMemory();
    EQUAL(IOFactory::identifyData(file), format);
    const auto once = IOFactory::createReader(format)->loadFromMemory(file);
    verifyCommon(*once);
    const auto twice =
        IOFactory::createReader(format)->loadFromMemory(IOFactory::createWriter(*once, format)->saveToMemory());
    verifyCommon(*twice);

    auto dataOnly = IOFactory::createReader(format);
    dataOnly->setReadDataOnly();
    const auto values = dataOnly->loadFromMemory(file);
    verifyCommon(*values, false);
    CHECK(!values->getSheet(0).findCell("A1")->getStyle().font.bold);

    auto partial = IOFactory::createReader(format);
    partial->setLoadSheetsOnly({"Köln & Zürich"})
        .setReadFilter([](std::uint32_t, std::uint32_t row, const std::string&) { return row <= 2; });
    const auto part = partial->loadFromMemory(file);
    EQUAL(part->getSheetCount(), 1);
    CHECK(part->getSheet(0).findCell("A2") && !part->getSheet(0).findCell("A3"));

    const auto names = IOFactory::createReader(format)->listWorksheetNamesFromMemory(file);
    EQUAL(names.size(), 3);
    EQUAL(names.at(1), "Другой лист");
}

std::unique_ptr<Workbook> reload(Workbook& wb, FileFormat format) {
    return IOFactory::createReader(format)->loadFromMemory(IOFactory::createWriter(wb, format)->saveToMemory());
}

}  // namespace

TEST(xlsx_round_trip) { roundTrip(FileFormat::Xlsx); }
TEST(xls_round_trip) { roundTrip(FileFormat::Xls); }
TEST(ods_round_trip) { roundTrip(FileFormat::Ods); }

TEST(validation_and_conditional_format) {
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls}) {
        Workbook wb;
        Worksheet& s = wb.getActiveSheet();
        DataValidation list = DataValidation::list({"Yes", "No"});
        list.errorTitle = "Error";
        list.error = "Choose from the list";
        s.addDataValidation("A1:A5", list).addDataValidation("B1:B5", DataValidation::whole(1, 100));
        s.addDataValidation("E1:E5", DataValidation::listFromRange("$A$1:$A$9"));
        DifferentialStyle red;
        red.bold = true;
        red.fontColor = Color("FF0000");
        red.fill = Fill::solid("FFC7CE");
        s.addConditionalRule("C1:C9", ConditionalRule::cellIs(DataValidation::Operator::Greater, "10", red));
        s.addConditionalRule("D1:D9", ConditionalRule::expression("D1>$C$1", red));
        const auto back = reload(wb, format);
        const Worksheet& r = back->getSheet(0);
        EQUAL(r.getDataValidations().size(), 3);
        EQUAL(r.getDataValidations().at(2).second.formula1, "$A$1:$A$9");
        EQUAL(r.getDataValidations().at(0).second.formula1, "\"Yes,No\"");
        EQUAL(r.getDataValidations().at(0).second.error, "Choose from the list");
        EQUAL(r.getDataValidations().at(1).second.formula2, "100");
        EQUAL(r.getConditionalFormats().size(), 2);
        const ConditionalRule& rule = r.getConditionalFormats().at(0).rules.at(0);
        EQUAL(rule.type, ConditionalRule::Type::CellIs);
        EQUAL(rule.formulas.at(0), "10");
        CHECK(rule.style.bold.value_or(false));
        EQUAL(rule.style.fontColor->toHex(), "FFFF0000");
        EQUAL(r.getConditionalFormats().at(1).rules.at(0).formulas.at(0), "D1>$C$1");
    }
}

TEST(xlsx_special_fields) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"Month", "Sales"}, {"January", 5}, {"February", 8}});
    Chart chart(ChartType::LineMarkers, "Monthly");
    chart.addSeries({"Sheet1!$B$1", "Sheet1!$A$2:$A$3", "Sheet1!$B$2:$B$3", Color("C00000")}).setPosition("D2", "J15");
    chart.xAxisTitle = "Month";
    chart.showValues = true;
    s.addChart(chart);
    s.addConditionalRule("B2:B3", ConditionalRule::colorScale("F8696B", "FFEB84", "63BE7B"));
    s.addConditionalRule("B2:B3", ConditionalRule::dataBar("638EC6"));
    s.addConditionalRule("B2:B3", ConditionalRule::icons("3Arrows"));
    s.getStyle("A1")
        .getFill()
        .setFillType(FillType::GradientLinear)
        .setStartColor("FFFFFF")
        .setEndColor("0070C0")
        .setRotation(90);
    s.getProtection().setSheet().setPassword("hidden");
    s.tabColor = Color("00B050");
    s.addRowBreak(10);
    s.getHeaderFooter().setOddHeader("&C&A").setOddFooter("&RPage &P / &N");
    s.getPageSetup()
        .setOrientation(Orientation::Landscape)
        .setPaperSize(PaperSize::A4)
        .setFitToWidth(1)
        .setFitToHeight(0)
        .setRowsToRepeatAtTop(1, 2);
    s.getRowDimension(2).setOutlineLevel(1);
    wb.getProperties()
        .setCustomProperty("Project", std::string("SharpExcel"))
        .setCustomProperty("Version", 3.0)
        .setCustomProperty("Approved", true);
    const auto back = reload(wb, FileFormat::Xlsx);
    const Worksheet& r = back->getSheet(0);
    EQUAL(r.getCharts().size(), 1);
    EQUAL(r.getCharts().at(0).type, ChartType::LineMarkers);
    EQUAL(r.getCharts().at(0).title, "Monthly");
    EQUAL(r.getCharts().at(0).series.at(0).values, "Sheet1!$B$2:$B$3");
    EQUAL(r.getCharts().at(0).topLeft.toString(), "D2");
    std::size_t rules = 0;
    for (const ConditionalFormat& f : r.getConditionalFormats()) rules += f.rules.size();
    EQUAL(rules, 3);
    EQUAL(r.findCell("A1")->getStyle().fill.type, FillType::GradientLinear);
    CHECK(r.getProtection().enabled);
    EQUAL(r.getProtection().passwordHash, "DD79");
    EQUAL(r.tabColor->toHex(), "FF00B050");
    EQUAL(r.rowBreaks.at(0), 10);
    EQUAL(r.getHeaderFooter().oddFooter, "&RPage &P / &N");
    EQUAL(r.getPageSetup().orientation, Orientation::Landscape);
    EQUAL(r.getPageSetup().fitToHeight, 0);
    EQUAL(r.getPageSetup().repeatRows->second, 2);
    EQUAL(r.getRowDimensions().at(2).outlineLevel, 1);
    EQUAL(std::get<std::string>(back->getProperties().custom.at("Project")), "SharpExcel");
    EQUAL(std::get<double>(back->getProperties().custom.at("Version")), 3);
    EQUAL(std::get<bool>(back->getProperties().custom.at("Approved")), true);
}

TEST(xlsx_whole_column_references) {
    // The schema does not allow "A:A" inside ref/sqref; Excel treats such a file as damaged.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1);
    s.addConditionalRule("A:A", ConditionalRule::expression("A1>0", {}));
    s.addDataValidation("2:3", DataValidation::whole(1, 5));
    const std::string file = IOFactory::createWriter(wb, "Xlsx")->saveToMemory();
    const std::string xml = zip::ZipReader(file).read("xl/worksheets/sheet1.xml");
    CHECK(xml.find("sqref=\"A1:A1048576\"") != std::string::npos);
    CHECK(xml.find("sqref=\"A2:XFD3\"") != std::string::npos);
    const auto back = XlsxReader().loadFromMemory(file);
    CHECK(back->getSheet(0).getConditionalFormats().at(0).ranges.at(0).isWholeColumns());
}

TEST(xlsx_3d_and_combination_charts) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2}, {3, 4}});
    s.addChart(Chart(ChartType::Bar, "Bar").addSeries({"a", "", "Sheet1!$A$1:$A$2"}));
    const std::string file = IOFactory::createWriter(wb, "Xlsx")->saveToMemory();
    const zip::ZipReader original(file);
    const auto edited = [&](const std::string& from, const std::string& to) {
        zip::ZipWriter out;
        for (const std::string& name : original.names()) {
            std::string part = original.read(name);
            if (name == "xl/charts/chart1.xml") {
                CHECK(part.find(from) != std::string::npos);
                part = text::replaceAll(part, from, to);
            }
            out.add(name, part);
        }
        return XlsxReader().loadFromMemory(out.finish());
    };
    const auto flat = edited("c:barChart", "c:bar3DChart");
    EQUAL(flat->getSheet(0).getCharts().at(0).type, ChartType::Bar);
    const auto combined = edited("</c:barChart>",
        "</c:barChart><c:lineChart><c:grouping val=\"stacked\"/><c:ser><c:val><c:numRef><c:f>Sheet1!$B$1:$B$2</c:f></c:numRef></c:val></c:ser></c:lineChart>");
    EQUAL(combined->getSheet(0).getCharts().at(0).type, ChartType::Bar);
    EQUAL(combined->getSheet(0).getCharts().at(0).series.size(), 2);
}

TEST(external_link) {
    // If the link part exists it is carried over unchanged; otherwise only the result is written, because Excel
    // would treat the file as damaged.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Formula f("[1]Sheet1!A1*2");
    f.cached = 42.0;
    s.setCellValueExplicit("A1", CellValue(f), DataType::Formula);
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods}) {
        const auto back = reload(wb, format);
        CHECK(!back->getSheet(0).getCell("A1").isFormula());
        EQUAL(back->getSheet(0).getCell("A1").getValue(), 42);
    }

    s.setCellValue("A1", "=1");
    const std::string plain = IOFactory::createWriter(wb, "Xlsx")->saveToMemory();
    const zip::ZipReader source(plain);
    zip::ZipWriter linked;
    for (const std::string& name : source.names()) {
        std::string part = source.read(name);
        if (name == "xl/workbook.xml")
            part = text::replaceAll(
                part, "<calcPr", "<externalReferences><externalReference r:id=\"rId99\"/></externalReferences><calcPr");
        if (name == "xl/_rels/workbook.xml.rels")
            part = text::replaceAll(part, "</Relationships>",
                "<Relationship Id=\"rId99\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/externalLink\" Target=\"externalLinks/externalLink1.xml\"/></Relationships>");
        if (name == "xl/worksheets/sheet1.xml")
            part = text::replaceAll(part, "<f>1</f><v>1</v>", "<f>[1]Sheet1!A1</f><v>7</v>");
        linked.add(name, part);
    }
    linked.add("xl/externalLinks/externalLink1.xml", "<externalLink><externalBook r:id=\"rId1\"/></externalLink>");
    linked.add("xl/externalLinks/_rels/externalLink1.xml.rels",
        "<Relationships><Relationship Id=\"rId1\" Type=\"x/externalLinkPath\" Target=\"other.xlsx\" TargetMode=\"External\"/></Relationships>");
    const auto opened = XlsxReader().loadFromMemory(linked.finish());
    EQUAL(opened->getSheet(0).getCell("A1").getValue().toString(), "=[1]Sheet1!A1");
    EQUAL(opened->getSheet(0).getCell("A1").getCalculatedValue(), 7);
    const std::string saved = IOFactory::createWriter(*opened, "Xlsx")->saveToMemory();
    const zip::ZipReader archive(saved);
    CHECK(archive.read("xl/externalLinks/_rels/externalLink1.xml.rels").find("other.xlsx") != std::string::npos);
    CHECK(archive.read("xl/workbook.xml").find("<externalReference r:id=") != std::string::npos);
    CHECK(archive.read("xl/worksheets/sheet1.xml").find("<f>[1]Sheet1!A1</f>") != std::string::npos);
    // On a sheet copied to another workbook the number loses its meaning: the value is carried over.
    Workbook other;
    EQUAL(other.copySheet(opened->getSheet(0), "Copy").getCell("A1").getValue(), 7);
}

TEST(dates_1904) {
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls}) {
        Workbook wb;
        wb.setDate1904(true);
        wb.getActiveSheet().setCellValue("A1", Date::toSerial(2026, 12, 23, 0, 0, 0, true));
        wb.getActiveSheet().getStyle("A1").getNumberFormat().setFormatCode("yyyy-mm-dd");
        const auto back = reload(wb, format);
        CHECK(back->isDate1904());
        EQUAL(back->getSheet(0).getCell("A1").getFormattedValue(), "2026-12-23");
    }
}

TEST(texts_beyond_the_limits_of_excel) {
    // Excel reports a file as damaged if one of these texts is longer than its own dialogs allow.
    const std::string face = "\xF0\x9F\x98\x80";  // one character that counts twice
    const auto times = [](int n, const std::string& s) {
        std::string out;
        while (n-- > 0) out += s;
        return out;
    };
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 5).setCellValue("A2", 5).setCellValue("A3", 5);
    s.getStyle("A1").getFont().setName("a" + times(20, face));
    s.getStyle("A2").getNumberFormat().setFormatCode("\"" + times(253, "x") + "\"");
    s.getStyle("A3").getNumberFormat().setFormatCode("\"" + times(254, "x") + "\"");
    DataValidation validation = DataValidation::whole(1, 9);
    validation.errorTitle = times(40, "a");
    validation.error = times(300, "b");
    validation.promptTitle = times(40, "ö");
    validation.prompt = times(300, "ş");
    s.addDataValidation("A1", validation);
    s.setHyperlink("A1", {"https://example.com/" + times(2059, "x"), ""});
    s.setHyperlink("A2", {"https://example.com/" + times(2060, "x"), ""});
    s.setHyperlink("A3", {"https://example.com/", times(300, "t")});
    HeaderFooter& h = s.getHeaderFooter();
    h.oddHeader = times(253, "h") + "&P";
    h.oddFooter = times(250, "f") + "&\"Arial,Bold\"text";
    PageMargins& m = s.getPageMargins();
    m.left = std::nan("");
    m.right = 100;
    m.top = -1;
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls}) {
        const auto back = reload(wb, format);
        const Worksheet& r = back->getSheet(0);
        EQUAL(r.findCell("A1")->getStyle().font.name, "a" + times(15, face));
        EQUAL(r.findCell("A2")->getStyle().numberFormat, "\"" + times(253, "x") + "\"");
        EQUAL(r.findCell("A3")->getStyle().numberFormat, "General");
        const DataValidation& v = r.getDataValidations().at(0).second;
        CHECK(v.errorTitle == times(32, "a") && v.error == times(255, "b"));
        CHECK(v.promptTitle == times(32, "ö") && v.prompt == times(255, "ş"));
        EQUAL(r.getHyperlinks().size(), 2);
        EQUAL(r.getHyperlinks().at(CellAddress::parse("A3")).tooltip, times(255, "t"));
        EQUAL(r.getHeaderFooter().oddHeader, times(253, "h") + "&P");
        EQUAL(r.getHeaderFooter().oddFooter, times(250, "f"));
    }
    h.oddHeader = times(254, "h") + "&P";
    h.oddFooter = "&\"Arial\"&&" + times(300, "f");
    s.addConditionalRule("A1", ConditionalRule::expression("A1>1", {}));
    DifferentialStyle style;
    style.numberFormat = "\"" + times(254, "x") + "\"";
    s.addConditionalRule("A2", ConditionalRule::expression("A2>1", style));
    const auto xlsx = reload(wb, FileFormat::Xlsx);
    const Worksheet& r = xlsx->getSheet(0);
    EQUAL(r.getHeaderFooter().oddHeader, times(254, "h"));
    EQUAL(r.getHeaderFooter().oddFooter, "&\"Arial\"&&" + times(245, "f"));
    CHECK(r.getPageMargins().left == 0 && r.getPageMargins().right == 48.99 && r.getPageMargins().top == 0);
    CHECK(!r.getConditionalFormats().at(1).rules.at(0).style.numberFormat);
    // A sheet whose only link is not written
    Workbook link;
    link.getActiveSheet().setHyperlink("A1", {"https://example.com/" + times(2060, "x"), ""});
    CHECK(reload(link, FileFormat::Xlsx)->getSheet(0).getHyperlinks().empty());
}

TEST(xls_limits) {
    Workbook wb;
    wb.getActiveSheet().setCellValue("IW1", 1);
    THROWS(IOFactory::createWriter(wb, "Xls")->saveToMemory(), WriterException);
    Workbook rows;
    rows.getActiveSheet().setCellValue("A65537", 1);
    THROWS(IOFactory::createWriter(rows, "Excel5")->saveToMemory(), WriterException);
}

TEST(files_of_other_programs) {
    // A file produced with xlsxwriter, and the xls and ods that LibreOffice made from it.
    for (const char* name : {"xlsxwriter.xlsx", "libreoffice.xls", "libreoffice.ods"}) {
        const std::string file = check::data(name);
        const auto wb = IOFactory::createReader(IOFactory::identifyData(file))->loadFromMemory(file);
        const Worksheet& s = wb->getSheet(0);
        EQUAL(s.getTitle(), "One");
        EQUAL(wb->getSheet(1).getTitle(), "Zwei'te & <x>");
        EQUAL(s.findCell("F1")->getValue(), "ñüśîöç");
        EQUAL(s.findCell("A3")->getValue().toString(), "=SUM(B1:C1)");
        EQUAL(s.findCell("A3")->getOldCalculatedValue(), 3.5);
        EQUAL(s.findCell("A2")->getFormattedValue(), "1,234.50 €");
        CHECK(s.findCell("A2")->getStyle().font.bold);
        EQUAL(s.findCell("A2")->getStyle().fill.startColor.toHex(), "FFFFCC00");
        EQUAL(s.findCell("A4")->getFormattedValue(), "23.12.2026 14:30");
        EQUAL(s.findCell("A5")->getValue().toString(), "plain bold end");
        EQUAL(s.findCell("A6")->getCalculatedValue(), 2);
        EQUAL(s.getMergedCells().at(0).toString(), "C3:E4");
        EQUAL(s.getHyperlinks().at(CellAddress::parse("A9")).url, "https://example.com/é?x=1");
        EQUAL(s.getHyperlinks().at(CellAddress::parse("A10")).url, "sheet://'Zwei''te & <x>'!B2");
        EQUAL(s.getComments().at(CellAddress::parse("B2")).text.plainText(), "Comment text");
        EQUAL(s.getDrawings().size(), 1);
        EQUAL(s.getAutoFilter()->range.toString(), "A1:F1");
        EQUAL(wb->getDefinedName("Name")->formula, "One!$B$1:$C$1");
    }
}

TEST(phpspreadsheet_files) {
    for (const char* name : {"phpspreadsheet.xlsx", "phpspreadsheet.xls", "phpspreadsheet.ods"}) {
        const std::string file = check::data(name);
        const auto wb = IOFactory::createReader(IOFactory::identifyData(file))->loadFromMemory(file);
        const Worksheet& s = wb->getSheet(0);
        EQUAL(s.getTitle(), "Résumé 2026");
        EQUAL(s.findCell("B4")->getCalculatedValue(), 1184.5);
        if (std::string(name) != "phpspreadsheet.ods") {  // the ODS writer does not store the number formats
            EQUAL(s.findCell("B3")->getFormattedValue(), "-50.00 €");
            EQUAL(s.findCell("C3")->getFormattedValue(), "24.12.2026 18:00");
        }
        EQUAL(s.findCell("D2")->getFormattedValue(), "12.5%");
        EQUAL(s.findCell("A6")->getValue(), "00123");
        EQUAL(s.findCell("A9")->getCalculatedValue(), "plus");
        EQUAL(s.findCell("A10")->getOldCalculatedValue(), "aMálaga-Łódź");
        const Style& header = s.findCell("A1")->getStyle();
        CHECK(header.font.bold);
        EQUAL(header.font.name, "Arial");
        EQUAL(header.font.size, 14);
        EQUAL(header.fill.startColor.toHex(), "FF336699");
        EQUAL(header.borders.top.color.toHex(), "FFFF0000");
        EQUAL(header.alignment.textRotation, -30);
        EQUAL(s.getHyperlinks().at(CellAddress::parse("A2")).url, "https://example.com/señal");
        EQUAL(s.getMergedCells().at(0).toString(), "F1:H3");
        EQUAL(s.getFreezePane()->toString(), "B2");
        EQUAL(s.getDrawings().size(), 1);
        EQUAL(wb->getSheet(1).findCell("A1")->getCalculatedValue(), 2369);
        EQUAL(wb->getSheet(1).findCell("A2")->getCalculatedValue(), 1184.5);
        EQUAL(wb->getProperties().creator, "José");
    }
}

TEST(writing_to_disk) {
    const auto folder = std::filesystem::temp_directory_path() / "sharpexcel-test";
    std::filesystem::create_directories(folder);
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", "Hello");
    for (const char* extension : {"xlsx", "xls", "ods", "csv"}) {
        const auto path = folder / (std::string("sample.") + extension);
        IOFactory::save(wb, path);
        EQUAL(IOFactory::load(path)->getActiveSheet().getCell("A1").getValue(), "Hello");
    }
    std::ostringstream stream;
    IOFactory::createWriter(wb, FileFormat::Csv)->save(stream);
    EQUAL(stream.str(), "Hello\r\n");
    stream.setstate(std::ios::badbit);
    THROWS(IOFactory::createWriter(wb, FileFormat::Csv)->save(stream), WriterException);
    EQUAL(XlsxReader().load(folder / "sample.xlsx")->getActiveSheet().getCell("A1").getValue(), "Hello");
    for (const char* extension : {"xlsx", "xls", "ods", "csv"}) {
        const auto path = folder / (std::string("sample.") + extension);
        EQUAL(IOFactory::createReaderForFile(path)->listWorksheetNames(path).at(0), "Sheet1");
    }
    {
        std::ofstream(folder / "noise.xlsx", std::ios::binary) << "\x01\x02\x03";
    }
    THROWS(IOFactory::createReaderForFile(folder / "noise.xlsx"), ReaderException);
    THROWS(IOFactory::load(folder / "noise.xlsx"), ReaderException);
    // The content decides: a file with the wrong extension opens too.
    std::filesystem::rename(folder / "sample.xls", folder / "wrong.xlsx");
    EQUAL(IOFactory::identify(folder / "wrong.xlsx"), FileFormat::Xls);
    EQUAL(IOFactory::load(folder / "wrong.xlsx")->getActiveSheet().getCell("A1").getValue(), "Hello");
    std::filesystem::remove_all(folder);
    THROWS(IOFactory::load(folder / "missing.xlsx"), ReaderException);
    THROWS(IOFactory::save(wb, folder / "file.unknown"), Exception);
    THROWS(IOFactory::save(wb, folder / "macros.xlsm"), WriterException);
    THROWS(IOFactory::save(wb, folder / "no folder" / "file.xlsx"), WriterException);
    THROWS(IOFactory::createWriter(wb, "PDF"), WriterException);
    THROWS(IOFactory::createWriter(wb, FileFormat::Unknown), WriterException);
    THROWS(IOFactory::createReader("PDF"), ReaderException);
    THROWS(IOFactory::createReader(FileFormat::Unknown), ReaderException);
    THROWS(IOFactory::createReader(FileFormat::Html), ReaderException);
}

TEST(xls_split_picture_store) {
    // Excel splits a large picture store into several 0x00EB records, before any CONTINUE.
    std::string image = "\x89PNG\r\n\x1a\n";
    image += std::string("\x00\x00\x00\x0DIHDR\x00\x00\x00\x10\x00\x00\x00\x10\x08\x02\x00\x00\x00", 21);
    for (int i = 0; i < 30000; ++i) image += static_cast<char>(i * 7);
    Workbook wb;
    wb.getActiveSheet().addDrawing(Drawing::fromMemory(image));
    std::string file = XlsWriter(wb).saveToMemory();
    const std::size_t at = file.find(std::string("\xEB\x00\x20\x20", 4));
    CHECK(at != std::string::npos);
    const std::size_t next = at + 4 + 8224;
    EQUAL(static_cast<int>(file.at(next)), 0x3C);
    file[next] = '\xEB';
    const auto read = XlsReader().loadFromMemory(file);
    EQUAL(read->getActiveSheet().getDrawings().size(), 1);
    CHECK(read->getActiveSheet().getDrawings().front().data == image);
}

TEST(xls_invalid_page_setup) {
    // Bit 4 in the SETUP record: paper, scale and orientation were never set; the values in the record must not
    // be read.
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", 1);
    wb.getActiveSheet().getPageSetup().setOrientation(Orientation::Landscape).setScale(50);
    std::string file = XlsWriter(wb).saveToMemory();
    EQUAL(XlsReader().loadFromMemory(file)->getActiveSheet().getPageSetup().scale, 50);
    const std::size_t at = file.find(std::string("\xA1\x00\x22\x00", 4));
    CHECK(at != std::string::npos);
    file[at + 4 + 10] = static_cast<char>(file[at + 4 + 10] | 4);
    const auto read = XlsReader().loadFromMemory(file);
    EQUAL(read->getActiveSheet().getPageSetup().scale, 100);
    CHECK(read->getActiveSheet().getPageSetup().orientation == Orientation::Default);
}

TEST(xls_document_properties) {
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", 1);
    wb.getProperties().setCategory("Sales").setCompany("Müller & Söhne").setManager("José").setTitle("Report");
    wb.getProperties()
        .setCustomProperty("Customer", std::string("Ñ-1"))
        .setCustomProperty("Quantity", 42.0)
        .setCustomProperty("Rate", 0.25)
        .setCustomProperty("Approved", false)
        .setCustomProperty("Date", DateProperty{1766534400})
        .setCustomProperty("Empty", std::string());
    const auto back = reload(wb, FileFormat::Xls);
    const DocumentProperties& p = back->getProperties();
    EQUAL(p.title, "Report");
    EQUAL(p.category, "Sales");
    EQUAL(p.company, "Müller & Söhne");
    EQUAL(p.manager, "José");
    EQUAL(p.custom.size(), 6);
    EQUAL(std::get<std::string>(p.custom.at("Customer")), "Ñ-1");
    EQUAL(std::get<double>(p.custom.at("Quantity")), 42);
    EQUAL(std::get<double>(p.custom.at("Rate")), 0.25);
    EQUAL(std::get<bool>(p.custom.at("Approved")), false);
    EQUAL(std::get<DateProperty>(p.custom.at("Date")).timestamp, 1766534400);
    EQUAL(std::get<std::string>(p.custom.at("Empty")), "");
}

TEST(binary_data_is_not_taken_for_csv) {
    // A half-downloaded xlsx, or a PDF uploaded by mistake, must not be read as a CSV full of garbage cells.
    for (const std::string& data : {std::string("PK\x03\x04half"), std::string("%PDF-1.7\n%text"),
             std::string("\x89PNG\r\n\x1a\ndata"), std::string("a,b\x01")})
        EQUAL(IOFactory::identifyData(data), FileFormat::Unknown);
    for (const std::string& data : {std::string("a,b\n1,2"), std::string("Ğ;ü\r\n"), std::string("a\tb\f\n1\t2\x1a"),
             std::string("\xEF\xBB\xBF"
                         "a,b")})
        EQUAL(IOFactory::identifyData(data), FileFormat::Csv);
    for (const char* data : {"<!DOCTYPE HTML><p>", " <html>", "<TABLE>"})
        EQUAL(IOFactory::identifyData(data), FileFormat::Html);
    EQUAL(IOFactory::identifyData(""), FileFormat::Unknown);
    EQUAL(IOFactory::identifyData(std::string("\x09\x08\x10\0\0\x06\x05\0\0", 9)), FileFormat::Xls);
    EQUAL(IOFactory::identifyData("\xFF\xFE" + std::string("a\0", 2)), FileFormat::Csv);
    // Containers of other programs
    zip::ZipWriter archive;
    archive.add("word/document.xml", "<w/>");
    EQUAL(IOFactory::identifyData(archive.finish()), FileFormat::Unknown);
    EQUAL(IOFactory::identifyData(ole::write({{"WordDocument", "x"}})), FileFormat::Unknown);
    EQUAL(IOFactory::identifyData(ole::write({{"EncryptedPackage", "x"}})), FileFormat::Xlsx);
}

TEST(kinds_of_pictures) {
    const std::pair<std::string, const char*> cases[] = {{"\x89PNG", "png"}, {"\xFF\xD8\xFF", "jpeg"},
        {"GIF89a", "gif"}, {"BM", "bmp"}, {"RIFF1234WEBP", "webp"}, {std::string("II*\0", 4), "tiff"},
        {std::string("MM\0*", 4), "tiff"}, {std::string("\x01\0\0\0", 4) + std::string(36, '\0') + " EMF", "emf"},
        {"\xD7\xCD\xC6\x9A", "wmf"}, {"other", "svg"}};
    for (const auto& [data, extension] : cases) EQUAL(io::imageExtension(data, "folder/name.svg"), extension);
    for (const char* path : {"noextension", "x.verylong", "x.p<p", "x."})
        EQUAL(io::imageExtension("other", path), "bin");
}
