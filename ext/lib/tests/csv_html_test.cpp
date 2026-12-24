// CSV (encoding, delimiter, quotes, locale) and HTML output.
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
