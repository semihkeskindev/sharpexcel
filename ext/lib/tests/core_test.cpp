// Values, addresses, cells, pictures and the parts of a sheet that are not about calculation.
#include <filesystem>
#include <fstream>
#include "check.hpp"

using namespace sharpexcel;

TEST(value_accessors) {
    RichText rich;
    rich.addText("a").addRun("b").bold = true;
    const CellValue values[] = {nullptr, 2.5, true, "text", ErrorCode::NA, rich, Formula("=A1")};
    for (std::size_t i = 0; i < std::size(values); ++i) {
        const CellValue& v = values[i];
        EQUAL(v.type(), static_cast<DataType>(i));
        // Every accessor but the one of the type throws.
        const int refused = [&] {
            int n = 0;
            const auto attempt = [&](auto&& get) {
                try {
                    get();
                } catch (const Exception&) {
                    ++n;
                }
            };
            attempt([&] { static_cast<void>(v.number()); });
            attempt([&] { static_cast<void>(v.boolean()); });
            attempt([&] { static_cast<void>(v.string()); });
            attempt([&] { static_cast<void>(v.error()); });
            attempt([&] { static_cast<void>(v.richText()); });
            attempt([&] { static_cast<void>(v.formula()); });
            return n;
        }();
        EQUAL(refused, i == 0 ? 6 : 5);
        for (std::size_t k = 0; k < std::size(values); ++k) EQUAL(v == values[k], i == k);
        CHECK(v == CellValue(v));
    }
    EQUAL(CellValue(nullptr).toNumber(7), 7);
    EQUAL(CellValue(2.5).toNumber(), 2.5);
    EQUAL(CellValue(true).toNumber(), 1);
    EQUAL(CellValue(" 12.5 ").toNumber(), 12.5);
    EQUAL(CellValue("x").toNumber(7), 7);
    EQUAL(CellValue(ErrorCode::NA).toNumber(7), 7);
    EQUAL(CellValue(SharedText()).toNumber(7), 7);
    EQUAL(CellValue(SharedText()).toString(), "");
    Formula f("=1+1");
    EQUAL(CellValue(f).toNumber(7), 7);
    f.cached = 2.0;
    EQUAL(CellValue(f).toNumber(7), 2);
    EQUAL(CellValue(f).toString(), "=1+1");
    EQUAL(CellValue(rich).toString(), "ab");
    EQUAL(CellValue(nullptr).toString(), "");
    EQUAL(CellValue(ErrorCode::Div0).toString(), "#DIV/0!");

    RichText other = rich;
    CHECK(rich == other);
    other.addText("c");
    CHECK(!(rich == other));
    RichText plain;
    plain.addText("a").addText("b");
    CHECK(!(rich == plain));
    Formula array("A1");
    array.arrayRange = CellRange::parse("A1:A2");
    CHECK(CellValue(array) != CellValue(Formula("A1")));
    CHECK(CellValue(SharedText()) == CellValue(""));
    for (ErrorCode code : {ErrorCode::Null, ErrorCode::Div0, ErrorCode::Value, ErrorCode::Ref, ErrorCode::Name,
             ErrorCode::Num, ErrorCode::NA})
        CHECK(parseErrorText(errorText(code)) == code);
    CHECK(!parseErrorText("#OTHER"));
}

