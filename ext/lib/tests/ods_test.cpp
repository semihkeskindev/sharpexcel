// The ods format in detail: number formats, styles and formulas survive, and files are read that this library does not
// write itself.
#include "check.hpp"
#include "io/ods_formula.hpp"
#include "util/text.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

std::unique_ptr<Workbook> reload(Workbook& wb) {
    return OdsReader().loadFromMemory(IOFactory::createWriter(wb, "Ods")->saveToMemory());
}

/// An ods file with the given styles and tables.
std::string package(const std::string& styles, const std::string& tables,
    const std::vector<std::pair<std::string, std::string>>& parts = {}) {
    zip::ZipWriter out;
    out.add("mimetype", "application/vnd.oasis.opendocument.spreadsheet", false);
    out.add("content.xml",
        "<office:document-content><office:automatic-styles>" + styles +
            "</office:automatic-styles><office:body><office:spreadsheet>" + tables +
            "</office:spreadsheet></office:body></office:document-content>");
    for (const auto& [name, content] : parts) out.add(name, content);
    return out.finish();
}

/// A sheet with the given rows.
std::string table(const std::string& rows, const std::string& attributes = "") {
    return "<table:table table:name=\"Data\" " + attributes + ">" + rows + "</table:table>";
}

std::unique_ptr<Workbook> load(const std::string& styles, const std::string& tables,
    const std::vector<std::pair<std::string, std::string>>& parts = {}) {
    return OdsReader().loadFromMemory(package(styles, tables, parts));
}

}  // namespace

TEST(ods_number_formats) {
    // The code may change; what is displayed must not.
    const char* const codes[] = {"0", "0.00", "#,##0", "#,##0.00", "0%", "0.0%", "0.00E+00", "##0.0E+0", "0.0##E-0",
        "# ?/?", "# ?\?/?\?", "?/?", "0 ?/?", "# ?/8", "\"a\"# ?\?/100\"b\"", "#.##", "0.0##", "0.0?\?", "0000",
        "000-00-0000", "(000) 000-0000", "#-000", "000,000", "0.000,", "#,##0,\"K\"", "0.0,,", "0 \"%\"", "0\"%\"",
        "[Red]0;[Blue]-0;[Green]\"zero\"", "[Yellow]0;[Cyan]-0;[Magenta]0;[White]\"t:\"@", "[Color10]0;[Color53]-0",
        "[>=100]\"big \"0;[<0]\"neg \"0;0.0", "[=1]\"one\";[<>5]0;\"five\"", "[<1]0.00;[<10]0.0;0", "0;\"t:\"@",
        "0;-0;\"t:\"@", "0;-0;;@", "0;(0)", "0.0;;\"-\"", ";;;", "\"\"", "\"a\"@\"b\"", "General\" kg\"",
        "\"only text\"", "$#,##0.00", "#,##0.00 [$€-407]", "_-* #,##0.00_-;-* #,##0.00_-", "yyyy-mm-dd", "dd.mm.yyyy",
        "m/d/yy", "d mmmm yyyy", "ddd, d mmm yy", "dddd", "h:mm", "hh:mm:ss", "h:mm:ss.00", "mm:ss.0", "[h]:mm",
        "[hh]:mm:ss", "[mm]:ss", "[ss]", "h:mm AM/PM", "yyyy-mm-dd hh:mm", "[$-407]dddd, d. mmmm yyyy",
        "[$-41F]d mmmm yyyy", "[$-416]mmmm", "yyyy\"/\"mm"};
    Workbook wb;
    std::uint32_t row = 0;
    for (const char* code : codes) {
        ++row;
        wb.getActiveSheet().setCellValue(1, row, 1).getStyle(1, row).getNumberFormat().setFormatCode(code);
    }
    const auto back = reload(wb);
    row = 0;
    for (const char* code : codes) {
        const std::string after = back->getSheet(0).getCell(1, ++row).getStyle().numberFormat;
        for (const double value :
            {0.0, 1.0, -1.0, 5.0, 0.5, 0.3333, 1234.567, -1234.567, 123456789.0, 46015.5625, 1e-5, 2.125}) {
            const auto expected = NumberFormat::format(value, code), got = NumberFormat::format(value, after);
            check::equal(__FILE__, __LINE__, (std::string(code) + " became " + after).c_str(), got.text, expected.text);
            CHECK(got.color == expected.color);
        }
        check::equal(__FILE__, __LINE__, (std::string(code) + " became " + after).c_str(),
            NumberFormat::format("text", after).text, NumberFormat::format("text", code).text);
    }
}

