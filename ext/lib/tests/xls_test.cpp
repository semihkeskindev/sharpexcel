// The xls format in detail: formulas as tokens, what the writer does with things xls does not know, and records that
// this library does not write itself (Excel 95 files, links to other workbooks...).
#include <functional>
#include <vector>

#include "check.hpp"
#include "io/biff.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"

using namespace sharpexcel;
using biff::Bytes;

namespace {

std::unique_ptr<Workbook> reload(Workbook& wb) {
    return XlsReader().loadFromMemory(IOFactory::createWriter(wb, "Xls")->saveToMemory());
}

/// Puts records together into a workbook stream with one sheet.
class RawBook {
public:
    explicit RawBook(unsigned version) : version_(version) {}
    RawBook& global(unsigned id, const Bytes& data) { return add(globals_, id, data); }
    RawBook& sheet(unsigned id, const Bytes& data) { return add(sheet_, id, data); }
    /// A cell with a formula: its tokens, the data that follows them, and the stored result.
    RawBook& formula(unsigned row, const Bytes& tokens, const Bytes& extra = {}, double result = 1) {
        return sheet(0x0006,
            Bytes()
                .u16(row)
                .u16(0)
                .u16(0)
                .f64(result)
                .u16(0)
                .u32(0)
                .u16(static_cast<unsigned>(tokens.size()))
                .raw(tokens.str())
                .raw(extra.str()));
    }
    std::string stream() const {
        std::string out;
        const Bytes begin = Bytes().u16(version_).u16(5).u32(0).u32(0).u32(0);
        add(out, 0x0809, begin);
        out += globals_;
        Bytes bound;
        bound.u32(static_cast<std::uint32_t>(out.size() + (version_ == 0x0600 ? 16 : 15) + 4)).u8(0).u8(0).u8(4);
        if (version_ == 0x0600) bound.u8(0);
        add(out, 0x0085, bound.raw("Data"));
        add(out, 0x000A, {});
        add(out, 0x0809, Bytes().u16(version_).u16(0x10).u32(0).u32(0).u32(0));
        out += sheet_;
        add(out, 0x000A, {});
        return out;
    }
    std::unique_ptr<Workbook> load() const {
        return XlsReader().loadFromMemory(ole::write({{version_ == 0x0600 ? "Workbook" : "Book", stream()}}));
    }

private:
    RawBook& add(std::string& target, unsigned id, const Bytes& data) {
        const RawBook& self = *this;
        self.add(target, id, data);
        return *this;
    }
    void add(std::string& target, unsigned id, const Bytes& data) const {
        target += Bytes().u16(id).u16(static_cast<unsigned>(data.size())).raw(data.str()).str();
    }
    unsigned version_;
    std::string globals_, sheet_;
};

}  // namespace

