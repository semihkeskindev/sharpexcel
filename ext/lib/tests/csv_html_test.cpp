// CSV (encoding, delimiter, quotes, locale) and HTML output.
#include <functional>

#include "check.hpp"
#include "util/text.hpp"

using namespace sharpexcel;

namespace {

std::string readCell(CsvReader& reader, const std::string& data, const char* cell) {
    const auto wb = reader.loadFromMemory(data);
    const Cell* c = wb->getSheet(0).findCell(cell);
    return c ? check::show(c->getValue()) : "missing";
}

bool contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST(csv_reading) {
    CsvReader reader;
    const auto wb = reader.loadFromMemory(
        "name,quantity,note\r\n\"Stone, Ann\",12,\"two\r\nlines\"\r\nEmpty,,\r\n\"in \"\"quotes\"\"\",1.5,true\r\n00123,12345678901234567,=1+1");
    const Worksheet& s = wb->getSheet(0);
    EQUAL(s.findCell("A2")->getValue(), "Stone, Ann");
    EQUAL(s.findCell("B2")->getValue(), 12);
    EQUAL(s.findCell("C2")->getValue(), "two\nlines");
    CHECK(s.findCell("B3") == nullptr);
    EQUAL(s.findCell("A4")->getValue(), "in \"quotes\"");
    EQUAL(s.findCell("B4")->getValue(), 1.5);
    EQUAL(s.findCell("C4")->getValue(), true);
    // Leading zeros and numbers longer than 15 digits are preserved; formulas from a CSV are not run.
    EQUAL(s.findCell("A5")->getValue(), "00123");
    EQUAL(s.findCell("B5")->getValue(), "12345678901234567");
    EQUAL(s.findCell("C5")->getDataType(), DataType::String);
}

TEST(csv_delimiter_detection) {
    CsvReader reader;
    EQUAL(readCell(reader, "a;b;c\n1,5;2,5;3,5\n", "C1"), "text 'c'");
    EQUAL(readCell(reader, "a\tb\n1\t2\n", "B2"), "number '2'");
    EQUAL(readCell(reader, "a|b\n1|2\n", "B2"), "number '2'");
    EQUAL(readCell(reader, "a,\"b;c;d;e\"\n1,2\n", "B1"), "text 'b;c;d;e'");
    EQUAL(readCell(reader, "sep=;\na,b;c\n", "A1"), "text 'a,b'");
    EQUAL(readCell(reader, "single column\n5\n", "A2"), "number '5'");
    reader.setDelimiter(':');
    EQUAL(readCell(reader, "a:b\n", "B1"), "text 'b'");
}

TEST(csv_encodings) {
    // If no encoding is given: a BOM or valid UTF-8, otherwise windows-1252
    const std::string text = "café;größe\n";
    for (const int codepage : {65001, 1252, 1200, 1201}) {
        std::string data = text::encode(text, codepage);
        if (codepage == 1200) data.insert(0, "\xFF\xFE");
        if (codepage == 1201) data.insert(0, "\xFE\xFF");
        CsvReader reader;
        EQUAL(readCell(reader, data, "B1"), "text 'größe'");
    }
    CsvReader bom;
    EQUAL(readCell(bom, "\xEF\xBB\xBF" + text, "A1"), "text 'café'");
    CsvReader named;
    named.setInputEncoding("ISO-8859-9");
    EQUAL(readCell(named, text::encode("ağaç", 28599), "A1"), "text 'ağaç'");
    CsvReader unknown;
    unknown.setInputEncoding("klingon");
    THROWS(unknown.loadFromMemory("a"), ReaderException);
}

TEST(csv_locale) {
    CsvReader reader;
    reader.setLocale("de");
    EQUAL(readCell(reader, "wahr;FALSCH\n", "A1"), "boolean 'TRUE'");
    const std::string data = "1.250,50;18%;23.12.2026;14:30;5 apples;1.2.3\n";
    const auto wb = reader.loadFromMemory(data);
    const Worksheet& s = wb->getSheet(0);
    EQUAL(s.findCell("A1")->getValue(), 1250.5);
    NEAR(s.findCell("B1")->getValue().number(), 0.18);
    EQUAL(s.findCell("C1")->getValue(), 46379);
    EQUAL(s.findCell("C1")->getStyle().numberFormat, "dd.mm.yyyy");
    EQUAL(s.findCell("E1")->getValue(), "5 apples");
    EQUAL(s.findCell("F1")->getValue(), "1.2.3");
    reader.setConvertValues(false);
    EQUAL(readCell(reader, data, "A1"), "text '1.250,50'");
}

TEST(csv_writing) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "a,b")
        .setCellValue("B1", "quote \"x\"")
        .setCellValue("C1", 1234.5)
        .setCellValue("A3", "=C1*2")
        .setCellValue("C3", "two\nlines");
    s.getStyle("C1").getNumberFormat().setFormatCode("#,##0.00");
    CsvWriter writer(wb);
    EQUAL(writer.saveToMemory(), "\"a,b\",\"quote \"\"x\"\"\",\"1,234.50\"\r\n,,\r\n2469,,\"two\nlines\"\r\n");
    writer.setLocale("de");
    EQUAL(writer.saveToMemory(),
        "\xEF\xBB\xBF"
        "a,b;\"quote \"\"x\"\"\";1.234,50\r\n;;\r\n2469;;\"two\nlines\"\r\n");
    writer.setFormatValues(false).setUseBom(false).setOutputEncoding("windows-1252");
    EQUAL(
        text::decode(writer.saveToMemory(), 1252), "a,b;\"quote \"\"x\"\"\";1234,5\r\n;;\r\n2469;;\"two\nlines\"\r\n");

    Workbook logical;
    logical.getActiveSheet().setCellValue("A1", true).setCellValue("B1", "=1/0").setCellValue("C1", 0.5);
    EQUAL(CsvWriter(logical).setLocale("fr").setUseBom(false).saveToMemory(), "VRAI;#DIV/0!;0,5\r\n");
    EQUAL(CsvWriter(logical).setLocale("en-GB").setUseBom(false).saveToMemory(), "TRUE,#DIV/0!,0.5\r\n");
    THROWS(CsvWriter(logical).setLocale("xx"), Exception);

    Workbook risky;
    risky.getActiveSheet()
        .setCellValueExplicit("A1", "=HYPERLINK(\"http://x\")", DataType::String)
        .setCellValue("B1", -5);
    CsvWriter safe(risky);
    safe.setEscapeFormulas();
    EQUAL(safe.saveToMemory(), "\"'=HYPERLINK(\"\"http://x\"\")\",-5\r\n");
    Workbook empty;
    EQUAL(CsvWriter(empty).saveToMemory(), "");
}