TEST(ods_follows_the_schema) {
    // Rules of OpenDocument that LibreOffice itself does not insist on
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    std::uint32_t row = 0;
    for (const char* code : {"0 %", "\"a\"\\b0\\c\"d\"\\e", "dd. mm. yyyy", "hh:mm:ss.00\" h\"\\!", "\"x\"\\y@\\z\"!\"",
             "0.0#", "##0.0E-0"})
        s.getStyle(1, ++row).getNumberFormat().setFormatCode(code);
    s.getColumnDimension("B").setWidth(0);
    s.getRowDimension(3).setRowHeight(0);
    const std::string file = IOFactory::createWriter(wb, "Ods")->saveToMemory();
    const std::string xml = zip::ZipReader(file).read("content.xml");
    for (const char* wrong : {"</number:text><number:text>", "\"0in\"", "\"0pt\"", "number:min-decimal-places",
             "number:exponent-interval", "number:forced-exponent-sign"})
        check::equal(__FILE__, __LINE__, wrong, xml.find(wrong) == std::string::npos, true);
    const auto back = OdsReader().loadFromMemory(file);
    const Worksheet& r = back->getSheet(0);
    EQUAL(r.findCell("A1")->getStyle().numberFormat, "0 %");
    EQUAL(r.findCell("A3")->getStyle().numberFormat, "dd. mm. yyyy");
    CHECK(!r.getColumnDimensions().at(2).visible && !r.getRowDimensions().at(3).visible);
}

TEST(ods_number_formats_of_other_programs) {
    const auto code = [](const std::string& styles) {
        return load(
            styles + "<style:style style:name=\"ce1\" style:family=\"table-cell\" style:data-style-name=\"N1\"/>",
            table(
                "<table:table-row><table:table-cell table:style-name=\"ce1\" office:value-type=\"float\" office:value=\"1\"/></table:table-row>"))
            ->getSheet(0)
            .getCell("A1")
            .getStyle()
            .numberFormat;
    };
    const auto number = [&](const std::string& content) {
        return code("<number:number-style style:name=\"N1\">" + content + "</number:number-style>");
    };
    EQUAL(number("<number:number/>"), "General");
    EQUAL(
        number(
            "<number:number number:decimal-places=\"2\" loext:min-decimal-places=\"1\" number:min-integer-digits=\"0\"/>"),
        "#.0#");
    EQUAL(
        number(
            "<number:scientific-number number:decimal-places=\"1\" loext:exponent-interval=\"3\" loext:forced-exponent-sign=\"false\"/>"),
        "##0.0E-00");
    EQUAL(
        number(
            "<number:text>\"q\"</number:text><number:boolean/><number:unknown/><style:text-properties fo:color=\"#010203\"/>"),
        "\"\"\\\"\"q\"\\\"\"\"General");
    EQUAL(
        number(
            "<number:number number:min-integer-digits=\"2\"><number:embedded-text number:position=\"1\">/</number:embedded-text><number:other/></number:number>"),
        "0\"/\"0");
    EQUAL(number(""), "General");
    const auto percentage = [&](const std::string& content) {
        return code("<number:percentage-style style:name=\"N1\">" + content + "</number:percentage-style>");
    };
    EQUAL(percentage("<number:number/>"), "0%");
    EQUAL(percentage("<number:number/><number:text> %</number:text>"), "0 %");
    EQUAL(
        percentage("<number:text>%</number:text><number:number/><number:text>of 100%</number:text>"), "%0\"of 100%\"");
    EQUAL(number("<number:number/><number:text>%</number:text>"), "General\"%\"");
    EQUAL(
        code(
            "<number:currency-style style:name=\"N1\"><number:number number:decimal-places=\"2\" number:min-integer-digits=\"1\" number:grouping=\"true\"/><number:currency-symbol>zł</number:currency-symbol></number:currency-style>"),
        "#,##0.00\"zł\"");
    EQUAL(
        code(
            "<number:date-style style:name=\"N1\" number:language=\"de\" number:country=\"DE\"><number:day number:style=\"long\"/><number:text>.</number:text><number:month number:textual=\"true\"/></number:date-style>"),
        "[$-407]dd.mmm");
    EQUAL(
        code(
            "<number:date-style style:name=\"N1\"><number:day/><number:text>. </number:text><number:month/><number:text>. at </number:text><number:year/></number:date-style>"),
        "d. m\". at \"yy");
    // Conditions beyond those of Excel, and parts that are missing
    EQUAL(
        code(
            "<number:number-style style:name=\"P\"><number:number number:decimal-places=\"1\"/></number:number-style><number:number-style style:name=\"N1\"><number:number number:decimal-places=\"0\"/><style:map style:condition=\"value()!=3\" style:apply-style-name=\"P\"/>"
            "<style:map style:condition=\"value()=1\" style:apply-style-name=\"missing\"/><style:map style:condition=\"value()&lt;2\" style:apply-style-name=\"P\"/><style:map style:condition=\"value()&lt;4\" style:apply-style-name=\"P\"/></number:number-style>"),
        "[<>3]0.0;[<2]0.0;0");
    EQUAL(code("<number:number-style style:name=\"other\"/>"), "General");
    EQUAL(number("<number:text>" + std::string(2000, 'x') + "</number:text>"), "General");
}

