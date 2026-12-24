// Dosya biçimleri: yaz → oku karşılaştırması ve başka programların ürettiği dosyalar.
#include <filesystem>
#include <functional>

#include "check.hpp"
#include "util/text.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

/// 1×1 piksel PNG
const std::string kPng("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x01\0\0\0\x01\x08\x02\0\0\0\x90wS\xde\0\0\0\x0cIDATx\x9c" "c\xf8\xcf\xc0\0\0\x03\x01\x01\0\xc9\xfe\x92\xef\0\0\0\0IEND\xae" "B`\x82", 69);

void fill(Workbook& wb) {
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Satış & Gelir");
    s.fromArray({{"Ürün", "Adet", "Fiyat", "Tutar"}, {"Çay", 3, 12.5, "=B2*C2"}, {"Şeker", 10, 4.25, "=B3*C3"}, {"Toplam", nullptr, nullptr, "=SUM(D2:D3)"}});
    s.setCellValue("A6", true).setCellValue("A7", ErrorCode::NA).setCellValue("A8", 1e-10).setCellValue("A9", "  boşluklu  ").setCellValue("A10", "iki\nsatır");
    s.setCellValue("A11", "=\"a\"&\"b\"").setCellValue("A12", "=1/0").setCellValue("A13", Date::toSerial(2026, 12, 23, 14, 30)).setCellValue("A14", 0.75);
    s.setCellValueExplicit("A15", "=metin", DataType::String);
    s.getStyle("A15").setQuotePrefix();
    s.getStyle("A13").getNumberFormat().setFormatCode("dd.mm.yyyy hh:mm");
    s.getStyle("A14").getNumberFormat().setFormatCode("hh:mm");
    RichText rich;
    rich.addText("düz ");
    Font& bold = rich.addRun("kalın");
    bold.bold = true;
    bold.color = Color("C00000");
    s.setCellValue("B6", rich);
    s.setArrayFormula("F2:F3", "=B2:B3*2");

    auto header = s.getStyle("A1:D1");
    header.getFont().setName("Arial").setSize(12).setBold().setItalic().setUnderline().setColor("FFFFFF");
    header.getFill().setSolid("1F4E78");
    header.getAlignment().setHorizontal(HorizontalAlignment::Center).setVertical(VerticalAlignment::Center).setWrapText();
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
    s.setHyperlink("A3", {"sheet://'Diğer Sayfa'!B2"});
    s.getComment("B2") = Comment("Yorum\nmetni", "Ayşe");
    s.addDrawing(Drawing::fromMemory(kPng)).setCoordinates("H3").setOffset(4, 6).setSize(80, 40).setName("Logo");
    s.setAutoFilter("A1:D3");
    s.getPageSetup().setPrintArea("A1:F20");
    s.zoomScale = 90;

    Worksheet& other = wb.createSheet("Diğer Sayfa");
    other.setCellValue("B2", "='Satış & Gelir'!D4*KDV");
    other.showGridlines = false;
    wb.createSheet("Gizli").setSheetState(SheetState::Hidden);
    wb.addDefinedName({"KDV", "0.2"});
    wb.addNamedRange("Tutarlar", s, "D2:D3");
    wb.getProperties().setTitle("Başlık").setCreator("Test");
}