TEST(csv_round_trip) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"a;b", 1.25, " spaces ", "\"", "'"}, {nullptr, -3, true, "x\ny", "ñ,ø"}});
    for (const char delimiter : {',', ';', '\t', '|'}) {
        CsvWriter writer(wb);
        writer.setDelimiter(delimiter);
        CsvReader reader;
        reader.setDelimiter(delimiter);
        const auto back = reader.loadFromMemory(writer.saveToMemory());
        const CellArray a = s.toArray(), b = back->getSheet(0).toArray();
        EQUAL(b.values.size(), a.values.size());
        for (std::size_t i = 0; i < a.values.size() && i < b.values.size(); ++i) EQUAL(b.values[i], a.values[i]);
    }
}

TEST(html_writing) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Report <1>");
    s.setCellValue("A1", "<script>alert('x')</script>")
        .setCellValue("A2", 1234.5)
        .setCellValue("B2", "=A2*2")
        .setCellValue("C5", "corner")
        .setCellValue("E1", "concealed");
    s.getStyle("A2").getNumberFormat().setFormatCode("#,##0.00");
    s.getStyle("A2").getFont().setBold().setColor("C00000");
    s.mergeCells("A3:C4");
    s.setCellValue("A6", "dangerous").setHyperlink("A6", {"javascript:alert(1)"});
    s.setCellValue("A7", "safe").setHyperlink("A7", {"https://example.com/?a=1&b=\"2\""});
    s.getColumnDimension("E").setVisible(false);
    const std::string html = HtmlWriter(wb).saveToMemory();
    CHECK(contains(html, "&lt;script&gt;"));
    CHECK(!contains(html, "<script>"));
    CHECK(contains(html, "1,234.50"));
    CHECK(contains(html, ">2469<"));
    CHECK(contains(html, "font-weight:bold;color:#c00000;"));
    CHECK(contains(html, "colspan=\"3\" rowspan=\"2\""));
    CHECK(!contains(html, "javascript:"));
    CHECK(contains(html, "href=\"https://example.com/?a=1&amp;b=&quot;2&quot;\""));
    CHECK(!contains(html, "concealed"));
    CHECK(contains(html, "<title>Report &lt;1&gt;</title>"));
    HtmlWriter fragment(wb);
    fragment.setFragment().setSheetIndex(0);
    const std::string part = fragment.saveToMemory();
    EQUAL(part.substr(0, 6), "<table");
    CHECK(!contains(part, "class="));
    CHECK(contains(part, "font-weight:bold"));
}