TEST(ods_styles) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    using B = BorderStyle;
    for (int i = 0; i <= static_cast<int>(B::SlantDashDot); ++i)
        s.getStyle(1, static_cast<std::uint32_t>(i) + 1).getBorders().getTop().set(static_cast<B>(i), Color::green());
    s.getStyle("B1").getBorders().getDiagonal().set(B::Thin, Color::red());
    s.getStyle("B1").getBorders().setDiagonalDirection(true, false);
    s.getStyle("B2").getBorders().getDiagonal().set(B::Double, Color::blue());
    s.getStyle("B2").getBorders().setDiagonalDirection(false, true);
    s.getStyle("C1")
        .getFont()
        .setBold()
        .setItalic()
        .setUnderline(Underline::DoubleAccounting)
        .setStrikethrough()
        .setSuperscript()
        .setName("Arial")
        .setSize(7.5)
        .setColor(Color::red());
    s.getStyle("C2").getFont().setSubscript().setUnderline(Underline::Single);
    s.getStyle("D1")
        .getAlignment()
        .setHorizontal(HorizontalAlignment::Left)
        .setIndent(3)
        .setVertical(VerticalAlignment::Top)
        .setWrapText()
        .setTextRotation(-30);
    s.getStyle("D2")
        .getAlignment()
        .setHorizontal(HorizontalAlignment::Justify)
        .setVertical(VerticalAlignment::Center)
        .setShrinkToFit()
        .setTextRotation(255);
    s.getStyle("D3").getAlignment().setHorizontal(HorizontalAlignment::Right).setTextRotation(90);
    s.getStyle("D4").getAlignment().setHorizontal(HorizontalAlignment::Center);
    s.getStyle("E1").getProtection().setLocked(false);
    s.getStyle("E2").getProtection().setHidden();
    s.getStyle("E3").getProtection().setLocked(false).setHidden();
    s.getStyle("F1").getFill().setFillType(FillType::DarkGrid).setStartColor(Color::red()).setEndColor(Color::blue());
    Font both;
    both.superscript = both.subscript = true;  // only one is possible
    RichText rich("plain ");
    rich.addRun("both", both);
    s.setCellValue("G1", rich);
    const auto back = reload(wb);
    Worksheet& r = back->getSheet(0);
    const B expected[] = {B::None, B::Thin, B::Medium, B::Dashed, B::Dotted, B::Thick, B::Double, B::Hair,
        B::MediumDashed, B::DashDot, B::MediumDashDot, B::DashDotDot, B::MediumDashDotDot, B::MediumDashDot};
    for (std::uint32_t i = 0; i < std::size(expected); ++i)
        EQUAL(r.getCell(1, i + 1).getStyle().borders.top.style, expected[i]);
    EQUAL(r.getCell("A2").getStyle().borders.top.color.toHex(), "FF00FF00");
    CHECK(r.getCell("B1").getStyle().borders.diagonalUp && !r.getCell("B1").getStyle().borders.diagonalDown);
    CHECK(!r.getCell("B2").getStyle().borders.diagonalUp && r.getCell("B2").getStyle().borders.diagonalDown);
    EQUAL(r.getCell("B2").getStyle().borders.diagonal.style, B::Double);
    Font font = s.getCell("C1").getStyle().font;
    font.underline = Underline::Double;
    CHECK(r.getCell("C1").getStyle().font == font);
    CHECK(r.getCell("C2").getStyle().font == s.getCell("C2").getStyle().font);
    for (const char* cell : {"D1", "D2", "D3", "D4"})
        CHECK(r.getCell(cell).getStyle().alignment == s.getCell(cell).getStyle().alignment);
    for (const char* cell : {"E1", "E2", "E3"})
        CHECK(r.getCell(cell).getStyle().protection == s.getCell(cell).getStyle().protection);
    EQUAL(r.getCell("F1").getStyle().fill.startColor.toHex(), "FF0000FF");  // the most visible color of a pattern
    CHECK(r.getCell("G1").getValue().richText().runs().at(1).font->superscript);
}

