// Security: small inputs that use a lot of memory or CPU time, stack overflows, code injected into HTML, and
// consistency when memory runs out. Every test here describes a hole that was found and closed.
#include <chrono>
#include <clocale>
#include <random>

#include "check.hpp"
#include "core/access.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

const char kNs[] =
    "xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"";

std::string rels(const std::string& items) {
    return "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">" + items +
        "</Relationships>";
}
std::string relation(const std::string& id, const std::string& type, const std::string& target) {
    return "<Relationship Id=\"" + id + "\" Type=\"http://x/" + type + "\" Target=\"" + target + "\"/>";
}

/// An xlsx with a single sheet made from parts written by hand.
struct Package {
    std::string sheet = "<worksheet " + std::string(kNs) + "><sheetData/></worksheet>";
    std::string sheets = "<sheet name=\"S\" sheetId=\"1\" r:id=\"rId1\"/>";
    std::string styles, strings, sheetRels;
    std::vector<std::pair<std::string, std::string>> extra;

    std::string build() const {
        zip::ZipWriter z;
        z.add("_rels/.rels", rels(relation("rId1", "officeDocument", "xl/workbook.xml")));
        z.add("xl/workbook.xml", "<workbook " + std::string(kNs) + "><sheets>" + sheets + "</sheets></workbook>");
        z.add("xl/_rels/workbook.xml.rels",
            rels(relation("rId1", "worksheet", "worksheets/sheet1.xml") + relation("rId2", "styles", "styles.xml") +
                relation("rId3", "sharedStrings", "sharedStrings.xml")));
        z.add("xl/worksheets/sheet1.xml", sheet);
        if (!styles.empty()) z.add("xl/styles.xml", styles);
        if (!strings.empty()) z.add("xl/sharedStrings.xml", strings);
        if (!sheetRels.empty()) z.add("xl/worksheets/_rels/sheet1.xml.rels", rels(sheetRels));
        for (const auto& [name, data] : extra) z.add(name, data);
        return z.finish();
    }
    std::unique_ptr<Workbook> load(std::uint64_t limit = 0) const {
        XlsxReader reader;
        if (limit > 0) reader.setMaxExpandedSize(limit);
        return reader.loadFromMemory(build());
    }
};

std::string repeat(const std::string& s, std::size_t n) {
    std::string out;
    out.reserve(s.size() * n);
    for (std::size_t i = 0; i < n; ++i) out += s;
    return out;
}

/// A generous upper limit to catch quadratic behavior; linear versions stay far below it.
template <class F>
void quick(const char* name, F&& f, double seconds = 5) {
    const auto start = std::chrono::steady_clock::now();
    f();
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (took < seconds) check::passed();
    else check::fail(__FILE__, __LINE__, std::string(name) + " is too slow: " + std::to_string(took) + " sn");
}

const std::string kPng = "\x89PNG\r\n\x1A\n" + std::string("\0\0\0\rIHDR\0\0\0\x01\0\0\0\x01", 16);

}  // namespace

// --- Stack ---------------------------------------------------------------------------------

TEST(long_operator_chain_does_not_overflow_the_stack) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "=1" + repeat("+1", 300000));
    NEAR(s.getCell("A1").getCalculatedValue().number(), 300001);
    s.setCellValue("A2", "=5" + repeat("%", 5000));
    THROWS(s.getCell("A2").getCalculatedValue(), CalculationException);
    s.setCellValue("A3", "=A1" + repeat(":B2", 5000));
    THROWS(s.getCell("A3").getCalculatedValue(), CalculationException);
    // The chain must not change left associativity or operator precedence.
    s.setCellValue("B1", "=10-3-2*2^3^2/16+-1%*100&\"x\"&1=\"2x1\"");
    CHECK(!s.getCell("B1").getCalculatedValue().boolean());  // "-2x1" = "2x1"
    s.setCellValue("B2", "=100/10/5-3-2");
    NEAR(s.getCell("B2").getCalculatedValue().number(), -3);
    s.setCellValue("B3", "=2^3^2");
    NEAR(s.getCell("B3").getCalculatedValue().number(), 64);
}