/// Üç biçimin de koruması gereken her şey.
void verifyCommon(const Workbook& wb, bool styles = true) {
    EQUAL(wb.getSheetCount(), 3);
    EQUAL(wb.getSheet(0).getTitle(), "Satış & Gelir");
    const Worksheet& s = wb.getSheet(0);
    const auto value = [&](const char* c) { return s.findCell(c) ? s.findCell(c)->getOldCalculatedValue() : CellValue(); };
    EQUAL(value("A2"), "Çay");
    EQUAL(value("C3"), 4.25);
    EQUAL(s.findCell("D4")->getValue().toString(), "=SUM(D2:D3)");
    EQUAL(value("D4"), 80);
    EQUAL(value("A6"), true);
    EQUAL(value("A7"), ErrorCode::NA);
    EQUAL(value("A8"), 1e-10);
    EQUAL(value("A9"), "  boşluklu  ");
    EQUAL(value("A10"), "iki\nsatır");
    EQUAL(value("A11"), "ab");
    EQUAL(value("A12"), ErrorCode::Div0);
    NEAR(value("A13").toNumber(), Date::toSerial(2026, 12, 23, 14, 30));
    EQUAL(value("A14"), 0.75);
    EQUAL(value("A15"), "=metin");
    CHECK(!s.findCell("A15")->isFormula());
    EQUAL(value("F3"), 20);
    EQUAL(s.findCell("B6")->getValue().toString(), "düz kalın");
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
    check::near(__FILE__, __LINE__, "A genişliği", s.getColumnDimensions().at(1).width, 24.7109375, 0.01);
    CHECK(!s.getColumnDimensions().at(5).visible);
    EQUAL(s.getRowDimensions().at(1).height, 30);
    CHECK(!s.getRowDimensions().at(9).visible);
    EQUAL(s.getMergedCells().size(), 1);
    EQUAL(s.getMergedCells().at(0).toString(), "A16:C17");
    EQUAL(s.getFreezePane()->toString(), "B2");
    EQUAL(s.getHyperlinks().at(CellAddress::parse("A2")).url, "https://example.com/?a=1&b=2");
    EQUAL(s.getHyperlinks().at(CellAddress::parse("A3")).url, "sheet://'Diğer Sayfa'!B2");
    EQUAL(s.getComments().at(CellAddress::parse("B2")).text.plainText(), "Yorum\nmetni");
    EQUAL(s.getComments().at(CellAddress::parse("B2")).author, "Ayşe");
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
    EQUAL(wb.getDefinedName("KDV")->formula, "0.2");
    EQUAL(wb.getDefinedName("Tutarlar")->formula, "'Satış & Gelir'!$D$2:$D$3");
    EQUAL(wb.getProperties().title, "Başlık");
    EQUAL(wb.getProperties().creator, "Test");
}

/// Yaz, oku, denetle; sonra okunanı bir kez daha yazıp okuyarak kaybın birikmediğini gör.
void roundTrip(FileFormat format) {
    Workbook wb;
    fill(wb);
    const std::string file = IOFactory::createWriter(wb, format)->saveToMemory();
    EQUAL(IOFactory::identifyData(file), format);
    const auto once = IOFactory::createReader(format)->loadFromMemory(file);
    verifyCommon(*once);
    const auto twice = IOFactory::createReader(format)->loadFromMemory(IOFactory::createWriter(*once, format)->saveToMemory());
    verifyCommon(*twice);

    auto dataOnly = IOFactory::createReader(format);
    dataOnly->setReadDataOnly();
    const auto values = dataOnly->loadFromMemory(file);
    verifyCommon(*values, false);
    CHECK(!values->getSheet(0).findCell("A1")->getStyle().font.bold);

    auto partial = IOFactory::createReader(format);
    partial->setLoadSheetsOnly({"Satış & Gelir"}).setReadFilter([](std::uint32_t, std::uint32_t row, const std::string&) { return row <= 2; });
    const auto part = partial->loadFromMemory(file);
    EQUAL(part->getSheetCount(), 1);
    CHECK(part->getSheet(0).findCell("A2") && !part->getSheet(0).findCell("A3"));

    const auto names = IOFactory::createReader(format)->listWorksheetNamesFromMemory(file);
    EQUAL(names.size(), 3);
    EQUAL(names.at(1), "Diğer Sayfa");
}

std::unique_ptr<Workbook> reload(Workbook& wb, FileFormat format) {
    return IOFactory::createReader(format)->loadFromMemory(IOFactory::createWriter(wb, format)->saveToMemory());
}

}  // namespace

TEST(xlsx_gidis_donus) { roundTrip(FileFormat::Xlsx); }
TEST(xls_gidis_donus) { roundTrip(FileFormat::Xls); }
TEST(ods_gidis_donus) { roundTrip(FileFormat::Ods); }