TEST(ods_styles_of_other_programs) {
    const std::string styles =
        "<style:font-face style:name=\"F1\" svg:font-family=\"'Liberation Sans'\"/>"
        "<style:style style:name=\"parent\" style:family=\"table-cell\"><style:table-cell-properties fo:border=\"0.06pt solid #ff0000\" style:text-align-source=\"fix\" style:cell-protect=\"none\"/><style:text-properties style:font-name=\"F1\" fo:font-weight=\"700\"/></style:style>"
        "<style:style style:name=\"ce1\" style:family=\"table-cell\" style:parent-style-name=\"parent\"><style:table-cell-properties fo:border-left=\"none\" fo:border-top=\"2pt ridge #00ff00\" style:rotation-angle=\"400\"/><style:paragraph-properties fo:text-align=\"end\"/>"
        "<style:text-properties fo:font-size=\"120%\" fo:color=\"#nohexa\" fo:font-family=\"&apos;Times New Roman&apos;\" fo:font-style=\"oblique\"/></style:style>"
        "<style:style style:name=\"ce2\" style:family=\"table-cell\"><style:table-cell-properties fo:border=\"1px\" fo:background-color=\"transparent\"/><style:text-properties fo:font-size=\"1pc\"/></style:style>"
        "<style:style style:name=\"ce3\" style:family=\"table-cell\" style:parent-style-name=\"ce3\"/>"
        "<style:style style:name=\"co1\" style:family=\"table-column\"><style:table-column-properties style:column-width=\"25.4mm\"/></style:style>"
        "<style:style style:name=\"ro1\" style:family=\"table-row\"><style:table-row-properties style:row-height=\"1cm\" style:use-optimal-row-height=\"false\"/></style:style>"
        "<style:style style:name=\"ta1\" style:family=\"table\"><style:table-properties table:display=\"false\" style:writing-mode=\"rl-tb\"/></style:style>";
    const auto wb = load(styles,
        table(
            "<table:table-column table:style-name=\"co1\" table:default-cell-style-name=\"ce2\"/><table:table-column table:number-columns-repeated=\"2\" table:visibility=\"collapse\"/><table:table-column table:number-columns-repeated=\"16381\"/>"
            "<table:table-header-rows><table:table-row table:style-name=\"ro1\"><table:table-cell office:value-type=\"float\" office:value=\"1\"/><table:table-cell table:style-name=\"ce1\"/><table:table-cell table:style-name=\"ce3\"/></table:table-row></table:table-header-rows>"
            "<table:table-row-group><table:table-row table:visibility=\"collapse\"><table:table-cell/></table:table-row></table:table-row-group>",
            "table:style-name=\"ta1\" table:print-ranges=\"$Data.$A$1:$Data.$B$2 $'x y'.$C$3:.$D$4\"") +
            table("", "").replace(19, 4, "More"));
    Worksheet& s = wb->getSheet(0);
    const Style& style = s.getCell("B1").getStyle();
    CHECK(style.borders.left.style == BorderStyle::None && style.borders.right.style == BorderStyle::Hair &&
        style.borders.top.style == BorderStyle::Thin);
    EQUAL(style.borders.right.color.toHex() + style.borders.top.color.toHex(), "FFFF0000FF00FF00");
    CHECK(style.font.bold && style.font.italic && style.font.color.isAuto());
    EQUAL(style.font.name, "Times New Roman");
    EQUAL(style.alignment.horizontal, HorizontalAlignment::Right);
    EQUAL(style.alignment.textRotation, 40);
    CHECK(!style.protection.locked);
    EQUAL(s.getCell("A1").getStyle().font.size, 12);
    CHECK(s.getCell("A1").getStyle().borders.left.style == BorderStyle::None &&
        s.getCell("A1").getStyle().fill.type == FillType::None);
    EQUAL(s.getColumnDimensions().at(1).width, std::round(96.0 / 7 * 256) / 256);
    CHECK(!s.getColumnDimensions().at(3).visible && s.getColumnDimensions().size() == 3);
    NEAR(s.getRowDimensions().at(1).height, 28.35);
    CHECK(!s.getRowDimensions().at(2).visible);
    CHECK(s.rightToLeft && s.getSheetState() == SheetState::Hidden);
    EQUAL(rangeListToString(s.getPageSetup().printArea), "A1:B2 C3:D4");
}