TEST(hidden_dependencies_do_not_overflow_the_stack) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    // The cell INDIRECT looks at is not known in advance; every level opens one more nested formula.
    for (std::uint32_t r = 1; r <= 3000; ++r) {
        s.setCellValue(
            1, r, "=" + repeat("ABS(", 150) + "INDIRECT(\"A" + std::to_string(r + 1) + "\")" + repeat(")", 150));
    }
    s.setCellValue(1, 3001, -7);
    NEAR(s.getCell("A1").getCalculatedValue().number(), 7);
    for (int i = 0; i < 40; ++i) {
        const std::string next = i == 39 ? "7" : "ad_" + std::to_string(i + 1);
        wb.addDefinedName({"ad_" + std::to_string(i), repeat("ABS(", 150) + next + repeat(")", 150)});
    }
    s.setCellValue("C1", "=ad_0");
    THROWS(s.getCell("C1").getCalculatedValue(), CalculationException);
}

// --- Growth during calculation ----------------------------------------------------------------

TEST(text_limits) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", std::string(20000, 'x'));
    for (int r = 2; r <= 60; ++r)
        s.setCellValue("A" + std::to_string(r), "=A" + std::to_string(r - 1) + "&A" + std::to_string(r - 1));
    CHECK(s.getCell("A2").getCalculatedValue().error() == ErrorCode::Value);
    CHECK(s.getCell("A60").getCalculatedValue().error() == ErrorCode::Value);
    s.setCellValue("B1", std::string(32767, 'a'));
    s.setCellValue("B2", "=SUBSTITUTE(B1,\"a\",B1)");
    s.setCellValue("B3", "=CONCAT(B1,B1)");
    s.setCellValue("B4", "=TEXTJOIN(\"\",TRUE,B1,B1,B1)");
    s.setCellValue("B5", "=B1&\"\"");
    s.setCellValue("B6", "=SEARCH(\"a*a*a*a*a*b\",B1)");
    s.setCellValue("B7", "=SEARCH(\"b*a\",\"xxabcaa\")");
    s.setCellValue("B8", "=COUNTIF(B1,\"*a*a*a*a*a*b\")");
    for (const char* c : {"B2", "B3", "B4", "B6"}) CHECK(s.getCell(c).getCalculatedValue().error() == ErrorCode::Value);
    EQUAL(s.getCell("B5").getCalculatedValue().string().size(), 32767);
    NEAR(s.getCell("B7").getCalculatedValue().number(), 4);
    NEAR(s.getCell("B8").getCalculatedValue().number(), 0);
    // An emoji is two UTF-16 units; the limit works on those, not on bytes.
    s.setCellValue("C1", "=REPT(\"é\",32767)");
    EQUAL(s.getCell("C1").getCalculatedValue().string().size(), 65534);
}

TEST(large_arrays_and_long_loops) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1048576", 1.0).setCellValue("XFD1", 1.0);
    const auto result = [&](const char* f) { return wb.getCalculation().calculate(f, s); };
    quick(
        "array and loop limits",
        [&] {
            CHECK(result("SUMPRODUCT(ROW(1:1048576)*COLUMN(A:XFD))").isError());
            CHECK(result("CUMIPMT(0.01,1E+15,1,1,1E+15,0)").isError());
            CHECK(result("VDB(1000,1,1E+15,0,1E+14)").isError());
            CHECK(result("DB(1000,1,1E+15,1E+15)").isError());
            EQUAL(result("AMORDEGRC(100,1,2,0,1E+15,0.1)").type(), DataType::Number);
            CHECK(result("HYPGEOMDIST(1E+12,1E+12,1E+13,1E+14)").isNumber());
            CHECK(result("BINOM.DIST.RANGE(1E+12,0.5,0,1E+12)").isNumber());
            CHECK(result("BESSELJ(1,2147483647)").isError());
            CHECK(result("MMULT(SEQUENCE(1000000),SEQUENCE(1,1000000))").isError());
        },
        30);
}

// --- Growth while reading files -------------------------------------------------------------------