TEST(addresses_and_ranges) {
    EQUAL(columnLetter(1) + columnLetter(28) + columnLetter(16384), "AABXFD");
    THROWS(columnLetter(0), Exception);
    THROWS(columnIndex("XFE"), Exception);
    THROWS(columnIndex(""), Exception);
    THROWS(columnIndex("A1"), Exception);
    EQUAL(CellAddress::parse("$b$7").toString(), "B7");
    EQUAL((CellAddress{2, 7}).toAbsolute(), "$B$7");
    for (const char* wrong : {"", "7", "B", "B0", "B1048577", "XFE1", "B7x", "B-7"})
        CHECK(!CellAddress::tryParse(wrong));
    EQUAL(CellRange::parse("c5:a1").toString(), "A1:C5");
    EQUAL(CellRange::parse("B:D").toString(), "B:D");
    EQUAL(CellRange::parse("4:2").toString(), "2:4");
    EQUAL(CellRange::parse("$A$1:$C$5").toAbsolute(), "$A$1:$C$5");
    EQUAL(CellRange::parse("B2").toAbsolute(), "$B$2");
    for (const char* wrong : {"", "A1:", ":A1", "A1:B", "A:1", "A1:B2:C3", "A1 B2"})
        THROWS(CellRange::parse(wrong), Exception);
    const CellRange area = CellRange::parse("B2:D4");
    CHECK(area.contains(CellRange::parse("C3:D4")));
    CHECK(!area.contains(CellRange::parse("C3:E4")));
    CHECK(area.intersection(CellRange::parse("D4:F9")) == CellRange::parse("D4"));
    CHECK(!area.intersection(CellRange::parse("E5")));
    EQUAL(rangeListToString(parseRangeList("A1:B2 D4,F6:F9  ")), "A1:B2 D4 F6:F9");
    EQUAL(rangeListToString({}), "");
    // Names that could be taken for something else are quoted.
    for (const char* name : {"Sales 2026", "R1C1", "rc", "A1", "TRUE", "2026", "a-b", "O'Neil", ""})
        CHECK(quoteSheetName(name).front() == '\'');
    for (const char* name : {"Sales", "Q1_2026", "Rock", "R2D2"}) EQUAL(quoteSheetName(name), name);
    const auto split = [](const char* text) {
        const auto [sheet, range] = splitSheetReference(text);
        return sheet + "|" + range;
    };
    EQUAL(split("'O''Neil'!A1:B2"), "O'Neil|A1:B2");
    EQUAL(split("Data!A1"), "Data|A1");
    EQUAL(split("A1"), "|A1");
    EQUAL(split("'open!A1"), "|'open!A1");
}

TEST(values_with_an_explicit_type) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Cell& c = s.getCell("A1");
    EQUAL(c.setValueExplicit(" 12.5 ", DataType::Number).getValue(), 12.5);
    EQUAL(c.setValueExplicit(true, DataType::Number).getValue(), 1);
    EQUAL(c.setValueExplicit(false, DataType::Number).getValue(), 0);
    THROWS(c.setValueExplicit("abc", DataType::Number), Exception);
    EQUAL(c.setValueExplicit(2, DataType::Boolean).getValue(), true);
    EQUAL(c.setValueExplicit("True", DataType::Boolean).getValue(), true);
    EQUAL(c.setValueExplicit("no", DataType::Boolean).getValue(), false);
    EQUAL(c.setValueExplicit(5, DataType::String).getValue(), "5");
    EQUAL(c.setValueExplicit("#REF!", DataType::Error).getValue(), ErrorCode::Ref);
    THROWS(c.setValueExplicit("oops", DataType::Error), Exception);
    EQUAL(c.setValueExplicit("rich", DataType::RichText).getValue().richText().plainText(), "rich");
    EQUAL(c.setValueExplicit("1+1", DataType::Formula).getCalculatedValue(), 2);
    EQUAL(c.setOldCalculatedValue(5.0).getOldCalculatedValue(), 5);
    CHECK(c.setValueExplicit("gone", DataType::Null).getValue().isNull());
    THROWS(c.setOldCalculatedValue(1.0), Exception);
    EQUAL(c.setValue(3).getOldCalculatedValue(), 3);
}

namespace {

std::string bytes(std::initializer_list<int> list) {
    std::string out;
    for (int b : list) out += static_cast<char>(b);
    return out;
}

}  // namespace

TEST(pictures) {
    // JPEG: a comment, a restart marker, padding and then the frame with 300 × 200 pixels
    const std::string jpeg = bytes({0xFF, 0xD8, 0xFF, 0xFE, 0, 4, 'h', 'i', 0xFF, 0xD0, 0xFF, 0xFF, 0xC4, 0, 2, 0xFF,
        0xC2, 0, 11, 8, 0, 200, 1, 44, 1, 1, 0x11, 0});
    Drawing d = Drawing::fromMemory(jpeg);
    EQUAL(d.extension, "jpeg");
    EQUAL(d.width, 300);
    EQUAL(d.height, 200);
    const std::string gif = "GIF89a" + bytes({10, 0, 20, 0, 0, 0, 0});
    EQUAL(Drawing::fromMemory(gif).extension, "gif");
    EQUAL(Drawing::fromMemory(gif).height, 20);
    const std::string bmp =
        "BM" + std::string(16, '\0') + bytes({7, 0, 0, 0, 0xFB, 0xFF, 0xFF, 0xFF}) + std::string(8, '\0');
    d = Drawing::fromMemory(bmp);
    EQUAL(d.extension, "bmp");
    EQUAL(d.width, 7);
    EQUAL(d.height, 5);
    d = Drawing::fromMemory("BM" + std::string(16, '\0') + bytes({7, 0, 0, 0, 0, 0, 0, 0x80}) + std::string(8, '\0'));
    EQUAL(d.height, 2147483647);
    for (const std::string& wrong :
        {std::string(), std::string("text"), jpeg.substr(0, 12), "GIF89a" + std::string(7, '\0'), std::string("BM"),
            bytes({0xFF, 0xD8, 0xFF, 0xFE, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})})
        THROWS(Drawing::fromMemory(wrong), Exception);
    // One side given: the other one follows.
    d = Drawing::fromMemory(jpeg);
    EQUAL(d.setWidth(150).height, 100);
    EQUAL(d.setHeight(50).width, 75);
    d.setSize(0, 0).setWidth(10);
    EQUAL(d.height, 0);
    EQUAL(d.setSize(0, 0).setHeight(10).width, 0);

    const auto path = std::filesystem::temp_directory_path() / "sharpexcel picture.gif";
    std::ofstream(path, std::ios::binary) << gif;
    d = Drawing::fromFile(path);
    EQUAL(d.name, "sharpexcel picture");
    std::filesystem::remove(path);
    THROWS(Drawing::fromFile(path), Exception);
}