TEST(xls_formulas) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Data").fromArray({{1, 2, 3}, {4, 5, 6}});
    wb.createSheet("Second sheet").setCellValue("A1", 10);
    wb.createSheet("Third");
    wb.addNamedRange("Total", s, "A1:C2");
    wb.addDefinedName({"Local", "Data!$B$2", &s});
    const std::vector<std::string> formulas = {"TRUE", "FALSE", "#N/A", "#REF!", "#NAME?", "#NUM!", "#VALUE!", "#NULL!",
        "#DIV/0!", "\"a\"\"b\"", "1.5", "70000", "-A1", "+A1", "A1%", "(A1+B1)*2^3/4-1", "A1&\"x\"", "A1<B1", "A1<=B1",
        "A1=B1", "A1>=B1", "A1>B1", "A1<>B1", "SUM(A1:C2 B1:B2)", "SUM((A1,B2,C1:C2))", "SUM(A1:INDEX(A1:C2,2,3))",
        "SUM({1,2;3,4})", "INDEX({1,\"two\";TRUE,#N/A},1,2)", "SUM(A:A)", "SUM($A:$C)", "SUM(1:1)", "SUM($1:$2)",
        "$A$1+A$1+$A1", "'Second sheet'!A1", "SUM('Second sheet'!$A$1:$B$2)", "SUM('Data:Third'!A1)",
        "SUM('Data:Second sheet'!A1)", "SUM(Total)", "Local+1", "IF(A1,,2)", "IF(A1>0,\"yes\",\"no\")", "PI()",
        "ROUND(A1,2)", "FIXED(A1,2)", "VLOOKUP(1,A1:C2,2,FALSE)", "EDATE(45000,1)", "WEEKNUM(45000)", "IFERROR(A1/0,5)",
        "SUMIFS(A1:A2,B1:B2,\">1\")", "TEXT(A1,\"0.00\")", "OFFSET(A1,1,1)", "INDIRECT(\"A1\")", "CHOOSE(2,A1,B1)",
        "SUMPRODUCT(A1:A2*B1:B2)"};
    for (std::uint32_t i = 0; i < formulas.size(); ++i) s.setCellValue(6, i + 1, "=" + formulas[i]);
    s.setCellValue("G1", "=FIXED(A1)");
    s.setArrayFormula("H1:H2", "=A1:A2*2");
    const auto back = reload(wb);
    const Worksheet& r = back->getSheet(0);
    for (std::uint32_t i = 0; i < formulas.size(); ++i) {
        const Cell* cell = r.findCell({6, i + 1});
        if (!cell || !cell->isFormula()) {
            check::fail(__FILE__, __LINE__, formulas[i] + " is no longer a formula");
            continue;
        }
        check::equal(__FILE__, __LINE__, "formula", cell->getValue().formula().text, formulas[i]);
        const CellValue before = s.getCell(6, i + 1).getCalculatedValue();
        check::equal(__FILE__, __LINE__, formulas[i].c_str(), cell->getOldCalculatedValue(), before);
        check::equal(__FILE__, __LINE__, formulas[i].c_str(), cell->getCalculatedValue(), before);
    }
    EQUAL(r.findCell("G1")->getValue().formula().text, "FIXED(A1,2)");  // the number of decimals is mandatory in xls
    EQUAL(r.findCell("H2")->getWorksheet().getArrayFormulaRanges().at(0).toString(), "H1:H2");
}

TEST(xls_formulas_it_cannot_express) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 7);
    const std::string longText(300, 'x');
    s.setCellValue("B1", "=A1+LEN(\"" + longText + "\")")
        .setCellValue("B2", "=A70000+1")
        .setCellValue("B3", "=Nowhere+1")
        .setCellValue("B4", "=PROPER(1,2)")
        .setCellValue("B5", "=ZZ1");
    std::string many = "=CONCAT(1";
    for (int i = 0; i < 30; ++i) many += ",1";
    s.setCellValue("B6", many + ")");
    std::string sum = "=0";
    for (int i = 0; i < 4000; ++i) sum += "+1";
    s.setCellValue("B7", sum);
    wb.addDefinedName({"TooFar", "Sheet1!$A$70000"});
    DifferentialStyle style;
    style.bold = true;
    s.addConditionalRule("C1", ConditionalRule::expression("A70000>1", style));
    s.addConditionalRule("C2", ConditionalRule::colorScale("FF0000", "00FF00"));
    s.addDataValidation("D1", DataValidation::listFromRange("$A$70000"));
    s.addDataValidation("A70000", DataValidation::whole(1, 2));
    s.addConditionalRule("A70000", ConditionalRule::expression("A1>1", style));
    s.setHyperlink("A70000", {"https://example.com"});
    s.getComment("A70000") = Comment("far away");
    const auto back = reload(wb);
    const Worksheet& r = back->getSheet(0);
    // The result is written instead of the formula.
    EQUAL(r.findCell("B1")->getValue(), 307);
    EQUAL(r.findCell("B2")->getValue(), 1);
    EQUAL(r.findCell("B3")->getValue(), ErrorCode::Name);
    EQUAL(r.findCell("B5")->getValue(), 0);
    EQUAL(r.findCell("B6")->getValue(), "1111111111111111111111111111111");
    EQUAL(r.findCell("B7")->getValue(), 4000);
    EQUAL(back->getDefinedName("TooFar")->formula, "#REF!");
    CHECK(r.getConditionalFormats().empty() && r.getDataValidations().empty() && r.getHyperlinks().empty() &&
        r.getComments().empty());
}