TEST(shared_text_is_a_single_copy) {
    Package p;
    p.strings = "<sst " + std::string(kNs) + "><si><t>" + std::string(1000000, 'x') + "</t></si></sst>";
    p.sheet = "<worksheet " + std::string(kNs) + "><sheetData><row r=\"1\">";
    for (int c = 1; c <= 2000; ++c)
        p.sheet += "<c r=\"" + columnLetter(static_cast<std::uint32_t>(c)) + "1\" t=\"s\"><v>0</v></c>";
    p.sheet += "</row></sheetData></worksheet>";
    const auto wb = p.load();
    const Worksheet& s = wb->getSheet(0);
    CHECK(&s.findCell({1, 1})->getValue().string() == &s.findCell({2000, 1})->getValue().string());
}

TEST(shared_formula_bomb) {
    Package p;
    p.sheet = "<worksheet " + std::string(kNs) +
        "><sheetData><row r=\"1\"><c r=\"A1\"><f t=\"shared\" ref=\"A1:A9000\" si=\"0\">1" + repeat("+1", 20000) +
        "</f></c></row>";
    for (int r = 2; r <= 9000; ++r)
        p.sheet += "<row r=\"" + std::to_string(r) + "\"><c r=\"A" + std::to_string(r) +
            "\"><f t=\"shared\" si=\"0\"/></c></row>";
    p.sheet += "</sheetData></worksheet>";
    THROWS(p.load(std::uint64_t{50} << 20), LimitException);
}

TEST(archive_that_lists_the_same_part_repeatedly) {
    Package p;
    p.sheet = "<worksheet " + std::string(kNs) + "><sheetData/><!--" + std::string(4000000, ' ') + "--></worksheet>";
    p.sheets.clear();
    for (int i = 0; i < 5000; ++i)
        p.sheets +=
            "<sheet name=\"S" + std::to_string(i) + "\" sheetId=\"" + std::to_string(i + 1) + "\" r:id=\"rId1\"/>";
    THROWS(p.load(std::uint64_t{200} << 20), LimitException);
}

TEST(thousands_of_sheets_with_the_same_name) {
    Package p;
    p.sheets.clear();
    for (int i = 0; i < 3000; ++i)
        p.sheets += "<sheet name=\"Same name\" sheetId=\"" + std::to_string(i + 1) + "\" r:id=\"rId1\"/>";
    quick("sheets with the same name", [&] {
        const auto wb = p.load();
        EQUAL(wb->getSheetCount(), 3000);
        EQUAL(wb->getSheet(1).getTitle(), "Same name (2)");
        EQUAL(wb->getSheet(2999).getTitle(), "Same name (3000)");
    });
    p.sheets += repeat("<sheet name=\"a\" sheetId=\"1\" r:id=\"rId1\"/>", 8000);
    THROWS(p.load(), LimitException);
}

TEST(repeated_column_ranges) {
    Package p;
    p.sheet = "<worksheet " + std::string(kNs) + "><cols>" +
        repeat("<col min=\"1\" max=\"16384\" width=\"5\" customWidth=\"1\"/>", 100000) +
        "</cols><sheetData/></worksheet>";
    quick("repeated columns", [&] { THROWS(p.load(std::uint64_t{100} << 20), LimitException); });
}

TEST(tens_of_thousands_of_merges_and_names) {
    Package p;
    p.sheet = "<worksheet " + std::string(kNs) + "><sheetData/><mergeCells>";
    for (int r = 1; r <= 60000; ++r)
        p.sheet += "<mergeCell ref=\"A" + std::to_string(r) + ":C" + std::to_string(r) + "\"/>";
    p.sheet += "<mergeCell ref=\"B5:D9\"/><mergeCell ref=\"Z1\"/></mergeCells></worksheet>";
    p.sheets = "<sheet name=\"S\" sheetId=\"1\" r:id=\"rId1\"/></sheets><definedNames>";
    for (int i = 0; i < 60000; ++i)
        p.sheets +=
            "<definedName name=\"name_" + std::to_string(i) + "\">S!$A$" + std::to_string(i + 1) + "</definedName>";
    p.sheets += "</definedNames><sheets>";
    quick(
        "merges and names",
        [&] {
            const auto wb = p.load();
            EQUAL(wb->getSheet(0).getMergedCells().size(), 60000);
            EQUAL(wb->getDefinedNames().size(), 60000);
            CHECK(wb->getDefinedName("NAME_59999") != nullptr);
            // Writers have to stay linear with these numbers too.
            const std::string xlsx = XlsxWriter(*wb).saveToMemory();
            CHECK(xlsx.size() > 100000);
            CHECK(OdsWriter(*wb).saveToMemory().size() > 1000);
            CHECK(HtmlWriter(*wb).saveToMemory().size() > 1000);
        },
        20);
}