TEST(ods_cells_of_other_programs) {
    const auto cell = [](const std::string& xml) {
        return load("", table("<table:table-row>" + xml + "</table:table-row>"));
    };
    const auto value = [&](const std::string& attributes, const std::string& content = "") {
        return cell("<table:table-cell " + attributes + ">" + content + "</table:table-cell>")
            ->getSheet(0)
            .getCell("A1")
            .getValue();
    };
    NEAR(value("office:value-type=\"time\" office:time-value=\"PT14H30M05.5S\"").number(),
        (14 * 3600 + 30 * 60 + 5.5) / 86400);
    NEAR(value("office:value-type=\"time\" office:time-value=\"-P1DT12H\"").number(), -1.5);
    for (const char* broken : {"14:30", "PTH", "PT5", "P1M"}) {
        const CellValue v = value(std::string("office:value-type=\"time\" office:time-value=\"") + broken + "\"");
        CHECK(v.isNull() || (std::string(broken) == "P1M" && v == CellValue(0)));
    }
    EQUAL(value("office:value-type=\"date\" office:date-value=\"2025-12-24T18:00:00\""), 46015.75);
    EQUAL(value("office:value-type=\"date\" office:date-value=\"0044-03-15\""), "0044-03-15");
    EQUAL(value("office:value-type=\"currency\" office:currency=\"EUR\" office:value=\"2.5\""), 2.5);
    CHECK(value("office:value-type=\"float\" office:value=\"many\"").isNull());
    EQUAL(value("office:value-type=\"boolean\" office:boolean-value=\"true\""), true);
    EQUAL(value("office:value-type=\"string\" office:string-value=\"direct\"", "<text:p>shown</text:p>"), "direct");
    EQUAL(value("", "<text:p>no type</text:p>"), "no type");
    EQUAL(
        value("office:value-type=\"string\"",
            "<text:p>a<text:s text:c=\"3\"/>b<text:tab/>c<text:line-break/>d\n   e</text:p><text:p>second</text:p><other/>"),
        "a   b\tc\nd e\nsecond");
    // Errors of LibreOffice
    const std::string error =
        "table:formula=\"of:=[.B1]\" office:value-type=\"float\" office:value=\"0\" calcext:value-type=\"error\"";
    for (const auto& [text, code] : {std::pair("#DIV/0!", ErrorCode::Div0), std::pair("Err:503", ErrorCode::Num),
             std::pair("Err:502", ErrorCode::Value)}) {
        const CellValue v = value(error, std::string("<text:p>") + text + "</text:p>");
        EQUAL(CellValue(v.formula().cached), code);
    }
    EQUAL(
        CellValue(value("table:formula=\"of:=&quot;#N/A&quot;\" office:value-type=\"string\"", "<text:p>#N/A</text:p>")
                .formula()
                .cached),
        ErrorCode::NA);
    EQUAL(value("table:formula=\"of:=#N/A\" office:value-type=\"string\""), ErrorCode::NA);
    // Links, notes and pictures
    const auto wb = cell(
        "<table:table-cell office:value-type=\"string\"><text:p><text:a xlink:href=\"#'Other sheet'.B2\">link</text:a></text:p></table:table-cell>"
        "<table:table-cell office:value-type=\"string\"><text:p><text:a xlink:href=\"#Name\">link</text:a></text:p></table:table-cell>"
        "<table:table-cell table:number-columns-repeated=\"2\"><office:annotation office:display=\"true\" svg:width=\"1in\" svg:height=\"2in\"><dc:creator>Ann</dc:creator><dc:date>2025</dc:date><text:p>one</text:p><text:p>two</text:p></office:annotation></table:table-cell>"
        "<table:table-cell><draw:frame draw:name=\"missing\"><draw:image xlink:href=\"./Pictures/x.png\"/></draw:frame><draw:frame><draw:object xlink:href=\"Object 1\"/><draw:image xlink:href=\"mimetype\"/></draw:frame>"
        "<draw:frame svg:width=\"96px\" svg:height=\"0.5in\" svg:x=\"7.5pt\"><draw:image xlink:href=\"./mimetype\"/></draw:frame></table:table-cell>");
    Worksheet& s = wb->getSheet(0);
    EQUAL(s.getHyperlinks().at({1, 1}).url, "sheet://'Other sheet'!B2");
    EQUAL(s.getHyperlinks().at({2, 1}).url, "sheet://Name");
    EQUAL(s.getComments().size(), 1);  // not repeated
    const Comment& comment = s.getComments().at({3, 1});
    EQUAL(comment.author + ":" + comment.text.plainText(), "Ann:one\ntwo");
    CHECK(comment.visible && comment.width == 96 && comment.height == 192);
    EQUAL(s.getDrawings().size(), 1);
    CHECK(
        s.getDrawings().at(0).width == 96 && s.getDrawings().at(0).height == 48 && s.getDrawings().at(0).offsetX == 10);
}