TEST(xls_sheet_settings) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("It's");
    s.setCellValue("A1", 1);
    s.getPageSetup()
        .setRowsToRepeatAtTop(1, 2)
        .setColumnsToRepeatAtLeft("A", "B")
        .setPrintArea("A1:C9 E1:F9")
        .setFirstPageNumber(5)
        .setHorizontalCentered()
        .setPrintGridlines()
        .setPrintHeadings();
    s.getProtection().setSheet().setPassword("secret");
    s.getProtection().protectObjects = s.getProtection().protectScenarios = true;
    s.tabColor = Color("123456");
    s.defaultColumnWidth = 20;
    s.defaultRowHeight = 25;
    s.viewMode = SheetViewMode::PageBreakPreview;
    s.zoomScale = 150;
    s.rightToLeft = true;
    s.summaryBelow = false;
    s.addRowBreak(4).addColumnBreak("C");
    s.setHyperlink("A3", {"https://example.com/ü", "the tip"}).setHyperlink("A4", {"sheet://'It''s'!B2", "inside"});
    for (std::uint32_t r = 1; r <= 2500; ++r) s.mergeCells("J" + std::to_string(r) + ":K" + std::to_string(r));
    DifferentialStyle style;
    style.italic = true;
    style.strikethrough = true;
    style.underline = Underline::DoubleAccounting;
    style.borders = Borders::all(BorderStyle::Thin, Color("00FF00"));
    style.borders->right = {};
    style.fill = Fill();
    style.fill->type = FillType::DarkGrid;
    style.fill->startColor = Color::red();
    style.fill->endColor = Color::blue();
    s.addConditionalRule("A1:B2 D4", ConditionalRule::between("1", "5", style));
    using Type = ConditionalRule::Type;
    for (const Type type : {Type::ContainsText, Type::NotContainsText, Type::BeginsWith, Type::EndsWith,
             Type::ContainsBlanks, Type::NotContainsBlanks, Type::ContainsErrors, Type::NotContainsErrors}) {
        ConditionalRule rule = ConditionalRule::containsText("a\"b", style);
        rule.type = type;
        s.addConditionalRule("M" + std::to_string(10 + static_cast<int>(type)), rule);
    }
    wb.getSecurity().lockStructure = true;
    const auto back = reload(wb);
    const Worksheet& r = back->getSheet(0);
    const PageSetup& p = r.getPageSetup();
    CHECK(p.repeatRows == std::pair(1u, 2u) && p.repeatColumns == std::pair(1u, 2u));
    EQUAL(rangeListToString(p.printArea), "A1:C9 E1:F9");
    EQUAL(p.firstPageNumber, 5);
    CHECK(p.horizontalCentered && p.printGridlines && p.printHeadings);
    CHECK(r.getProtection().enabled && r.getProtection().protectObjects && r.getProtection().protectScenarios);
    EQUAL(r.getProtection().passwordHash, "DAA7");
    EQUAL(r.tabColor->toHex(), "FF123456");
    NEAR(r.defaultColumnWidth, 20);
    NEAR(r.defaultRowHeight, 25);
    CHECK(r.viewMode == SheetViewMode::PageBreakPreview && r.rightToLeft && !r.summaryBelow);
    EQUAL(r.zoomScale, 150);
    EQUAL(r.rowBreaks.at(0), 4);
    EQUAL(r.columnBreaks.at(0), 3);
    EQUAL(r.getHyperlinks().at(CellAddress::parse("A3")).url, "https://example.com/ü");
    EQUAL(r.getHyperlinks().at(CellAddress::parse("A3")).tooltip, "the tip");
    EQUAL(r.getHyperlinks().at(CellAddress::parse("A4")).url, "sheet://'It''s'!B2");
    EQUAL(r.getMergedCells().size(), 2500);
    CHECK(back->getSecurity().lockStructure);
    const ConditionalFormat& format = r.getConditionalFormats().at(0);
    EQUAL(rangeListToString(format.ranges), "A1:B2 D4");
    const ConditionalRule& rule = format.rules.at(0);
    CHECK(rule.op == ConditionalRule::Operator::Between && rule.formulas == std::vector<std::string>({"1", "5"}));
    CHECK(rule.style.italic == true && rule.style.strikethrough == true &&
        rule.style.underline == Underline::DoubleAccounting);
    EQUAL(rule.style.borders->left.style, BorderStyle::Thin);
    EQUAL(rule.style.borders->right.style, BorderStyle::None);
    EQUAL(rule.style.borders->bottom.color.toHex(), "FF00FF00");
    EQUAL(rule.style.fill->type, FillType::DarkGrid);
    EQUAL(rule.style.fill->startColor.toHex(), "FFFF0000");
    EQUAL(rule.style.fill->endColor.toHex(), "FF0000FF");
    // Rules that xls does not know are written as formulas.
    const char* const expected[] = {"NOT(ISERROR(SEARCH(\"a\"\"b\",M12)))", "ISERROR(SEARCH(\"a\"\"b\",M13))",
        "LEFT(M14,LEN(\"a\"\"b\"))=\"a\"\"b\"", "RIGHT(M15,LEN(\"a\"\"b\"))=\"a\"\"b\"", "LEN(TRIM(M16))=0",
        "LEN(TRIM(M17))>0", "ISERROR(M18)", "NOT(ISERROR(M19))"};
    for (std::size_t i = 0; i < std::size(expected); ++i)
        EQUAL(r.getConditionalFormats().at(i + 1).rules.at(0).formulas.at(0), expected[i]);
}