TEST(dogrulama_ve_kosullu_bicim) {
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls}) {
        Workbook wb;
        Worksheet& s = wb.getActiveSheet();
        DataValidation list = DataValidation::list({"Evet", "Hayır"});
        list.errorTitle = "Hata";
        list.error = "Listeden seçin";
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
        EQUAL(r.getDataValidations().at(0).second.formula1, "\"Evet,Hayır\"");
        EQUAL(r.getDataValidations().at(0).second.error, "Listeden seçin");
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

TEST(xlsx_ozel_alanlar) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"Ay", "Satış"}, {"Ocak", 5}, {"Şubat", 8}});
    Chart chart(ChartType::LineMarkers, "Aylık");
    chart.addSeries({"Sheet1!$B$1", "Sheet1!$A$2:$A$3", "Sheet1!$B$2:$B$3", Color("C00000")}).setPosition("D2", "J15");
    chart.xAxisTitle = "Ay";
    chart.showValues = true;
    s.addChart(chart);
    s.addConditionalRule("B2:B3", ConditionalRule::colorScale("F8696B", "FFEB84", "63BE7B"));
    s.addConditionalRule("B2:B3", ConditionalRule::dataBar("638EC6"));
    s.addConditionalRule("B2:B3", ConditionalRule::icons("3Arrows"));
    s.getStyle("A1").getFill().setFillType(FillType::GradientLinear).setStartColor("FFFFFF").setEndColor("0070C0").setRotation(90);
    s.getProtection().setSheet().setPassword("gizli");
    s.tabColor = Color("00B050");
    s.addRowBreak(10);
    s.getHeaderFooter().setOddHeader("&C&A").setOddFooter("&RSayfa &P / &N");
    s.getPageSetup().setOrientation(Orientation::Landscape).setPaperSize(PaperSize::A4).setFitToWidth(1).setFitToHeight(0).setRowsToRepeatAtTop(1, 2);
    s.getRowDimension(2).setOutlineLevel(1);
    wb.getProperties().setCustomProperty("Proje", std::string("SharpExcel")).setCustomProperty("Sürüm", 3.0).setCustomProperty("Onay", true);
    const auto back = reload(wb, FileFormat::Xlsx);
    const Worksheet& r = back->getSheet(0);
    EQUAL(r.getCharts().size(), 1);
    EQUAL(r.getCharts().at(0).type, ChartType::LineMarkers);
    EQUAL(r.getCharts().at(0).title, "Aylık");
    EQUAL(r.getCharts().at(0).series.at(0).values, "Sheet1!$B$2:$B$3");
    EQUAL(r.getCharts().at(0).topLeft.toString(), "D2");
    std::size_t rules = 0;
    for (const ConditionalFormat& f : r.getConditionalFormats()) rules += f.rules.size();
    EQUAL(rules, 3);
    EQUAL(r.findCell("A1")->getStyle().fill.type, FillType::GradientLinear);
    CHECK(r.getProtection().enabled);
    EQUAL(r.getProtection().passwordHash, "C714");
    EQUAL(r.tabColor->toHex(), "FF00B050");
    EQUAL(r.rowBreaks.at(0), 10);
    EQUAL(r.getHeaderFooter().oddFooter, "&RSayfa &P / &N");
    EQUAL(r.getPageSetup().orientation, Orientation::Landscape);
    EQUAL(r.getPageSetup().fitToHeight, 0);
    EQUAL(r.getPageSetup().repeatRows->second, 2);
    EQUAL(r.getRowDimensions().at(2).outlineLevel, 1);
    EQUAL(std::get<std::string>(back->getProperties().custom.at("Proje")), "SharpExcel");
    EQUAL(std::get<double>(back->getProperties().custom.at("Sürüm")), 3);
    EQUAL(std::get<bool>(back->getProperties().custom.at("Onay")), true);
}