TEST(xml_entity_markers) {
    quick("& without a semicolon", [] { EQUAL(xml::unescape(std::string(5000000, '&')).size(), 5000000); });
    EQUAL(xml::unescape("a&amp;b&#x41;&#66;&none;&"), "a&bAB&none;&");
    quick("line break conversion",
        [] { EQUAL(text::replaceAll(repeat("a\r\n", 2000000), "\r\n", "\n").size(), 4000000); });
    EQUAL(text::replaceAll("aXXbXX", "XX", "y"), "ayby");
    EQUAL(text::replaceAll("aaa", "a", ""), "");
}

TEST(sparse_sheets) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1.0).setCellValue("XFD1048576", 2.0);
    THROWS(HtmlWriter(wb).saveToMemory(), WriterException);
    THROWS(CsvWriter(wb).saveToMemory(), WriterException);
    THROWS(s.toArray(), Exception);
    quick("sparse ods", [&] {
        const std::string data = OdsWriter(wb).saveToMemory();
        const auto back = OdsReader().loadFromMemory(data);
        NEAR(back->getSheet(0).getCell("XFD1048576").getValue().number(), 2);
        EQUAL(back->getSheet(0).getCellCount(), 2);
    });
    // A sheet where every row has content and one cell is at the far right: rows × 16,384 columns must not be
    // visited.
    for (std::uint32_t r = 1; r <= 20000; ++r) s.setCellValue(1, r, r);
    quick("wide ods", [&] { CHECK(OdsWriter(wb).saveToMemory().size() > 1000); });
    // Thousands of comments on a sheet where every row is hidden.
    Workbook hidden;
    Worksheet& h = hidden.getActiveSheet();
    h.defaultRowHeight = 0.01;
    for (std::uint32_t r = 1; r <= 20000; ++r) h.getComment("A" + std::to_string(r)) = Comment("x");
    quick("comments on hidden rows", [&] { CHECK(XlsxWriter(hidden).saveToMemory().size() > 1000); });
}

// --- HTML ----------------------------------------------------------------------------------------------

TEST(no_code_gets_into_html_output) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    const std::string evil = "\"><script>alert(1)</script><x y='";
    s.setTitle("a<b>&\"c\"");
    s.setCellValue("A1", evil);
    s.getComment("A1") = Comment(evil);
    s.setCellValue("A2", "click");
    s.setHyperlink("A2", {" java\tscript:alert(1)"});
    s.setCellValue("A3", "click");
    s.setHyperlink("A3", {"https://example.com/\"onmouseover=\"alert(1)"});
    s.getStyle("A4").getFont().setName("Arial\n}</style><script>alert(2)</script>");
    s.setCellValue("A4", 1.0);
    RichText rich;
    Font f;
    f.name = "x&#39;;background:url(//evil.example/a)";
    rich.addRun("rich", f);
    s.setCellValue("A5", rich);
    s.getStyle("A6").getNumberFormat().setFormatCode("\"<b>\"0\"</b>\"");
    s.setCellValue("A6", 5.0);
    Drawing d = Drawing::fromMemory(kPng);
    d.extension = "png\" onerror=\"alert(3)";
    d.name = evil;
    s.addDrawing(d);
    wb.getProperties().title = evil;
    wb.getFormatOptions().language = "tr\"><script>";
    for (const bool fragment : {false, true}) {
        const std::string html = HtmlWriter(wb).setFragment(fragment).saveToMemory();
        for (const char* bad :
            {"<script", "javascript:", "java\tscript", "onerror=\"", "\"onmouseover", "url(//evil", "<b>&"}) {
            if (html.find(bad) == std::string::npos) check::passed();
            else check::fail(__FILE__, __LINE__, std::string("in the HTML output: ") + bad);
        }
        CHECK(html.find("data:image/png;base64,") != std::string::npos);
    }
}

