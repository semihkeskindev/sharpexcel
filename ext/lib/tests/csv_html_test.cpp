// CSV (kodlama, ayraç, tırnak, yerel ayar) ve HTML çıktısı.
#include "check.hpp"
#include "util/text.hpp"

using namespace sharpexcel;

namespace {

std::string readCell(CsvReader& reader, const std::string& data, const char* cell) {
    const auto wb = reader.loadFromMemory(data);
    const Cell* c = wb->getSheet(0).findCell(cell);
    return c ? check::show(c->getValue()) : "yok";
}

bool contains(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST(csv_okuma) {
    CsvReader reader;
    const auto wb = reader.loadFromMemory("ad,adet,not\r\n\"Kaya, Ali\",12,\"iki\r\nsatır\"\r\nBoş,,\r\n\"tırnak \"\"içinde\"\"\",1.5,true\r\n00123,12345678901234567,=1+1");
    const Worksheet& s = wb->getSheet(0);
    EQUAL(s.findCell("A2")->getValue(), "Kaya, Ali");
    EQUAL(s.findCell("B2")->getValue(), 12);
    EQUAL(s.findCell("C2")->getValue(), "iki\nsatır");
    CHECK(s.findCell("B3") == nullptr);
    EQUAL(s.findCell("A4")->getValue(), "tırnak \"içinde\"");
    EQUAL(s.findCell("B4")->getValue(), 1.5);
    EQUAL(s.findCell("C4")->getValue(), true);
    // Baştaki sıfır ve 15 basamağı aşan numaralar korunur; CSV'den formül çalıştırılmaz.
    EQUAL(s.findCell("A5")->getValue(), "00123");
    EQUAL(s.findCell("B5")->getValue(), "12345678901234567");
    EQUAL(s.findCell("C5")->getDataType(), DataType::String);
}

TEST(csv_ayrac_bulma) {
    CsvReader reader;
    EQUAL(readCell(reader, "a;b;c\n1,5;2,5;3,5\n", "C1"), "metin 'c'");
    EQUAL(readCell(reader, "a\tb\n1\t2\n", "B2"), "sayı '2'");
    EQUAL(readCell(reader, "a|b\n1|2\n", "B2"), "sayı '2'");
    EQUAL(readCell(reader, "a,\"b;c;d;e\"\n1,2\n", "B1"), "metin 'b;c;d;e'");
    EQUAL(readCell(reader, "sep=;\na,b;c\n", "A1"), "metin 'a,b'");
    EQUAL(readCell(reader, "tek sütun\n5\n", "A2"), "sayı '5'");
    reader.setDelimiter(':');
    EQUAL(readCell(reader, "a:b\n", "B1"), "metin 'b'");
}

TEST(csv_kodlamalar) {
    const std::string text = "şehir;ığdır\n";
    for (const int codepage : {65001, 1254, 1200, 1201}) {
        std::string data = text::encode(text, codepage);
        if (codepage == 1200) data.insert(0, "\xFF\xFE");
        if (codepage == 1201) data.insert(0, "\xFE\xFF");
        CsvReader reader;
        EQUAL(readCell(reader, data, "B1"), "metin 'ığdır'");
    }
    CsvReader bom;
    EQUAL(readCell(bom, "\xEF\xBB\xBF" + text, "A1"), "metin 'şehir'");
    CsvReader named;
    named.setInputEncoding("ISO-8859-9");
    EQUAL(readCell(named, text::encode(text, 28599), "A1"), "metin 'şehir'");
    CsvReader unknown;
    unknown.setInputEncoding("klingon");
    THROWS(unknown.loadFromMemory("a"), ReaderException);
}

TEST(csv_yerel_ayar) {
    CsvReader reader;
    reader.setLocale("tr");
    EQUAL(readCell(reader, "doğru;YANLIŞ\n", "A1"), "mantıksal 'TRUE'");
    const std::string data = "1.250,50;%18;23.12.2026;14:30;5 elma;1.2.3\n";
    const auto wb = reader.loadFromMemory(data);
    const Worksheet& s = wb->getSheet(0);
    EQUAL(s.findCell("A1")->getValue(), 1250.5);
    NEAR(s.findCell("B1")->getValue().number(), 0.18);
    EQUAL(s.findCell("C1")->getValue(), 46379);
    EQUAL(s.findCell("C1")->getStyle().numberFormat, "dd.mm.yyyy");
    EQUAL(s.findCell("E1")->getValue(), "5 elma");
    EQUAL(s.findCell("F1")->getValue(), "1.2.3");
    reader.setConvertValues(false);
    EQUAL(readCell(reader, data, "A1"), "metin '1.250,50'");
}

TEST(csv_yazma) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "a,b").setCellValue("B1", "tırnak \"x\"").setCellValue("C1", 1234.5).setCellValue("A3", "=C1*2").setCellValue("C3", "iki\nsatır");
    s.getStyle("C1").getNumberFormat().setFormatCode("#,##0.00");
    CsvWriter writer(wb);
    EQUAL(writer.saveToMemory(), "\"a,b\",\"tırnak \"\"x\"\"\",\"1,234.50\"\r\n,,\r\n2469,,\"iki\nsatır\"\r\n");
    writer.setTurkishExcel();
    EQUAL(writer.saveToMemory(), "\xEF\xBB\xBF" "a,b;\"tırnak \"\"x\"\"\";1.234,50\r\n;;\r\n2469;;\"iki\nsatır\"\r\n");
    writer.setFormatValues(false).setUseBom(false).setOutputEncoding("windows-1254");
    EQUAL(text::decode(writer.saveToMemory(), 1254), "a,b;\"tırnak \"\"x\"\"\";1234,5\r\n;;\r\n2469;;\"iki\nsatır\"\r\n");