TEST(rules_and_validations) {
    using Rule = ConditionalRule;
    DifferentialStyle bold;
    bold.bold = true;
    const Rule between = Rule::between("1", "5", bold);
    EQUAL(between.type, Rule::Type::CellIs);
    EQUAL(between.op, Rule::Operator::Between);
    EQUAL(between.formulas.size(), 2);
    EQUAL(Rule::containsText("a", bold).text, "a");
    CHECK(Rule::expression("A1>1", bold).style == bold);
    EQUAL(Rule::colorScale(Color::red(), Color::green()).colors.size(), 2);
    EQUAL(Rule::colorScale(Color::red(), Color::yellow(), Color::green()).thresholds.size(), 3);
    EQUAL(Rule::dataBar(Color::blue()).colors.size(), 1);
    EQUAL(Rule::icons("4Arrows").thresholds.size(), 4);
    const DataValidation decimal = DataValidation::decimal(0.5, 2);
    EQUAL(decimal.formula1 + " " + decimal.formula2, "0.5 2");
    EQUAL(DataValidation::whole(1, 9).type, DataValidation::Type::Whole);
    EQUAL(DataValidation::list({"Yes", "No"}).formula1, "\"Yes,No\"");
    EQUAL(DataValidation::listFromRange("$A$1:$A$5").formula1, "$A$1:$A$5");
    THROWS(DataValidation::list({"a,b"}), Exception);
    THROWS(DataValidation::list({std::string(300, 'x')}), Exception);
}

TEST(rows_columns_and_titles) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    EQUAL(s.getColumnDimension("C").setOutlineLevel(7).outlineLevel, 7);
    EQUAL(s.getRowDimension(3).setOutlineLevel(1).outlineLevel, 1);
    THROWS(s.getColumnDimension("C").setOutlineLevel(8), Exception);
    THROWS(s.getRowDimension(3).setOutlineLevel(-1), Exception);
    THROWS(s.getColumnDimension(0), Exception);
    THROWS(s.getRowDimension(kMaxRow + 1), Exception);
    THROWS(s.getCell(CellAddress{0, 1}), Exception);
    for (const char* wrong : {"", "'quoted", "quoted'", "a/b", "a[b", "a very long title with more than 31 characters"})
        THROWS(s.setTitle(wrong), Exception);
    wb.createSheet("Data");
    THROWS(s.setTitle("data"), Exception);
    EQUAL(s.setTitle("DATA 2").getTitle(), "DATA 2");
    EQUAL(wb.setActiveSheetIndexByName("data").getTitle(), "Data");
    EQUAL(wb.getActiveSheetIndex(), 1);
    THROWS(wb.setActiveSheetIndexByName("missing"), Exception);
    THROWS(wb.getSheet(2), Exception);
    THROWS(static_cast<const Workbook&>(wb).getSheet(2), Exception);
    Workbook other;
    THROWS(wb.getIndex(other.getActiveSheet()), Exception);
    CHECK(static_cast<const Workbook&>(wb).getSheetByName("DATA 2") == &s);
    // Formulas keep the old name if they are not to be updated.
    wb.getSheet(1).setCellValue("A1", "='DATA 2'!A1");
    s.setTitle("New", false);
    EQUAL(wb.getSheet(1).getCell("A1").getValue().formula().text, "'DATA 2'!A1");
    s.setTitle("DATA 2").setTitle("Newer");
    EQUAL(wb.getSheet(1).getCell("A1").getValue().formula().text, "Newer!A1");
}