TEST(picture_extension_from_a_file) {
    Package p;
    const std::string name = "xl/media/a.png\" onerror=\"alert(1)";
    p.sheet = "<worksheet " + std::string(kNs) + "><sheetData/><drawing r:id=\"rId1\"/></worksheet>";
    p.sheetRels = relation("rId1", "drawing", "../drawings/drawing1.xml");
    p.extra = {
        {"xl/drawings/drawing1.xml",
            "<wsDr xmlns:a=\"a\" xmlns:r=\"r\"><oneCellAnchor><from><col>0</col><row>0</row></from><ext cx=\"95250\" cy=\"95250\"/><pic><blip r:embed=\"rId1\"/></pic></oneCellAnchor></wsDr>"},
        {"xl/drawings/_rels/drawing1.xml.rels",
            rels(relation("rId1", "image", "../media/a.png&quot; onerror=&quot;alert(1)"))},
        {name, kPng}};
    const auto wb = p.load();
    EQUAL(wb->getSheet(0).getDrawings().size(), 1);
    EQUAL(wb->getSheet(0).getDrawings()[0].extension, "png");
    CHECK(HtmlWriter(*wb).saveToMemory().find("onerror") == std::string::npos);
    const std::string saved = XlsxWriter(*wb).saveToMemory();
    CHECK(zip::ZipReader(saved).contains("xl/media/image1.png"));
    EQUAL(io::imageExtension("random", "../../etc/passwd"), "bin");
    EQUAL(io::imageExtension("random", "a.xyz"), "xyz");
}

TEST(raw_parts_do_not_carry_a_dtd) {
    Package p;
    p.extra = {{"xl/theme/theme1.xml",
        "<!DOCTYPE a [<!ENTITY x SYSTEM \"file:///etc/passwd\">]><theme><clrScheme name=\"&x;\"/></theme>"}};
    zip::ZipWriter z;
    z.add("_rels/.rels", rels(relation("rId1", "officeDocument", "xl/workbook.xml")));
    z.add("xl/workbook.xml",
        "<workbook " + std::string(kNs) +
            "><sheets><sheet name=\"S\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>");
    z.add("xl/_rels/workbook.xml.rels",
        rels(relation("rId1", "worksheet", "worksheets/sheet1.xml") + relation("rId2", "theme", "theme/theme1.xml")));
    z.add("xl/worksheets/sheet1.xml", p.sheet);
    z.add("xl/theme/theme1.xml", p.extra[0].second);
    const auto wb = XlsxReader().loadFromMemory(z.finish());
    const std::string saved = XlsxWriter(*wb).saveToMemory();
    CHECK(zip::ZipReader(saved).read("xl/theme/theme1.xml").find("ENTITY") == std::string::npos);
}

// --- Helper structures ------------------------------------------------------------------------------------

TEST(range_set_compared_with_a_plain_list) {
    std::mt19937 random(7);
    for (int round = 0; round < 60; ++round) {
        std::vector<CellRange> ranges;
        for (int i = 0; i < 80; ++i) {
            const std::uint32_t r = round % 3 == 0 ? 1048500 + random() % 70 : 1 + random() % 120,
                                c = 1 + random() % 40;
            ranges.emplace_back(c, r, c + random() % 6,
                std::min(kMaxRow, r + static_cast<std::uint32_t>(random() % (round % 2 ? 4 : 60))));
        }
        const std::vector<CellRange> kept = detail::keepDisjoint(ranges);
        CHECK(!kept.empty());
        bool disjoint = true, maximal = true;
        for (std::size_t i = 0; i < kept.size(); ++i) {
            for (std::size_t k = i + 1; k < kept.size(); ++k) disjoint = disjoint && !kept[i].intersects(kept[k]);
        }
        for (const CellRange& r : ranges)
            maximal =
                maximal && std::any_of(kept.begin(), kept.end(), [&](const CellRange& k) { return k.intersects(r); });
        CHECK(disjoint && maximal);
        detail::RangeSet set;
        set.assign(kept);
        bool same = true;
        for (int i = 0; i < 3000; ++i) {
            const CellAddress a{1 + static_cast<std::uint32_t>(random() % 50),
                round % 3 == 0 ? 1048500 + static_cast<std::uint32_t>(random() % 77)
                               : 1 + static_cast<std::uint32_t>(random() % 200)};
            const auto expected =
                std::find_if(kept.begin(), kept.end(), [&](const CellRange& r) { return r.contains(a); });
            const CellRange* found = a.row > kMaxRow ? nullptr : set.find(a);
            same = same && (expected == kept.end() ? found == nullptr : found && *found == *expected);
        }
        CHECK(same);
    }
}