    Workbook risky;
    risky.getActiveSheet().setCellValueExplicit("A1", "=HYPERLINK(\"http://x\")", DataType::String).setCellValue("B1", -5);
    CsvWriter safe(risky);
    safe.setEscapeFormulas();
    EQUAL(safe.saveToMemory(), "\"'=HYPERLINK(\"\"http://x\"\")\",-5\r\n");
    Workbook empty;
    EQUAL(CsvWriter(empty).saveToMemory(), "");
}

TEST(csv_gidis_donus) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"a;b", 1.25, " boşluklu ", "\"", "'"}, {nullptr, -3, true, "x\ny", "ğ,ş"}});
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

TEST(html_yazma) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Rapor <1>");
    s.setCellValue("A1", "<script>alert('x')</script>").setCellValue("A2", 1234.5).setCellValue("B2", "=A2*2").setCellValue("C5", "köşe").setCellValue("E1", "gizli");
    s.getStyle("A2").getNumberFormat().setFormatCode("#,##0.00");
    s.getStyle("A2").getFont().setBold().setColor("C00000");
    s.mergeCells("A3:C4");
    s.setCellValue("A6", "tehlikeli").setHyperlink("A6", {"javascript:alert(1)"});
    s.setCellValue("A7", "güvenli").setHyperlink("A7", {"https://example.com/?a=1&b=\"2\""});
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
    CHECK(!contains(html, "gizli"));
    CHECK(contains(html, "<title>Rapor &lt;1&gt;</title>"));
    HtmlWriter fragment(wb);
    fragment.setFragment().setSheetIndex(0);
    const std::string part = fragment.saveToMemory();
    EQUAL(part.substr(0, 6), "<table");
    CHECK(!contains(part, "class="));
    CHECK(contains(part, "font-weight:bold"));
}

TEST(html_gizli_satir_birlestirme) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "başlık").mergeCells("A1:C3");
    s.setCellValue("D3", "son");
    s.getColumnDimension("A").setVisible(false);
    s.getRowDimension(1).setVisible(false);
    const std::string html = HtmlWriter(wb).saveToMemory();
    CHECK(contains(html, "colspan=\"2\" rowspan=\"2\">başlık<"));
}