TEST(xls_colors_and_pictures) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    // xls has a palette of 56 colors; the ones that do not fit get the nearest color.
    for (std::uint32_t i = 0; i < 80; ++i)
        s.getStyle(1, i + 1).getFill().setSolid(
            Color::rgb(static_cast<std::uint8_t>(i * 3), 100, static_cast<std::uint8_t>(255 - i * 3)));
    const std::string bmp = "BM" +
        Bytes()
            .u32(70)
            .u32(0)
            .u32(54)
            .u32(40)
            .u32(2)
            .u32(2)
            .u16(1)
            .u16(24)
            .u32(0)
            .u32(16)
            .zeros(16)
            .raw(std::string(16, '\x7F'))
            .str();
    const std::string jpeg = Bytes()
                                 .raw("\xFF\xD8\xFF\xC0")
                                 .u8(0)
                                 .u8(11)
                                 .u8(8)
                                 .u8(0)
                                 .u8(20)
                                 .u8(0)
                                 .u8(10)
                                 .u8(1)
                                 .u8(1)
                                 .u8(0x11)
                                 .u8(0)
                                 .raw("\xFF\xD9")
                                 .str();
    const std::string gif = "GIF89a" +
        Bytes()
            .u16(2)
            .u16(1)
            .u8(0x80)
            .u8(0)
            .u8(0)
            .raw(std::string("\xFF\0\0\0\0\xFF", 6))
            .u8(0x2C)
            .u16(0)
            .u16(0)
            .u16(2)
            .u16(1)
            .u8(0)
            .u8(2)
            .u8(2)
            .raw("\x44\x0A")
            .u8(0)
            .u8(0x3B)
            .str();
    s.addDrawing(Drawing::fromMemory(bmp).setCoordinates("C1").setSize(20, 20));
    s.addDrawing(Drawing::fromMemory(bmp).setCoordinates("C5").setSize(20, 20).setRotation(-45));
    s.addDrawing(Drawing::fromMemory(jpeg).setCoordinates("C9"));
    s.addDrawing(Drawing::fromMemory(gif).setCoordinates("C13").setSize(20, 20));
    Drawing unknown = Drawing::fromMemory(jpeg);
    unknown.data = "something else";
    s.addDrawing(unknown.setCoordinates("C17"));
    s.addDrawing(Drawing::fromMemory(jpeg).setCoordinates("A70000"));
    const auto back = reload(wb);
    const Worksheet& r = back->getSheet(0);
    for (std::uint32_t i = 0; i < 80; ++i) {
        const std::uint32_t color = r.findCell({1, i + 1})->getStyle().fill.startColor.resolve();
        CHECK(std::abs(static_cast<int>(color >> 16 & 0xFF) - static_cast<int>(i * 3)) <= 90);
        EQUAL(color >> 8 & 0xFF, 100);
    }
    EQUAL(r.getDrawings().size(), 4);
    EQUAL(r.getDrawings().at(0).extension, "bmp");
    CHECK(r.getDrawings().at(0).data == bmp);
    CHECK(r.getDrawings().at(1).data == bmp);
    EQUAL(r.getDrawings().at(1).rotation, 315);
    CHECK(r.getDrawings().at(2).data == jpeg);
    EQUAL(r.getDrawings().at(3).extension, "png");
    EQUAL(r.getDrawings().at(3).anchor.toString(), "C13");
}