TEST(grid_positions) {
    std::mt19937 random(11);
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (int i = 0; i < 60; ++i) {
        RowDimension& r = s.getRowDimension(1 + random() % 200);
        r.height = random() % 3 ? static_cast<double>(random() % 60) : -1;
        r.visible = random() % 4 != 0;
        ColumnDimension& c = s.getColumnDimension(1 + random() % 80);
        c.width = random() % 3 ? static_cast<double>(random() % 30) : -1;
        c.visible = random() % 4 != 0;
    }
    io::RowHeights automatic;
    for (int i = 0; i < 40; ++i) automatic[1 + random() % 220] = static_cast<double>(random() % 50);
    const io::Grid grid(s, &automatic);
    bool same = true;
    for (int i = 0; i < 400; ++i) {
        // Has to give the same result as the old method that advances one by one.
        const io::GridPoint from{1 + static_cast<std::uint32_t>(random() % 70),
            1 + static_cast<std::uint32_t>(random() % 180), static_cast<int>(random() % 40),
            static_cast<int>(random() % 15)};
        const int width = static_cast<int>(random() % 3000), height = static_cast<int>(random() % 3000);
        io::GridPoint slow = from;
        slow.x += width;
        slow.y += height;
        while (slow.x >= grid.columnWidth(slow.column)) slow.x -= grid.columnWidth(slow.column++);
        while (slow.y >= grid.rowHeight(slow.row)) slow.y -= grid.rowHeight(slow.row++);
        const io::GridPoint fast = grid.advance(from, width, height);
        same = same && slow.column == fast.column && slow.row == fast.row && slow.x == fast.x && slow.y == fast.y;
        int w = 0, h = 0;
        grid.distance(from, fast, w, h);
        same = same && w == width && h == height;
    }
    CHECK(same);
}

TEST(defined_name_index) {
    Workbook wb;
    Worksheet& a = wb.getActiveSheet();
    Worksheet& b = wb.createSheet("B");
    wb.addDefinedName({"Rate", "1"});
    wb.addDefinedName({"RATE", "2", &b});
    wb.addDefinedName({"rate", "3"});  // same name (case-insensitive): overwrites
    EQUAL(wb.getDefinedNames().size(), 2);
    EQUAL(wb.getDefinedName("Rate", &a)->formula, "3");
    EQUAL(wb.getDefinedName("Rate", &b)->formula, "2");
    wb.addDefinedName({"Größe", "4"});
    wb.removeDefinedName("rate");
    CHECK(wb.getDefinedName("rate") == nullptr);
    EQUAL(wb.getDefinedName("rate", &b)->formula, "2");
    EQUAL(wb.getDefinedName("GRÖßE")->formula, "4");
    wb.removeSheetByIndex(1);
    EQUAL(wb.getDefinedNames().size(), 1);
    EQUAL(wb.getDefinedName("größe")->formula, "4");
}

namespace {
int interruptCalls = 0;
struct Stopped {};
void stopAfterThree() {
    if (++interruptCalls > 3) throw Stopped();
}
}  // namespace