TEST(structure_moves_everything) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Data");
    s.setCellValue("A1", 1).setCellValue("C5", "=A1");
    s.getRowDimension(5).setRowHeight(30);
    s.getStyle("5:5").getFont().setBold();
    s.freezePane("B4");
    s.getPageSetup().setRowsToRepeatAtTop(2, 3).setColumnsToRepeatAtLeft("B", "C").setPrintArea("A1:C5");
    s.protectedRanges = {{"kept", parseRangeList("A1:A9")}, {"gone", parseRangeList("B3")}};
    s.addRowBreak(4).addColumnBreak("C");
    s.setAutoFilter("A4:C9").column("B").values = {"x"};
    s.setHyperlink("A9", {"sheet://Data!A9", "tip"});
    wb.createSheet("Other").setHyperlink("A1", {"sheet://Data!C5"});

    s.insertNewRowBefore(4, 2);
    EQUAL(s.getCell("C7").getValue().formula().text, "A1");
    EQUAL(s.getRowDimensions().at(7).height, 30);
    // New rows look like the one above them, not like the one below.
    CHECK(!s.getStyle("A4").get().font.bold && s.getStyle("A7").get().font.bold);
    EQUAL(s.getFreezePane()->toString(), "B6");
    EQUAL(s.rowBreaks.at(0), 6);
    EQUAL(s.getAutoFilter()->range.toString(), "A6:C11");
    EQUAL(s.getHyperlinks().begin()->second.url, "sheet://Data!A11");
    EQUAL(wb.getSheet(1).getHyperlinks().begin()->second.url, "sheet://Data!C7");
    s.insertNewRowBefore(8, 1);
    CHECK(s.getStyle("A8").get().font.bold);

    s.removeRow(2, 2);
    CHECK(!s.getPageSetup().repeatRows);
    EQUAL(s.protectedRanges.size(), 1);
    EQUAL(s.protectedRanges.at(0).ranges.at(0).toString(), "A1:A10");
    EQUAL(s.getFreezePane()->toString(), "B4");
    s.insertNewColumnBefore("C");
    EQUAL(s.getPageSetup().repeatColumns->second, 4);
    EQUAL(s.columnBreaks.at(0), 4);
    s.removeColumn("B");
    EQUAL(s.getPageSetup().repeatColumns->first, 2);
    CHECK(s.getAutoFilter()->columns.empty());
    s.removeRow(1, 20);
    CHECK(!s.getAutoFilter());
    EQUAL(s.getFreezePane()->toString(), "B1");
    s.removeColumn("A", 5);
    CHECK(!s.getFreezePane());
    EQUAL(wb.getSheet(1).getHyperlinks().begin()->second.url, "sheet://Data!C5");  // the place it led to is gone

    s.setCellValue("A1048576", "end").setCellValue("XFD1", "corner");
    THROWS(s.insertNewRowBefore(1), Exception);
    THROWS(s.insertNewColumnBefore("A"), Exception);
    THROWS(s.setArrayFormula("A1:XFD1048576", "=1"), Exception);
    s.setArrayFormula("B2:C3", "=ROW()");
    THROWS(s.setArrayFormula("C3:D4", "=1"), Exception);
    CHECK(s.getArrayFormulaRange({3, 3}) != nullptr && s.getArrayFormulaRange({4, 4}) == nullptr);
}

TEST(filters_with_conditions) {
    using Op = DataValidation::Operator;
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray(
        {{"Name", "Amount"}, {"apple", 1}, {"Banana", 2}, {"cherry", 3}, {nullptr, "3"}, {"apple pie", "text"}});
    const auto visible = [&](const char* column, std::vector<AutoFilter::Condition> conditions, bool all = false) {
        AutoFilter::Column& c = s.setAutoFilter("A1:B6").column(column);
        c.conditions = std::move(conditions);
        c.matchAll = all;
        s.applyAutoFilter();
        std::string rows;
        for (std::uint32_t r = 2; r <= 6; ++r) {
            const auto row = s.getRowDimensions().find(r);
            if (row == s.getRowDimensions().end() || row->second.visible) rows += std::to_string(r);
        }
        return rows;
    };
    EQUAL(visible("B", {{Op::Equal, "2"}}), "3");
    EQUAL(visible("B", {{Op::NotEqual, "2"}}), "2456");
    EQUAL(visible("B", {{Op::Greater, "2"}}), "4");
    EQUAL(visible("B", {{Op::GreaterOrEqual, "2"}}), "34");
    EQUAL(visible("B", {{Op::Less, "2"}}), "2");
    EQUAL(visible("B", {{Op::LessOrEqual, "2"}}), "23");
    EQUAL(visible("B", {{Op::Between, "2"}}), "234");
    EQUAL(visible("A", {{Op::Equal, "apple*"}}), "26");
    EQUAL(visible("A", {{Op::NotEqual, "apple*"}}), "345");
    EQUAL(visible("A", {{Op::Greater, "b"}}), "34");
    EQUAL(visible("A", {{Op::GreaterOrEqual, "cherry"}}), "4");
    EQUAL(visible("A", {{Op::Less, "b"}}), "26");
    EQUAL(visible("A", {{Op::LessOrEqual, "banana"}}), "236");
    EQUAL(visible("A", {{Op::Greater, "apple"}, {Op::Less, "c"}}, true), "36");
    EQUAL(visible("A", {{Op::Equal, "apple"}, {Op::Equal, "cherry"}}), "24");
}