TEST(ods_repeated_and_merged_cells) {
    const auto wb = load("",
        table(
            "<table:table-row table:number-rows-repeated=\"3\"><table:table-cell table:number-columns-repeated=\"2\" office:value-type=\"float\" office:value=\"7\"/></table:table-row>"
            "<table:table-row><table:table-cell table:number-columns-spanned=\"2\" table:number-rows-spanned=\"2\" office:value-type=\"float\" office:value=\"1\"/><table:covered-table-cell office:value-type=\"float\" office:value=\"2\"/><table:table-cell table:number-columns-repeated=\"20000\"/><unknown/></table:table-row>"
            "<table:table-row><table:table-cell table:formula=\"of:={1;2|3;4}\" table:number-matrix-columns-spanned=\"2\" table:number-matrix-rows-spanned=\"2\" office:value-type=\"float\" office:value=\"1\"/></table:table-row>"
            "<table:table-row table:number-rows-repeated=\"2000000\"><table:table-cell/></table:table-row><table:table-row><table:table-cell office:value-type=\"float\" office:value=\"9\"/></table:table-row>"));
    Worksheet& s = wb->getSheet(0);
    EQUAL(s.getCellCount(), 9);
    EQUAL(s.getCell("B3").getValue(), 7);
    EQUAL(s.getMergedCells().at(0).toString(), "A4:B5");
    CHECK(s.getCell("B4").getValue().isNull());
    EQUAL(s.getArrayFormulaRanges().at(0).toString(), "A5:B6");
    // Styles repeated for millions of cells are left out; values are not.
    const std::string styles =
        "<style:style style:name=\"ce1\" style:family=\"table-cell\"><style:text-properties fo:font-weight=\"bold\"/></style:style>";
    const auto wide = load(styles,
        table(
            "<table:table-row table:number-rows-repeated=\"100000\"><table:table-cell table:style-name=\"ce1\" table:number-columns-repeated=\"100\"/></table:table-row>"));
    EQUAL(wide->getSheet(0).getCellCount(), 0);
    std::string rows;
    for (int i = 0; i < 6; ++i)
        rows +=
            "<table:table-row table:number-rows-repeated=\"1000\"><table:table-cell table:style-name=\"ce1\" table:number-columns-repeated=\"1000\"/></table:table-row>";
    EQUAL(load(styles, table(rows))->getSheet(0).getCellCount(), 4000000);
    THROWS(
        load("",
            table(
                "<table:table-row table:number-rows-repeated=\"100000\"><table:table-cell office:value-type=\"float\" office:value=\"1\" table:number-columns-repeated=\"100\"/></table:table-row>")),
        ReaderException);
    THROWS(load("", ""), ReaderException);
}