TEST(xls_records_of_excel_95) {
    RawBook book(0x0500);
    book.global(0x0042, Bytes().u16(1250));
    for (int i = 0; i < 5; ++i)
        book.global(0x0031, Bytes().u16(240).u16(2).u16(10).u16(700).u16(0).u8(1).u8(0).u8(0).u8(0).u8(5).raw("Arial"));
    book.global(0x041E, Bytes().u16(164).u8(4).raw("0.00"));
    for (int i = 0; i < 17; ++i)
        book.global(0x00E0, Bytes().u16(i == 16 ? 5 : 0).u16(i == 16 ? 164 : 0).u16(1).u8(0x28 | 2).u8(0).zeros(8));
    book.global(0x0023, Bytes().zeros(6).u8(1).raw("x"));
    book.global(0x0017, Bytes().u8(1).raw("x"));
    const auto cell = [](unsigned row, unsigned column) { return Bytes().u16(row).u16(column).u16(16); };
    book.sheet(0x0204, cell(0, 0).u16(4).raw("\xBF\xF3\xB3w"));  // "żółw" in windows-1250
    book.sheet(0x00D6, cell(0, 1).u16(4).raw("rich").u8(0));
    book.sheet(0x0203, cell(1, 0).f64(2.5));
    book.sheet(0x027E, cell(1, 1).u32(0x40040000));  // 2.5
    book.sheet(0x027E, cell(1, 2).u32(0x40040001));  // 2.5 / 100
    book.sheet(0x027E, cell(1, 3).u32(static_cast<std::uint32_t>(-5) << 2 | 2));
    book.sheet(0x00BD, Bytes().u16(2).u16(0).u16(16).u32(7 << 2 | 2).u16(16).u32(8 << 2 | 3).u16(1));
    book.sheet(0x00BE, Bytes().u16(3).u16(0).u16(16).u16(16).u16(1));
    book.sheet(0x0205, cell(4, 0).u8(0x2A).u8(1));
    book.sheet(0x0006, cell(5, 0).u8(0).zeros(5).u16(0xFFFF).u16(0).u32(0).u16(3).raw(std::string("\x1E\x01\0", 3)));
    book.sheet(0x0207, Bytes().u16(6).raw("result"));
    book.sheet(0x0099, Bytes().u16(12 * 256))
        .sheet(0x0063, Bytes().u16(1))
        .sheet(0x0014, Bytes().u8(5).raw("title"))
        .sheet(0x001B, Bytes().u16(1).u16(3));
    book.sheet(0x001C, Bytes().u16(0).u16(0).u16(3).raw("old"));  // comments of Excel 95 are left out
    const auto wb = book.load();
    const Worksheet& s = wb->getSheet(0);
    EQUAL(s.getTitle(), "Data");
    EQUAL(s.findCell("A1")->getValue(), "żółw");
    EQUAL(s.findCell("B1")->getValue(), "rich");
    EQUAL(s.findCell("A2")->getFormattedValue(), "2.50");
    EQUAL(s.findCell("B2")->getValue(), 2.5);
    NEAR(s.findCell("C2")->getValue().number(), 0.025);
    EQUAL(s.findCell("D2")->getValue(), -5);
    EQUAL(s.findCell("A3")->getValue(), 7);
    NEAR(s.findCell("B3")->getValue().number(), 0.08);
    CHECK(s.findCell("A4")->getValue().isNull());
    EQUAL(s.findCell("A5")->getValue(), ErrorCode::NA);
    EQUAL(s.findCell("A6")->getValue(), "result");  // the tokens of Excel 95 are different; the result is kept
    const Style& style = s.findCell("A1")->getStyle();
    CHECK(style.font.bold && style.font.italic);
    EQUAL(style.font.name, "Arial");
    EQUAL(style.font.size, 12);
    EQUAL(style.alignment.horizontal, HorizontalAlignment::Center);
    CHECK(style.alignment.wrapText);
    EQUAL(s.defaultColumnWidth, 12);
    CHECK(s.getProtection().protectObjects);
    EQUAL(s.getHeaderFooter().oddHeader, "title");
    EQUAL(s.rowBreaks.at(0), 3);
    CHECK(s.getComments().empty());
}