TEST(html_hidden_rows_and_merges) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "title").mergeCells("A1:C3");
    s.setCellValue("D3", "end");
    s.getColumnDimension("A").setVisible(false);
    s.getRowDimension(1).setVisible(false);
    const std::string html = HtmlWriter(wb).saveToMemory();
    CHECK(contains(html, "colspan=\"2\" rowspan=\"2\">title<"));
}

TEST(html_styles) {
    // The style that a cell gets in a fragment, where it is written inline
    const auto css = [](const std::function<void(StyleEditor)>& change) {
        Workbook wb;
        wb.getActiveSheet().setCellValue("A1", "x");
        change(wb.getActiveSheet().getStyle("A1"));
        HtmlWriter writer(wb);
        const std::string html = writer.setFragment().saveToMemory();
        const std::size_t cell = html.find("<td"), at = html.find("style=\"", cell);
        return at < html.find('>', cell) ? html.substr(at + 7, html.find('"', at + 7) - at - 7) : "";
    };
    using S = StyleEditor;
    EQUAL(css([](S s) { s.getFont().setUnderline(Underline::Single); }), "text-decoration:underline;");
    EQUAL(css([](S s) { s.getFont().setStrikethrough().setName("Arial").setSize(20); }),
        "font-family:'Arial',sans-serif;font-size:20pt;text-decoration:line-through;");
    EQUAL(css([](S s) { s.getFont().setUnderline(Underline::Double).setStrikethrough().setItalic(); }),
        "font-style:italic;text-decoration:underline line-through;");
    EQUAL(css([](S s) { s.getFont().setSuperscript(); }), "vertical-align:super;font-size:smaller;");
    EQUAL(css([](S s) { s.getFont().setSubscript(); }), "vertical-align:sub;font-size:smaller;");
    EQUAL(css([](S s) { s.getFill().setSolid("FF8000"); }), "background-color:#ff8000;");
    EQUAL(css([](S s) {
        s.getFill().setFillType(FillType::GradientLinear).setStartColor("FF0000").setEndColor("0000FF").setRotation(45);
    }),
        "background:linear-gradient(135deg,#ff0000,#0000ff);");
    EQUAL(
        css([](S s) { s.getFill().setFillType(FillType::GradientPath).setStartColor("FF0000").setEndColor("0000FF"); }),
        "background:radial-gradient(#ff0000,#0000ff);");
    EQUAL(css([](S s) { s.getFill().setFillType(FillType::DarkGrid).setStartColor("FF0000").setEndColor("0000FF"); }),
        "background-color:#0000ff;");
    EQUAL(css([](S s) { s.getBorders().getLeft().set(BorderStyle::Thick, Color::red()); }),
        "border-left:3px solid #ff0000;");
    EQUAL(css([](S s) { s.getBorders().getAllBorders().set(BorderStyle::DashDotDot, Color::blue()); }),
        "border-left:1px dotted #0000ff;border-right:1px dotted #0000ff;border-top:1px dotted #0000ff;border-bottom:1px dotted #0000ff;");
    EQUAL(css([](S s) {
        s.getAlignment().setHorizontal(HorizontalAlignment::Center).setVertical(VerticalAlignment::Top).setWrapText();
    }),
        "text-align:center;vertical-align:top;white-space:pre-wrap;overflow-wrap:anywhere;");
    EQUAL(css([](S s) { s.getAlignment().setHorizontal(HorizontalAlignment::Left).setIndent(2); }),
        "text-align:left;padding-left:21px;");
    EQUAL(css([](S s) { s.getAlignment().setHorizontal(HorizontalAlignment::Right).setIndent(1); }),
        "text-align:right;padding-right:12px;");
    EQUAL(css([](S s) { s.getAlignment().setTextRotation(90); }), "writing-mode:vertical-rl;transform:rotate(180deg);");
    EQUAL(css([](S s) { s.getAlignment().setTextRotation(-90); }), "writing-mode:vertical-rl;");
    EQUAL(css([](S s) { s.getNumberFormat().setFormatCode("0;0;0;[Red]@"); }), "color:#ff0000;");
}