TEST(ods_formulas) {
    const std::pair<const char*, const char*> cases[] = {{"SUM(A1:B2,1)", "of:=SUM([.A1:.B2];1)"},
        {"SUM({1,2;3,TRUE})", "of:=SUM({1;2|3;TRUE})"}, {"SUM((A1,B2))", "of:=SUM(([.A1]~[.B2]))"},
        {"SUM(A1:C3 B2:D4)", "of:=SUM([.A1:.C3]![.B2:.D4])"}, {"IF(TRUE,1,FALSE)", "of:=IF(TRUE();1;FALSE())"},
        {"'It''s'!A1", "of:=[$'It''s'.A1]"}, {"SUM('A:C'!B2)", "of:=SUM([$'A'.B2:$'C'.B2])"},
        {"SUM(A:B)", "of:=SUM([.A$1:.B$1048576])"}, {"SUM($2:3)", "of:=SUM([.$A$2:.$XFD3])"},
        {"F.DIST(1,2,3,TRUE)", "of:=FDIST(1;2;3;TRUE())"}, {"FDIST(1,2,3)", "of:=LEGACY.FDIST(1;2;3)"},
        {"TEXTJOIN(\"a\"\"[b]\",TRUE,A1)", "of:=COM.MICROSOFT.TEXTJOIN(\"a\"\"[b]\";TRUE();[.A1])"},
        {"STDEV.S(A1)", "of:=COM.MICROSOFT.STDEV.S([.A1])"}, {"ERROR.TYPE(A1)", "of:=ERROR.TYPE([.A1])"},
        {"rate*2", "of:=rate*2"}};
    for (const auto& [excel, odf] : cases) {
        EQUAL(ods::toOpenFormula(excel), odf);
        const std::string back = ods::fromOpenFormula(odf);
        check::equal(__FILE__, __LINE__, odf, back == "SUM(A$1:B$1048576)" ? "SUM(A:B)" : back, std::string(excel));
    }
    // No counterpart: only the result is written.
    for (const char* formula : {"[1]Sheet1!A1", "[1]!Rate", "\"open", "Table1[Column]"})
        EQUAL(ods::toOpenFormula(formula), "");
    // As written by other programs
    EQUAL(ods::fromOpenFormula("oooc:=SUM([.A1];[Sheet2.B2])"), "SUM(A1,Sheet2!B2)");
    EQUAL(ods::fromOpenFormula("msoxl:=$$Name+ORG.OPENOFFICE.EASTERSUNDAY(2025)"), "Name+EASTERSUNDAY(2025)");
    EQUAL(ods::fromOpenFormula("of:=[.#REF!]+[$Sheet2.A1:$Sheet2.B2]+[broken]+[.A1:.x]"),
        "#REF!+Sheet2!A1:B2+#REF!+#REF!");
    EQUAL(ods::fromOpenFormula("of:=\"open;"), "\"open;");
    EQUAL(ods::fromOpenFormula("of:=['open"), "#REF!");
}