TEST(xls_tokens_of_other_programs) {
    RawBook book(0x0600);
    // Other workbooks: book 1 with a sheet and a name; book 0 is the file itself.
    book.global(0x01AE, Bytes().u16(1).u16(0x0401));
    book.global(0x01AE, Bytes().u16(1).string("other.xls", 2).string("Rates's", 2));
    book.global(0x0023, Bytes().zeros(6).string("Factor", 1));
    book.global(
        0x0017, Bytes().u16(4).u16(1).u16(0).u16(0).u16(0).u16(0).u16(0).u16(1).u16(9).u16(9).u16(9).u16(0).u16(0));
    book.global(0x0018,
        Bytes().u16(0).u8(0).u8(4).u16(3).u16(0).u16(0).u32(0).u8(0).raw("Name").raw(std::string("\x1E\x05\0", 3)));
    const std::string one("\x1E\x01\0", 3), cell("\x24\0\0\x02\xC0", 5);  // 1 and C1
    std::vector<std::pair<Bytes, std::string>> cases;
    cases.push_back({Bytes().u8(0x3A).u16(0).u16(1).u16(1), "'[1]Rates''s'!$B$2"});
    cases.push_back({Bytes().u8(0x3A).u16(2).u16(1).u16(1), "'[1]Sheet1'!$B$2"});
    cases.push_back({Bytes().u8(0x39).u16(0).u16(1).u16(0).raw(one).u8(0x05), "[1]!Factor*1"});
    cases.push_back({Bytes().u8(0x39).u16(0).u16(7).u16(0), "#NAME?"});
    cases.push_back({Bytes().u8(0x39).u16(1).u16(1).u16(0), "Name"});
    cases.push_back({Bytes().u8(0x39).u16(3).u16(1).u16(0), "#NAME?"});
    cases.push_back({Bytes().u8(0x3A).u16(1).u16(0).u16(3), "Data!$D$1"});
    cases.push_back({Bytes().u8(0x23).u16(9).u16(0), "#NAME?"});
    cases.push_back({Bytes().raw(cell).u8(0x12), "+C1"});
    cases.push_back({Bytes().raw(cell).u8(0x13).u8(0x14), "-C1%"});
    cases.push_back({Bytes().u8(0x2A).u32(0).raw(one).u8(0x03), "#REF!+1"});
    cases.push_back({Bytes().u8(0x2B).u32(0).u32(0), "#REF!"});
    cases.push_back({Bytes().u8(0x3C).zeros(6), "#REF!"});
    cases.push_back({Bytes().u8(0x3D).zeros(10), "#REF!"});
    cases.push_back(
        {Bytes().u8(0x26).zeros(6).u8(0x29).u16(0).raw(cell).raw(cell).u8(0x10).u8(0x15).u8(0x22).u8(1).u16(4),
            "SUM((C1,C1))"});
    cases.push_back({Bytes().raw(cell).u8(0x19).u8(0x10).u16(0), "SUM(C1)"});
    cases.push_back(
        {Bytes().raw(cell).u8(0x19).u8(0x04).u16(1).u32(0).raw(one).u8(0x22).u8(2).u16(100), "CHOOSE(C1,1)"});
    cases.push_back({Bytes().raw(cell).u8(0x21).u16(24), "ABS(C1)"});
    cases.push_back({Bytes().u8(0x17).string("_xlfn.CONCAT", 1).raw(one).raw(one).u8(0x22).u8(3).u16(255),
        "\"_xlfn.CONCAT\"(1,1)"});
    cases.push_back({Bytes().u8(0x25).u16(0).u16(0xFFFF).u16(0).u16(0x4001), "$A:B"});
    cases.push_back({Bytes().u8(0x25).u16(1).u16(2).u16(0).u16(0x80FF), "$2:3"});
    for (std::size_t i = 0; i < cases.size(); ++i) book.formula(static_cast<unsigned>(i), cases[i].first);
    // An array constant with every kind of value
    book.formula(40, Bytes().u8(0x60).zeros(7),
        Bytes()
            .u8(1)
            .u16(2)
            .u8(1)
            .f64(1.5)
            .u8(2)
            .string("a\"b", 2)
            .u8(4)
            .u8(1)
            .zeros(7)
            .u8(16)
            .u8(0x07)
            .zeros(7)
            .u8(0)
            .u8(0)
            .zeros(7)
            .u8(4)
            .u8(0)
            .zeros(7));
    // What cannot be decoded: the stored result is kept.
    const std::vector<Bytes> broken = {Bytes().u8(0x21).u16(9999), Bytes().raw(one).u8(0x22).u8(1).u16(9999),
        Bytes().u8(0x03), Bytes().raw(one).u8(0x03), Bytes().u8(0x22).u8(0).u16(255),
        Bytes().raw(one).u8(0x22).u8(3).u16(4), Bytes().u8(0x7F), Bytes().u8(0x17),
        Bytes().raw(std::string(5000, '\x16'))};
    for (std::size_t i = 0; i < broken.size(); ++i) book.formula(50 + static_cast<unsigned>(i), broken[i], {}, 77);
    // A shared formula: the cells point to the first one, and references are relative.
    const Bytes link = Bytes().u8(0x01).u16(60).u16(0);
    book.formula(60, link)
        .sheet(0x04BC, Bytes().u16(60).u16(61).u8(0).u8(0).u16(0).u16(9).u8(0x2C).u16(0).u16(0xC001).raw(one).u8(0x03))
        .formula(61, link)
        .formula(62, Bytes().u8(0x01).u16(99).u16(0), {}, 5);
    // Links to files, with and without the long name
    const auto file = [](unsigned up, const std::string& longName) {
        Bytes b;
        b.u16(70 + up)
            .u16(70 + up)
            .u16(0)
            .u16(0)
            .zeros(16)
            .u32(2)
            .u32(1)
            .raw(std::string("\x03\x03\0\0\0\0\0\0\xC0\0\0\0\0\0\0\x46", 16))
            .u16(up)
            .u32(6)
            .raw(std::string("a.xls\0", 6))
            .zeros(24);
        if (longName.empty()) return b.u32(0);
        return b.u32(static_cast<std::uint32_t>(longName.size() * 2 + 6))
            .u32(static_cast<std::uint32_t>(longName.size() * 2))
            .u16(3)
            .raw(text::encode(longName, 1200));
    };
    book.sheet(0x01B8, file(0, "long name.xls")).sheet(0x01B8, file(2, ""));
    // A conditional format with number formats: one of its own, one that is built in
    const Bytes area = Bytes().u16(1).u16(0).u16(0).u16(1).u16(0).u16(0).u16(1).u16(0).u16(1).u16(0).u16(0);
    book.sheet(0x01B0, area)
        .sheet(0x01B1, Bytes().u8(2).u8(0).u16(3).u16(0).u32(0x02000000).u16(1).u16(9).string("0.000", 2).raw(one));
    book.sheet(0x01B1, Bytes().u8(1).u8(9).u16(3).u16(0).u32(0x02000000).u16(0).u8(0).u8(10).raw(one));
    book.sheet(0x0204, Bytes().u16(80).u16(0).u16(0).string("old label", 2));

    const auto wb = book.load();
    Worksheet& s = wb->getSheet(0);
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const Cell& c = s.getCell(1, static_cast<std::uint32_t>(i + 1));
        check::equal(__FILE__, __LINE__, cases[i].second.c_str(), c.getValue().toString(), "=" + cases[i].second);
    }
    EQUAL(s.getCell("A1").getCalculatedValue(), 1);  // other workbooks are not opened; the stored result counts
    EQUAL(s.getCell("A3").getCalculatedValue(), 1);
    EQUAL(s.getCell("A41").getValue().toString(), "={1.5,\"a\"\"b\";TRUE,#DIV/0!;\"\",FALSE}");
    for (std::size_t i = 0; i < broken.size(); ++i)
        EQUAL(s.getCell(1, static_cast<std::uint32_t>(51 + i)).getValue(), 77);
    EQUAL(s.getCell("A61").getValue().toString(), "=B61+1");
    EQUAL(s.getCell("A62").getValue().toString(), "=B62+1");
    EQUAL(s.getCell("A63").getValue(), 5);
    EQUAL(s.getHyperlinks().at({1, 71}).url, "long name.xls");
    EQUAL(s.getHyperlinks().at({1, 73}).url, "../../a.xls");
    EQUAL(s.getConditionalFormats().at(0).rules.at(0).style.numberFormat.value_or(""), "0.000");
    EQUAL(s.getConditionalFormats().at(0).rules.at(1).style.numberFormat.value_or(""), "0.00%");
    EQUAL(s.getCell("A81").getValue(), "old label");
}