TEST(xlsx_tam_sutun_basvurulari) {
    // Şema ref/sqref içinde "A:A" biçimine izin vermez; Excel böyle dosyayı bozuk sayar.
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

TEST(xlsx_uc_boyutlu_ve_karma_grafik) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2}, {3, 4}});
    s.addChart(Chart(ChartType::Bar, "Çubuk").addSeries({"a", "", "Sheet1!$A$1:$A$2"}));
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
    const auto combined = edited("</c:barChart>", "</c:barChart><c:lineChart><c:grouping val=\"stacked\"/><c:ser><c:val><c:numRef><c:f>Sheet1!$B$1:$B$2</c:f></c:numRef></c:val></c:ser></c:lineChart>");
    EQUAL(combined->getSheet(0).getCharts().at(0).type, ChartType::Bar);
    EQUAL(combined->getSheet(0).getCharts().at(0).series.size(), 2);
}

TEST(dis_baglanti) {
    // Bağlantı parçası varsa aynen taşınır; yoksa Excel dosyayı bozuk sayacağı için yalnızca sonuç yazılır.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Formula f("[1]Sayfa1!A1*2");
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
        if (name == "xl/workbook.xml") part = text::replaceAll(part, "<calcPr", "<externalReferences><externalReference r:id=\"rId99\"/></externalReferences><calcPr");
        if (name == "xl/_rels/workbook.xml.rels")
            part = text::replaceAll(part, "</Relationships>", "<Relationship Id=\"rId99\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/externalLink\" Target=\"externalLinks/externalLink1.xml\"/></Relationships>");
        if (name == "xl/worksheets/sheet1.xml") part = text::replaceAll(part, "<f>1</f><v>1</v>", "<f>[1]Sayfa1!A1</f><v>7</v>");
        linked.add(name, part);
    }
    linked.add("xl/externalLinks/externalLink1.xml", "<externalLink><externalBook r:id=\"rId1\"/></externalLink>");
    linked.add("xl/externalLinks/_rels/externalLink1.xml.rels", "<Relationships><Relationship Id=\"rId1\" Type=\"x/externalLinkPath\" Target=\"diger.xlsx\" TargetMode=\"External\"/></Relationships>");
    const auto opened = XlsxReader().loadFromMemory(linked.finish());
    EQUAL(opened->getSheet(0).getCell("A1").getValue().toString(), "=[1]Sayfa1!A1");
    EQUAL(opened->getSheet(0).getCell("A1").getCalculatedValue(), 7);
    const std::string saved = IOFactory::createWriter(*opened, "Xlsx")->saveToMemory();
    const zip::ZipReader archive(saved);
    CHECK(archive.read("xl/externalLinks/_rels/externalLink1.xml.rels").find("diger.xlsx") != std::string::npos);
    CHECK(archive.read("xl/workbook.xml").find("<externalReference r:id=") != std::string::npos);
    CHECK(archive.read("xl/worksheets/sheet1.xml").find("<f>[1]Sayfa1!A1</f>") != std::string::npos);
    // Başka kitaba kopyalanan sayfada numara anlamını yitirir: değer taşınır.
    Workbook other;
    EQUAL(other.copySheet(opened->getSheet(0), "Kopya").getCell("A1").getValue(), 7);
}