TEST(interrupting_from_outside) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (std::uint32_t r = 1; r <= 20000; ++r)
        s.setCellValue(1, r, r * 1.5)
            .setCellValue(2, r, "=A" + std::to_string(r) + "*2")
            .setCellValue(3, r, "text " + std::to_string(r));
    s.setCellValue("E1", "=SUMPRODUCT(A1:A20000,B1:B20000)");
    std::vector<std::pair<FileFormat, std::string>> files;
    for (const FileFormat f : {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv})
        files.emplace_back(f, IOFactory::createWriter(wb, f)->saveToMemory());
    setInterruptHandler(stopAfterThree);
    const auto stops = [](auto&& f) {
        interruptCalls = 0;
        try {
            f();
        } catch (const Stopped&) {
            return true;
        }
        return false;
    };
    for (const auto& [format, data] : files) {
        CHECK(stops([&, f = format, &d = data] { IOFactory::createReader(f)->loadFromMemory(d); }));
        CHECK(stops([&, f = format] { IOFactory::createWriter(wb, f)->saveToMemory(); }));
    }
    CHECK(stops([&] { HtmlWriter(wb).saveToMemory(); }));
    wb.getCalculation().clearCache();
    CHECK(stops([&] { s.getCell("E1").getCalculatedValue(); }));
    setInterruptHandler(nullptr);
    // An interrupted operation does not damage the workbook.
    NEAR(s.getCell("B20000").getCalculatedValue().number(), 60000);
    CHECK(XlsxWriter(wb).saveToMemory().size() > 1000);
}

TEST(independence_from_the_system_locale) {
    // Environments such as PHP can change the decimal separator with setlocale; files must not be affected.
    const auto write = [] {
        Workbook wb;
        Worksheet& s = wb.getActiveSheet();
        s.setCellValue("A1", 1234.5)
            .setCellValue("A2", 0.6041666782)
            .setCellValue("A3", 46000.75)
            .setCellValue("A4", "=1.5*2");
        s.getStyle("A2").getNumberFormat().setFormatCode("hh:mm:ss.000");
        s.getStyle("A3").getNumberFormat().setFormatCode("yyyy-mm-dd hh:mm");
        s.getColumnDimension(1).width = 12.5;
        wb.getProperties().created = wb.getProperties().modified = 1700000000;
        std::string all;
        for (const FileFormat f :
            {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv, FileFormat::Html})
            all += IOFactory::createWriter(wb, f)->saveToMemory();
        return all + s.getCell("A1").getFormattedValue() + s.getCell("A4").getFormattedValue();
    };
    const std::string plain = write();
    const std::string before = std::setlocale(LC_ALL, nullptr);
    bool changed = false;
    for (const char* name : {"tr_TR.UTF-8", "tr_TR.utf8", "de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8"}) {
        if (!std::setlocale(LC_ALL, name)) continue;
        changed = true;
        CHECK(write() == plain);
    }
    std::setlocale(LC_ALL, before.c_str());
    if (!changed) check::passed();  // no locale with a decimal comma is installed on the system
}

TEST(date_and_top_n_filters) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "Date").setCellValue("B1", "Amount");
    const double today = std::floor(Date::now());
    const DateTime now = Date::fromSerial(today);
    const double dates[] = {
        today, today - 1, Date::toSerial(now.year - 1, 3, 5), Date::toSerial(now.year, now.month, 1), today + 400, 0};
    for (std::uint32_t i = 0; i < 6; ++i) {
        if (i < 5) s.setCellValue(1, i + 2, dates[i]);
        else s.setCellValue(1, i + 2, "text");
        s.setCellValue(2, i + 2, (i + 1) * 10);
    }
    s.getStyle("A2:A7").getNumberFormat().setFormatCode("yyyy-mm-dd");
    const auto visible = [&](const std::function<void(AutoFilter&)>& set) {
        AutoFilter& filter = s.setAutoFilter("A1:B7");
        set(filter);
        s.applyAutoFilter();
        std::string rows;
        for (std::uint32_t r = 2; r <= 7; ++r) {
            const auto it = s.getRowDimensions().find(r);
            if (it == s.getRowDimensions().end() || it->second.visible) rows += std::to_string(r);
        }
        return rows;
    };
    EQUAL(visible([](AutoFilter& f) { f.column("B").top = AutoFilter::Top{2, false, false}; }), "67");
    EQUAL(visible([](AutoFilter& f) { f.column("B").top = AutoFilter::Top{50, true, true}; }), "234");
    EQUAL(visible([](AutoFilter& f) { f.column("B").dynamic = "aboveAverage"; }), "567");
    EQUAL(visible([](AutoFilter& f) { f.column("B").dynamic = "belowAverage"; }), "234");
    EQUAL(visible([](AutoFilter& f) { f.column("A").dynamic = "today"; }), now.day == 1 ? "25" : "2");
    EQUAL(visible([](AutoFilter& f) { f.column("A").dynamic = "yesterday"; }), now.day == 2 ? "35" : "3");
    EQUAL(visible([](AutoFilter& f) { f.column("A").dynamic = "lastYear"; }),
        now.month == 1 && now.day == 1 ? "34" : "4");
    EQUAL(visible([&](AutoFilter& f) { f.column("A").dateGroups = {{now.year - 1, 3}}; }), "4");
    EQUAL(visible([&](AutoFilter& f) { f.column("A").dynamic = "M3"; }).find('4') != std::string::npos, true);
    // The same criteria must remain after writing to xlsx and reading back.
    AutoFilter& filter = s.setAutoFilter("A1:B7");
    filter.column("A").dateGroups = {{2026, 5, 7}, {2025}};
    filter.column("A").values = {"text"};
    filter.column("B").top = AutoFilter::Top{15, true, true};
    const auto back = XlsxReader().loadFromMemory(XlsxWriter(wb).saveToMemory());
    const AutoFilter& read = *back->getSheet(0).getAutoFilter();
    EQUAL(read.columns.at(1).dateGroups.size(), 2);
    EQUAL(read.columns.at(1).dateGroups[0].day, 7);
    EQUAL(read.columns.at(1).dateGroups[1].month, -1);
    EQUAL(read.columns.at(1).values.at(0), "text");
    CHECK(read.columns.at(2).top && read.columns.at(2).top->percent && read.columns.at(2).top->bottom);
    NEAR(read.columns.at(2).top->count, 15);
}