TEST(xls_text_in_several_records) {
    // The characters of a string go on in a CONTINUE record, which starts with the kind of its characters.
    RawBook book(0x0600);
    book.global(0x00FC, Bytes().u32(3).u32(3).u16(3).u8(0).raw("a"))
        .global(0x003C, Bytes().u8(1).u16('b').u16(0x11F).u16(2).u8(1).u8('x'))
        .global(0x003C, Bytes().u8(1).u16('c').u16('d').u16(1).u8(0))
        .global(0x003C, Bytes().u8(0).raw("e"));
    for (unsigned i = 0; i < 3; ++i) book.sheet(0x00FD, Bytes().u16(i).u16(0).u16(0).u32(i));
    // A note whose text is only formatted from the third character on
    book.sheet(0x005D, Bytes().u16(0x15).u16(18).u16(0x19).u16(7).zeros(14));
    book.sheet(0x01B6, Bytes().zeros(10).u16(4).u16(16).zeros(4))
        .sheet(0x003C, Bytes().u8(0).raw("note"))
        .sheet(0x003C, Bytes().u16(2).u16(0).u32(0).u16(4).u16(0).u32(0));
    book.sheet(0x001C, Bytes().u16(1).u16(1).u16(2).u16(7).string("Ann", 2).u8(0));
    const auto wb = book.load();
    const Worksheet& s = wb->getSheet(0);
    EQUAL(s.findCell("A1")->getValue(), "abğ");
    EQUAL(s.findCell("A2")->getValue(), "cd");
    EQUAL(s.findCell("A3")->getValue(), "e");
    const Comment& comment = s.getComments().at({2, 2});
    EQUAL(comment.author + ":" + comment.text.plainText(), "Ann:note");
    CHECK(comment.visible && !comment.text.runs().at(0).font && comment.text.runs().at(1).font);
    EQUAL(comment.text.runs().at(1).text, "te");
}