TEST(tarih_1904) {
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

TEST(xls_sinirlari) {
    Workbook wb;
    wb.getActiveSheet().setCellValue("IW1", 1);
    THROWS(IOFactory::createWriter(wb, "Xls")->saveToMemory(), WriterException);
    Workbook rows;
    rows.getActiveSheet().setCellValue("A65537", 1);
    THROWS(IOFactory::createWriter(rows, "Excel5")->saveToMemory(), WriterException);
}

TEST(diger_programlarin_dosyalari) {
    // xlsxwriter ile üretilen dosya ve LibreOffice'in ondan ürettiği xls ile ods.
    for (const char* name : {"xlsxwriter.xlsx", "libreoffice.xls", "libreoffice.ods"}) {
        const std::string file = check::data(name);
        const auto wb = IOFactory::createReader(IOFactory::identifyData(file))->loadFromMemory(file);
        const Worksheet& s = wb->getSheet(0);
        EQUAL(s.getTitle(), "Bir");
        EQUAL(wb->getSheet(1).getTitle(), "İki'nci & <x>");
        EQUAL(s.findCell("F1")->getValue(), "ğüşiöç");
        EQUAL(s.findCell("A3")->getValue().toString(), "=SUM(B1:C1)");
        EQUAL(s.findCell("A3")->getOldCalculatedValue(), 3.5);
        EQUAL(s.findCell("A2")->getFormattedValue(), "1,234.50 ₺");
        CHECK(s.findCell("A2")->getStyle().font.bold);
        EQUAL(s.findCell("A2")->getStyle().fill.startColor.toHex(), "FFFFCC00");
        EQUAL(s.findCell("A4")->getFormattedValue(), "23.12.2026 14:30");
        EQUAL(s.findCell("A5")->getValue().toString(), "düz kalın son");
        EQUAL(s.findCell("A6")->getCalculatedValue(), 2);
        EQUAL(s.getMergedCells().at(0).toString(), "C3:E4");
        EQUAL(s.getHyperlinks().at(CellAddress::parse("A9")).url, "https://example.com/ş?x=1");
        EQUAL(s.getHyperlinks().at(CellAddress::parse("A10")).url, "sheet://'İki''nci & <x>'!B2");
        EQUAL(s.getComments().at(CellAddress::parse("B2")).text.plainText(), "Yorum metni");
        EQUAL(s.getDrawings().size(), 1);
        EQUAL(s.getAutoFilter()->range.toString(), "A1:F1");
        EQUAL(wb->getDefinedName("Ad")->formula, "Bir!$B$1:$C$1");
    }
}

TEST(phpspreadsheet_dosyalari) {
    for (const char* name : {"phpspreadsheet.xlsx", "phpspreadsheet.xls", "phpspreadsheet.ods"}) {
        const std::string file = check::data(name);
        const auto wb = IOFactory::createReader(IOFactory::identifyData(file))->loadFromMemory(file);
        const Worksheet& s = wb->getSheet(0);
        EQUAL(s.getTitle(), "Şube Raporu");
        EQUAL(s.findCell("B4")->getCalculatedValue(), 1184.5);
        if (std::string(name) != "phpspreadsheet.ods") {  // ODS yazıcısı sayı biçimlerini saklamıyor
            EQUAL(s.findCell("B3")->getFormattedValue(), "-50.00 ₺");
            EQUAL(s.findCell("C3")->getFormattedValue(), "24.12.2026 18:00");
        }
        EQUAL(s.findCell("D2")->getFormattedValue(), "12.5%");
        EQUAL(s.findCell("A6")->getValue(), "00123");
        EQUAL(s.findCell("A9")->getCalculatedValue(), "artı");
        EQUAL(s.findCell("A10")->getOldCalculatedValue(), "aİzmir-Muğla");
        const Style& header = s.findCell("A1")->getStyle();
        CHECK(header.font.bold);
        EQUAL(header.font.name, "Arial");
        EQUAL(header.font.size, 14);
        EQUAL(header.fill.startColor.toHex(), "FF336699");
        EQUAL(header.borders.top.color.toHex(), "FFFF0000");
        EQUAL(header.alignment.textRotation, -30);
        EQUAL(s.getHyperlinks().at(CellAddress::parse("A2")).url, "https://example.com/şube");
        EQUAL(s.getMergedCells().at(0).toString(), "F1:H3");
        EQUAL(s.getFreezePane()->toString(), "B2");
        EQUAL(s.getDrawings().size(), 1);
        EQUAL(wb->getSheet(1).findCell("A1")->getCalculatedValue(), 2369);
        EQUAL(wb->getSheet(1).findCell("A2")->getCalculatedValue(), 1184.5);
        EQUAL(wb->getProperties().creator, "Ayşe");
    }
}

TEST(diske_yazma) {
    const auto folder = std::filesystem::temp_directory_path() / "sharpexcel-testi";
    std::filesystem::create_directories(folder);
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", "Merhaba");
    for (const char* extension : {"xlsx", "xls", "ods", "csv"}) {
        const auto path = folder / (std::string("deneme.") + extension);
        IOFactory::save(wb, path);
        EQUAL(IOFactory::load(path)->getActiveSheet().getCell("A1").getValue(), "Merhaba");
    }
    // İçerik esas alınır: uzantısı yanlış dosya da açılır.
    std::filesystem::rename(folder / "deneme.xls", folder / "yanlis.xlsx");
    EQUAL(IOFactory::identify(folder / "yanlis.xlsx"), FileFormat::Xls);
    EQUAL(IOFactory::load(folder / "yanlis.xlsx")->getActiveSheet().getCell("A1").getValue(), "Merhaba");
    std::filesystem::remove_all(folder);
    THROWS(IOFactory::load(folder / "yok.xlsx"), ReaderException);
    THROWS(IOFactory::save(wb, folder / "dosya.bilinmeyen"), Exception);
    THROWS(IOFactory::save(wb, folder / "makrolu.xlsm"), WriterException);
    THROWS(IOFactory::createWriter(wb, "PDF"), Exception);
}

TEST(xls_bolunmus_resim_deposu) {
    // Excel büyük resim deposunu CONTINUE'dan önce birden çok 0x00EB kaydına böler.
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

TEST(xls_gecersiz_sayfa_yapisi) {
    // SETUP kaydında 4 biti: kâğıt, ölçek ve yön hiç ayarlanmamış; kayıttaki değerler okunmamalı.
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

TEST(xls_belge_ozellikleri) {
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", 1);
    wb.getProperties().setCategory("Satış").setCompany("Örnek A.Ş.").setManager("Ayşe").setTitle("Rapor");
    wb.getProperties().setCustomProperty("Müşteri", std::string("Ğ-1")).setCustomProperty("Adet", 42.0).setCustomProperty("Oran", 0.25)
        .setCustomProperty("Onay", false).setCustomProperty("Tarih", DateProperty{1766534400}).setCustomProperty("Boş", std::string());
    const auto back = reload(wb, FileFormat::Xls);
    const DocumentProperties& p = back->getProperties();
    EQUAL(p.title, "Rapor");
    EQUAL(p.category, "Satış");
    EQUAL(p.company, "Örnek A.Ş.");
    EQUAL(p.manager, "Ayşe");
    EQUAL(p.custom.size(), 6);
    EQUAL(std::get<std::string>(p.custom.at("Müşteri")), "Ğ-1");
    EQUAL(std::get<double>(p.custom.at("Adet")), 42);
    EQUAL(std::get<double>(p.custom.at("Oran")), 0.25);
    EQUAL(std::get<bool>(p.custom.at("Onay")), false);
    EQUAL(std::get<DateProperty>(p.custom.at("Tarih")).timestamp, 1766534400);
    EQUAL(std::get<std::string>(p.custom.at("Boş")), "");
}

TEST(ikili_veri_csv_sanilmaz) {
    // Yarım inmiş xlsx ya da yanlışlıkla yüklenen PDF, CSV gibi okunup çöp hücreler üretmemeli.
    for (const std::string& data : {std::string("PK\x03\x04yarim"), std::string("%PDF-1.7\n%metin"), std::string("\x89PNG\r\n\x1a\nveri"), std::string("a,b\x01")})
        EQUAL(IOFactory::identifyData(data), FileFormat::Unknown);
    for (const std::string& data : {std::string("a,b\n1,2"), std::string("Ğ;ü\r\n"), std::string("a\tb\f\n1\t2\x1a"), std::string("\xEF\xBB\xBF" "a,b")})
        EQUAL(IOFactory::identifyData(data), FileFormat::Csv);
}