TEST(ods_workbook_settings) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("First").setCellValue("A1", "a\tb  c ").setCellValue("C2", 1);
    s.freezePane("B3");
    s.showGridlines = false;
    s.zoomScale = 150;
    s.setAutoFilter("A1:C2");
    s.getRowDimension(5).setVisible(false);
    s.getStyle("7:7").getFont().setBold();
    s.setCellValue("B7", 1);
    wb.createSheet("Second").setSheetState(SheetState::Hidden);
    wb.addNamedRange("Area", s, "A1:C2");
    wb.addDefinedName({"Rate", "0.18"});
    wb.getProperties().title = "T", wb.getProperties().subject = "S", wb.getProperties().keywords = "K",
    wb.getProperties().description = "D";
    const auto back = reload(wb);
    Worksheet& r = back->getSheet(0);
    EQUAL(r.getCell("A1").getValue(), "a\tb  c ");
    EQUAL(r.getFreezePane()->toString(), "B3");
    CHECK(!r.showGridlines && r.zoomScale == 150 && !r.getRowDimensions().at(5).visible);
    CHECK(r.getCell("B7").getStyle().font.bold && r.getCell("A7").getStyle().font.bold);
    EQUAL(r.getAutoFilter()->range.toString(), "A1:C2");
    EQUAL(back->getSheet(1).getSheetState(), SheetState::Hidden);
    EQUAL(back->getDefinedName("Rate")->formula, "0.18");
    EQUAL(back->getProperties().title + back->getProperties().subject + back->getProperties().keywords +
            back->getProperties().description,
        "TSKD");
    // Settings and names that make no sense
    const auto odd = load("",
        table("<table:table-row><table:table-cell office:value-type=\"float\" office:value=\"1\"/></table:table-row>") +
            "<table:named-expressions><table:named-expression table:name=\"not a name\" table:expression=\"of:=1\"/><table:named-range table:name=\"Good\" table:cell-range-address=\"$Data.$A$1\"/></table:named-expressions>"
            "<table:database-ranges><table:database-range table:target-range-address=\"Data.A1:Data.B2\"/><table:database-range table:display-filter-buttons=\"true\" table:target-range-address=\"Nowhere.A1:Nowhere.B2\"/></table:database-ranges>",
        {{"settings.xml",
             "<a><config:config-item config:name=\"ShowGrid\">false</config:config-item><config:config-item-map-named config:name=\"Tables\"><config:config-item-map-entry config:name=\"Data\"><config:config-item config:name=\"HorizontalSplitMode\">2</config:config-item>"
             "<config:config-item config:name=\"HorizontalSplitPosition\">99999</config:config-item><config:config-item config:name=\"ZoomValue\">5</config:config-item></config:config-item-map-entry></config:config-item-map-named><config:config-item config:name=\"ActiveTable\">Nowhere</config:config-item></a>"},
            {"meta.xml", "<a><meta:creation-date>yesterday</meta:creation-date></a>"}});
    EQUAL(odd->getDefinedNames().size(), 1);
    EQUAL(odd->getDefinedName("Good")->formula, "Data!$A$1");
    const Worksheet& sheet = odd->getSheet(0);
    CHECK(!sheet.getFreezePane() && sheet.zoomScale == 100 && sheet.showGridlines && !sheet.getAutoFilter());
}