TEST(memory_limit_of_readers) {
    // With any limit, a file is read completely or refused; there is never a workbook with something missing.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (std::uint32_t row = 1; row <= 60; ++row)
        s.setCellValue(1, row, "text " + std::to_string(row))
            .setCellValue(2, row, row)
            .setCellValue(3, row, "=B" + std::to_string(row) + "*2");
    for (int i = 0; i < 5; ++i)
        s.addDrawing(Drawing::fromMemory("GIF89a" + std::string(2000, static_cast<char>('a' + i))));
    s.getComment("A1") = Comment("a comment");
    s.setHyperlink("A2", {"https://example.com"});
    s.addDataValidation("B1", DataValidation::whole(1, 9));
    s.addConditionalRule("B1", ConditionalRule::dataBar("638EC6"));
    s.mergeCells("E1:F2");
    for (const char* type : {"Xlsx", "Xls", "Ods", "Csv"}) {
        const std::string data = IOFactory::createWriter(wb, type)->saveToMemory();
        const auto summary = [](const Workbook& book) {
            const Worksheet& sheet = book.getSheet(0);
            return std::to_string(sheet.getCellCount()) + " " + std::to_string(sheet.getDrawings().size()) + " " +
                std::to_string(sheet.getComments().size()) + " " + std::to_string(sheet.getHyperlinks().size()) + " " +
                std::to_string(sheet.getDataValidations().size()) + " " +
                std::to_string(sheet.getConditionalFormats().size()) + " " +
                std::to_string(sheet.getMergedCells().size());
        };
        const std::string complete = summary(*IOFactory::createReader(type)->loadFromMemory(data));
        int refused = 0, read = 0;
        for (std::uint64_t limit = 1; limit < 4000000; limit += limit / 16 + 1) {
            const auto reader = IOFactory::createReader(type);
            reader->setMaxExpandedSize(limit);
            try {
                check::equal(__FILE__, __LINE__,
                    (std::string(type) + " with a limit of " + std::to_string(limit)).c_str(),
                    summary(*reader->loadFromMemory(data)), complete);
                ++read;
            } catch (const LimitException&) {
                ++refused;
                if (read > 0)
                    check::fail(
                        __FILE__, __LINE__, std::string(type) + " was refused although a smaller limit was enough");
            }
        }
        check::equal(__FILE__, __LINE__, type, read > 0, true);
        check::equal(
            __FILE__, __LINE__, type, refused > 0, std::string(type) != "Csv");  // text does not grow when it is read
    }
}