TEST(filters_by_date) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    const auto now = Date::fromSerial(std::floor(Date::now()));
    const auto day = [&](int year, int month, int date) { return Date::toSerial(year, month, date); };
    s.setCellValue("A1", "Date");
    // One row for each of the following filters that lets it through
    const double today = std::floor(Date::now());
    const int quarter = (now.month - 1) / 3;
    const std::pair<const char*, double> cases[] = {{"today", today}, {"yesterday", today - 1}, {"tomorrow", today + 1},
        {"thisWeek", today}, {"lastWeek", today - 7}, {"nextWeek", today + 7}, {"thisMonth", today},
        {"lastMonth", day(now.year, now.month, 1) - 1}, {"nextMonth", day(now.year, now.month + 1, 1)},
        {"thisQuarter", today}, {"lastQuarter", day(now.year, quarter * 3 + 1, 1) - 1},
        {"nextQuarter", day(now.year, quarter * 3 + 4, 1)}, {"thisYear", day(now.year, 6, 1)},
        {"lastYear", day(now.year - 1, 6, 1)}, {"nextYear", day(now.year + 1, 6, 1)}, {"yearToDate", today},
        {"M3", day(2001, 3, 9)}, {"M12", day(2001, 12, 9)}, {"Q1", day(2001, 3, 31)}, {"Q4", day(2001, 10, 1)}};
    for (const auto& [name, serial] : cases) {
        s.setCellValue("A2", serial).setCellValue("A3", day(1950, 5, 5)).setCellValue("A4", "text");
        s.setAutoFilter("A1:A4").column("A").dynamic = name;
        s.applyAutoFilter();
        CHECK(s.getRowDimension(2).visible);
        if (!s.getRowDimension(2).visible || s.getRowDimension(3).visible || s.getRowDimension(4).visible)
            check::fail(__FILE__, __LINE__, name);
    }
    for (const char* name : {"someday", "M13", "Q5", "M", "Qx"}) {
        s.setAutoFilter("A1:A4").column("A").dynamic = name;
        THROWS(s.applyAutoFilter(), Exception);
    }
}

TEST(column_widths) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    const auto width = [&](const CellValue& text, int angle = 0, const char* font = "Calibri") {
        s.setCellValue("A1", text);
        s.getStyle("A1").getAlignment().setTextRotation(angle);
        s.getStyle("A1").getFont().setName(font);
        s.getColumnDimension("A").setAutoSize();
        s.calculateColumnWidths();
        return s.getColumnDimension("A").width;
    };
    const double one = width("wide text here");
    CHECK(width("wide text here, and more") > one);
    NEAR(width("short\nwide text here"), one);
    NEAR(width("wide text here\nshort"), one);
    CHECK(width("wide text here", 90) < one);
    CHECK(width("wide text here", 45) < one);
    CHECK(width("wide text here", 255) < one);
    CHECK(width("wide text here", 0, "Courier New") > one);
    CHECK(width("wide text here", 0, "Verdana") > one);
    CHECK(width("wide text here", 0, "Unknown Font") > 0);
    CHECK(width("漢字漢字漢字") > width("abcdef"));
    CHECK(width("e\xCC\x81") == width("e"));  // a combining accent takes no room
    CHECK(width("שלום שלום") > width("abcd") && width("שלום שלום") < width("漢字漢字漢字漢字漢"));
    RichText rich;
    rich.addText("small ");
    rich.addRun("line\nlarge text in the second line").size = 30;
    CHECK(width(rich) > one);
}