TEST(xls_properties_of_other_programs) {
    // Text as UTF-16, a kind of value that is not known, and a stream that is damaged
    const auto stream = [](const std::vector<std::pair<unsigned, Bytes>>& properties) {
        Bytes section, values;
        section.u32(0).u32(static_cast<std::uint32_t>(properties.size()));
        for (const auto& [id, value] : properties) {
            section.u32(id).u32(static_cast<std::uint32_t>(8 + 8 * properties.size() + values.str().size()));
            values.raw(value.str());
        }
        return Bytes()
            .u16(0xFFFE)
            .u16(0)
            .u32(0x20006)
            .zeros(16)
            .u32(1)
            .zeros(16)
            .u32(48)
            .raw(section.str())
            .raw(values.str())
            .str();
    };
    const auto text = [](const std::string& s) {
        return Bytes()
            .u32(0x1F)
            .u32(static_cast<std::uint32_t>(text::utf16Length(s) + 1))
            .raw(text::encode(s, 1200))
            .zeros(2 + (text::utf16Length(s) % 2 ? 0 : 2));
    };
    const std::string summary = stream({{2, text("Başlık")}, {3, Bytes().u32(0x48).zeros(16)}, {4, text("Ann")}});
    const auto load = [&](const std::string& document) {
        return XlsReader().loadFromMemory(
            ole::write({{"Workbook", RawBook(0x0600).stream()}, {"\x05SummaryInformation", summary},
                {"\x05"
                 "DocumentSummaryInformation",
                    document}}));
    };
    const auto wb = load(stream({{2, text("Category")}}));
    EQUAL(wb->getProperties().title + "|" + wb->getProperties().subject + "|" + wb->getProperties().creator + "|" +
            wb->getProperties().category,
        "Başlık||Ann|Category");
    EQUAL(load(std::string(5000, '\xFF'))->getProperties().category, "");
}

TEST(xls_sheets_that_are_not_read) {
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", 1).getPageSetup().setPrintArea("A1:B2");
    wb.createSheet("Second").setCellValue("A1", 2).getPageSetup().setPrintArea("C3:D4");
    XlsReader reader;
    reader.setLoadSheetsOnly({"second"});
    const auto back = reader.loadFromMemory(IOFactory::createWriter(wb, "Xls")->saveToMemory());
    EQUAL(back->getSheetCount(), 1);
    EQUAL(rangeListToString(back->getSheet(0).getPageSetup().printArea), "C3:D4");
}

TEST(xls_files_that_cannot_be_read) {
    const auto refuses = [](const std::string& stream) {
        THROWS(XlsReader().loadFromMemory(ole::write({{"Workbook", stream}})), ReaderException);
    };
    refuses(std::string(20, '\0'));
    refuses(Bytes().u16(0x0409).u16(4).u32(0).str());                  // Excel 4.0
    refuses(RawBook(0x0600).global(0x002F, Bytes().u16(0)).stream());  // password
    THROWS(XlsReader().loadFromMemory(ole::write({{"EncryptedPackage", "x"}})), ReaderException);
    THROWS(XlsReader().loadFromMemory(ole::write({{"Other", "x"}})), ReaderException);
    EQUAL(XlsReader().listWorksheetNamesFromMemory(RawBook(0x0600).stream()).at(0),
        "Data");  // a stream without a container
}