TEST(html_content) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    // Browsers cannot show every kind of picture.
    Drawing picture;
    picture.width = picture.height = 10;
    picture.data = "GIF89a";
    s.addDrawing(picture);
    picture.data = "\xD7\xCD\xC6\x9A";
    s.addDrawing(picture);
    RichText rich("a & b\n");
    Font bold = wb.getStyleByIndex(0).font;
    bold.bold = true;
    rich.addRun("bold\tend", bold);
    s.setCellValue("A1", rich).setCellValue("B1", true).setCellValue("C1", ErrorCode::NA);
    s.setCellValue("A2", "mail").setHyperlink("A2", {"mailto:ann@example.com"});
    s.setCellValue("B2", "relative").setHyperlink("B2", {"other.html"});
    s.setCellValue("A9", "in a hidden row").getRowDimension(9).setVisible(false);
    s.setCellValue("A10", "x").mergeCells("A9:B9");
    s.rightToLeft = true;
    wb.getProperties().title = "A <title>";
    wb.createSheet("Hidden").setCellValue("A1", "from the hidden sheet").setSheetState(SheetState::Hidden);
    const std::string html = HtmlWriter(wb).saveToMemory();
    CHECK(contains(html, "a &amp; b<br><span style=\"font-weight:bold;\">bold&emsp;end</span>"));
    CHECK(contains(html, ">TRUE<") && contains(html, ">#N/A<"));
    const std::size_t image = html.find("<img");
    CHECK(contains(html, "data:image/gif;base64,") && html.find("<img", image + 1) == std::string::npos);
    CHECK(contains(html, "href=\"mailto:ann@example.com\"") && contains(html, "href=\"other.html\""));
    CHECK(contains(html, "<title>A &lt;title&gt;</title>") && contains(html, " dir=\"rtl\""));
    CHECK(!contains(html, "in a hidden row") && !contains(html, "from the hidden sheet"));
    HtmlWriter second(wb);
    CHECK(contains(second.setSheetIndex(1).saveToMemory(), "from the hidden sheet"));
}

TEST(csv_details) {
    CsvReader reader;
    EQUAL(readCell(reader, "a,\"b,c\nd", "B1"), "text 'b,c\nd'");  // the quote is never closed
    EQUAL(readCell(reader, "\"a\"b,c", "A1"), "text 'ab'");
    EQUAL(readCell(reader, "\"say \"\"hi\"\"\"\r1", "A1"), "text 'say \"hi\"'");
    EQUAL(readCell(reader, "a\r1", "A2"), "number '1'");
    CsvReader plain;
    plain.setEnclosure('\0').setConvertValues(false);
    EQUAL(readCell(plain, "\"1\",2", "A1"), "text '\"1\"'");
    EQUAL(readCell(plain, "\"1\",2", "B1"), "text '2'");
    EQUAL(reader.listWorksheetNamesFromMemory("").at(0), "Sheet1");
    // The byte order mark of every encoding that has one
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", "ğ");
    for (const auto& [name, start] : {std::pair("UTF-8", "\xEF\xBB\xBF"), std::pair("UTF-16", "\xFF\xFE"),
             std::pair("UTF-16BE", "\xFE\xFF"), std::pair("windows-1254", "\xF0")}) {
        const std::string data = CsvWriter(wb).setUseBom().setOutputEncoding(name).saveToMemory();
        EQUAL(data.substr(0, std::string(start).size()), start);
        if (std::string(name) != "windows-1254") EQUAL(readCell(reader, data, "A1"), "text 'ğ'");
    }
}
