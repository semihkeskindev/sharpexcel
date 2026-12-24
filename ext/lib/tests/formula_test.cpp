// Formula engine. The results in data/formulas.tsv were verified against LibreOffice and the examples in
// Excel's documentation.
#include <algorithm>
#include <chrono>
#include <iterator>
#include <random>

#include "check.hpp"
#include "formula/lexer.hpp"
#include "formula/rewrite.hpp"
#include "util/text.hpp"

using namespace sharpexcel;

namespace {

CellValue evaluate(const std::string& formula) {
    Workbook wb;
    return wb.getActiveSheet().setCellValue("A1", formula).getCell("A1").getCalculatedValue();
}

}  // namespace

TEST(function_table) {
    Workbook wb;
    Worksheet& data = wb.getActiveSheet();
    data.setTitle("Data");
    const std::string cells = check::data("cells.tsv");
    for (std::string_view line : text::split(cells, '\n')) {
        const auto f = text::split(line, '\t');
        if (f.size() != 3) continue;
        const std::string value(f[2]);
        if (f[1] == "n") data.setCellValue(f[0], *text::parseNumber(value));
        else if (f[1] == "b") data.setCellValue(f[0], value == "1");
        else if (f[1] == "f") data.setCellValue(f[0], value);
        else data.setCellValueExplicit(f[0], value, DataType::String);
    }
    wb.addNamedRange("Price", data, "B2:B9");
    Worksheet& s = wb.createSheet("F");
    const std::string formulas = check::data("formulas.tsv");
    std::uint32_t row = 0;
    for (std::string_view line : text::split(formulas, '\n')) {
        const auto f = text::split(line, '\t');
        if (f.size() != 3) continue;
        const std::string formula(f[0]), expected(f[2]);
        ++row;
        const CellValue v = s.setCellValue(1, row, "=" + formula).getCell(1, row).getCalculatedValue();
        if (f[1] == "n") {
            if (v.isNumber())
                check::near("formulas.tsv", static_cast<int>(row), formula.c_str(), v.number(),
                    *text::parseNumber(expected), 1e-9);
            else
                check::fail(
                    "formulas.tsv", static_cast<int>(row), formula + " → " + check::show(v) + ", expected " + expected);
        } else {
            check::equal("formulas.tsv", static_cast<int>(row), formula.c_str(),
                v.isBoolean() ? std::string(v.boolean() ? "1" : "0") : v.toString(), expected);
        }
    }
    CHECK(row > 600);
}

namespace {

/// Calculates each formula in a cell of its own, far away from the data, and compares the result.
void checkTable(Worksheet& s, int line, std::initializer_list<std::pair<const char*, CellValue>> table) {
    std::uint32_t row = 1000;
    for (const auto& [formula, expected] : table) {
        ++row;
        const CellValue actual =
            s.setCellValue(20, row, "=" + std::string(formula)).getCell(20, row).getCalculatedValue();
        if (actual.isNumber() && expected.isNumber())
            check::near(__FILE__, line, formula, actual.number(), expected.number(), 1e-9);
        else check::equal(__FILE__, line, formula, actual, expected);
    }
}

}  // namespace

TEST(subtotals_and_criteria) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{2, "apple", true, 1}, {3, "Banana", false, 1}, {4, "cherry", 5, 1}, {"=1/0", nullptr, "TRUE", 1},
        {"=SUBTOTAL(9,A1:A3)", "5", ErrorCode::NA, 1}});
    s.getRowDimension(2).setVisible(false);
    checkTable(s, __LINE__,
        {{"SUBTOTAL(6,A1:A3)", 24}, {"SUBTOTAL(6,F1:F9)", 0}, {"SUBTOTAL(7,A1:A3)", 1},
            {"SUBTOTAL(8,A1:A3)", 0.816496580927726}, {"SUBTOTAL(10,A1:A3)", 1}, {"SUBTOTAL(11,A1:A3)", 2.0 / 3},
            {"SUBTOTAL(8,F1:F9)", ErrorCode::Div0}, {"SUBTOTAL(12,A1:A3)", ErrorCode::Value},
            {"SUBTOTAL(9,A1:A3,A5)", 9}, {"SUBTOTAL(109,A1:A3)", 6}, {"SUBTOTAL(9,A1:A4)", ErrorCode::Div0},
            {"AGGREGATE(9,6,A1:A4)", 9}, {"AGGREGATE(9,7,A1:A4)", 6}, {"AGGREGATE(9,3,A1:A5)", 6},
            {"AGGREGATE(12,6,A1:A4)", 3}, {"AGGREGATE(14,6,A1:A4,1)", 4}, {"AGGREGATE(15,6,A1:A4,2)", 3},
            {"AGGREGATE(16,6,A1:A4,0.5)", 3}, {"AGGREGATE(17,6,A1:A4,1)", 2.5}, {"AGGREGATE(18,6,A1:A4,0.5)", 3},
            {"AGGREGATE(19,6,A1:A4,1)", 2}, {"AGGREGATE(20,6,A1:A4)", ErrorCode::Value}, {"COUNTIF(B1:B5,\">b\")", 2},
            {"COUNTIF(B1:B5,\">=cherry\")", 1}, {"COUNTIF(B1:B5,\"<banana\")", 2}, {"COUNTIF(B1:B5,\"<=banana\")", 3},
            {"COUNTIF(B1:B5,\"=5\")", 1}, {"COUNTIF(B1:B5,\">4\")", 0}, {"COUNTIF(C1:C5,TRUE)", 1},
            {"COUNTIF(C1:C5,\"TRUE\")", 1}, {"COUNTIF(C1:C5,\"<>TRUE\")", 4}, {"COUNTIF(C1:C5,\"#N/A\")", 1},
            {"COUNTIF(C1:C5,\"<>#N/A\")", 4}, {"COUNTIF(B1:B5,\"=\")", 1}, {"COUNTIF(B1:B5,\"<>\")", 4},
            {"COUNTIF(B1:B5,\"\")", 1}, {"COUNTIF(B1:B5,\"?a*\")", 1}, {"COUNTIF(B1:B5,\"<>*an*\")", 4},
            {"COUNTIF(A1:A3,\"<=3\")", 2}, {"COUNTIF(A1:A3,\">=3\")", 2}, {"COUNTIF(A1:A3,\"<3\")", 1},
            {"SUMIF(B1:B3,\"*e*\",A1:A3)", 6}});
}

TEST(lookups_in_long_ranges) {
    // Long ranges are searched with an index; the results have to be the same as without one.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (std::uint32_t i = 1; i <= 40; ++i)
        s.setCellValue(1, i, i % 2 ? CellValue(i) : CellValue("Text" + std::to_string(i)))
            .setCellValue(2, i, i * 10)
            .setCellValue(2 + i, 50, i * 3);
    s.setCellValue("A21", true)
        .setCellValue("A25", false)
        .setCellValue("A27", 0)
        .setCellValue("A31", 3)
        .setCellValue("A33", ErrorCode::NA);
    checkTable(s, __LINE__,
        {{"MATCH(39,A1:A40,0)", 39}, {"MATCH(3,A1:A40,0)", 3}, {"MATCH(\"text8\",A1:A40,0)", 8},
            {"MATCH(TRUE,A1:A40,0)", 21}, {"MATCH(FALSE,A1:A40,0)", 25}, {"MATCH(-0,A1:A40,0)", 27},
            {"MATCH(41,A1:A40,0)", ErrorCode::NA}, {"MATCH(\"none\",A1:A40,0)", ErrorCode::NA},
            {"MATCH(\"text1*\",A1:A40,0)", 10}, {"VLOOKUP(\"TEXT4\",A1:B40,2,FALSE)", 40},
            {"HLOOKUP(60,C50:AP50,1,FALSE)", 60}, {"MATCH(60,C50:AP50,0)", 20}, {"XLOOKUP(60,C50:AP50,C50:AP50)", 60},
            {"ISREF(XLOOKUP(60,C50:AP50,C50:AP50))", true}, {"XLOOKUP(61,C50:AP50,C50:AP50,\"none\")", "none"},
            {"XLOOKUP(39,A1:A40,B1:B40)", 390}});
}

TEST(references_as_text) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1).setCellValue("B2", 22).setCellValue("C3", "text");
    wb.createSheet("Other").setCellValue("A1", "there");
    s.getColumnDimension("B").setWidth(20.4);
    s.getStyle("B2").getProtection().setLocked(false);
    s.setCellValue("E5", "=INDIRECT(\"R[-3]C[-3]\",FALSE)")
        .setCellValue("B5", "=INDIRECT(\"R[-3]C\",FALSE)")
        .setCellValue("E2", "=INDIRECT(\"RC2\",FALSE)");
    EQUAL(s.getCell("E5").getCalculatedValue(), 22);
    EQUAL(s.getCell("B5").getCalculatedValue(), 22);
    EQUAL(s.getCell("E2").getCalculatedValue(), 22);
    checkTable(s, __LINE__,
        {{"INDIRECT(\"R2C2\",FALSE)", 22}, {"SUM(INDIRECT(\"R1C1:R2C2\",FALSE))", 23},
            {"INDIRECT(\"Other!R1C1\",FALSE)", "there"}, {"INDIRECT(\"Missing!R1C1\",FALSE)", ErrorCode::Ref},
            {"INDIRECT(\"R[1\",FALSE)", ErrorCode::Ref}, {"INDIRECT(\"R[]C1\",FALSE)", ErrorCode::Ref},
            {"INDIRECT(\"R1\",FALSE)", ErrorCode::Ref}, {"INDIRECT(\"R0C1\",FALSE)", ErrorCode::Ref},
            {"INDIRECT(\"R1C1x\",FALSE)", ErrorCode::Ref},
            {"INDIRECT(\"R99999999999999999999C1\",FALSE)", ErrorCode::Ref}, {"INDIRECT(\"1+1\")", ErrorCode::Ref},
            {"INDIRECT(\"1+\")", ErrorCode::Ref}, {"INDIRECT(\"Other!A1\")", "there"}, {"INDIRECT(\"B2\")", 22},
            {"ADDRESS(2,3)", "$C$2"}, {"ADDRESS(2,3,1,FALSE)", "R2C3"}, {"ADDRESS(2,3,2,FALSE)", "R2C[3]"},
            {"ADDRESS(2,3,3,FALSE)", "R[2]C3"}, {"ADDRESS(2,3,4,FALSE)", "R[2]C[3]"},
            {"ADDRESS(2,3,4,TRUE,\"My sheet\")", "'My sheet'!C2"}, {"ADDRESS(0,1)", ErrorCode::Value},
            {"CELL(\"type\",A1)", "v"}, {"CELL(\"type\",C3)", "l"}, {"CELL(\"type\",D9)", "b"},
            {"CELL(\"contents\",B2)", 22}, {"CELL(\"contents\",D9)", 0}, {"CELL(\"row\",B2)", 2},
            {"CELL(\"col\",B2)", 2}, {"CELL(\"address\",B2)", "$B$2"}, {"CELL(\"address\",Other!A1)", "Other!$A$1"},
            {"CELL(\"sheet\",Other!A1)", 2}, {"CELL(\"protect\",A1)", 1}, {"CELL(\"protect\",B2)", 0},
            {"CELL(\"width\",A1)", 8}, {"CELL(\"width\",B2)", 20}, {"CELL(\"color\",B2)", ErrorCode::Value}});
}

TEST(comparisons_with_empty_cells) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    RichText rich;
    rich.addText("ri").addRun("ch");
    s.setCellValue("A1", "a").setCellValue("A2", rich).setCellValue("A3", ErrorCode::Num);
    checkTable(s, __LINE__,
        {{"B1=\"\"", true}, {"B1<\"a\"", true}, {"B1=FALSE", true}, {"B1<TRUE", true}, {"B1=0", true}, {"0=B1", true},
            {"B1<>B2", false}, {"A1<>\"A\"", false}, {"A1>=\"a\"", true}, {"A1>=\"b\"", false}, {"TRUE>=\"z\"", true},
            {"A2=\"rich\"", true}, {"LEN(A2)", 4}, {"ISERROR(A3)", true}, {"A3=1", ErrorCode::Num},
            {"\"a\"&{\"x\",\"y\"}", "ax"}, {"-\"5\"", -5}, {"-\"x\"", ErrorCode::Value}, {"\"2026-01-01\"+0", 46023},
            {"\"x\"+1", ErrorCode::Value}, {"\"50%\"*2", 1}});
}

TEST(rarely_used_functions) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    checkTable(s, __LINE__,
        {{"ARABIC(\"-MDCLXVI\")", -1666}, {"ARABIC(\"mcmlxxxiv\")", 1984}, {"ARABIC(\"\")", 0},
            {"ARABIC(\"ABC\")", ErrorCode::Value}, {"LCM(9007199254740881,3)", ErrorCode::Num},
            {"NUMBERVALUE(\"3.5%\")", 0.035}, {"NUMBERVALUE(\"9%%\")", 0.0009},
            {"NUMBERVALUE(\"2.500,27\",\",\",\".\")", 2500.27}, {"CONVERT(9,\"Rank\",\"K\")", 5},
            {"CONVERT(8,\"Reau\",\"C\")", 10}, {"DDB(1000,100,1,1)", 900}, {"CHISQ.INV.RT(0.9,3)", 0.5843743741551833},
            {"CHISQ.INV.RT(0.4,3)", 2.946166073101952},
            {"CHISQ.TEST({58,35;11,25;10,23},{45.35,47.65;17.56,18.44;16.09,16.91})", 0.00030819201700832726},
            {"CHISQ.TEST({1,2},{1;2})", ErrorCode::NA},
            // y = 1 + 2a + 3b with the variables in rows
            {"SUM(TREND({9,8,19,18},{1,2,3,4;2,1,4,3},{5;6}))", 29},
            {"SUM(TREND({9,8,19,18},{1,2,3,4;2,1,4,3},{5,6}))", ErrorCode::Ref},
            {"SUM(TREND({9;8;19;18},{1,2;2,1;3,4;4,3},{5,6}))", 29},
            {"SUM(TREND({9;8;19;18},{1,2;2,1;3,4;4,3},{5;6}))", ErrorCode::Ref}});
    // A bill of more than half a year: the yield of a bond that pays interest after six months costs the same.
    const double y = s.setCellValue("A1", "=TBILLEQ(DATE(2025,1,1),DATE(2025,12,31),0.05)")
                         .getCell("A1")
                         .getCalculatedValue()
                         .number();
    const double price = 1 - 0.05 * 364 / 360, years = 364.0 / 365;
    NEAR(price * (1 + y / 2) * (1 + y * (years - 0.5)), 1);
    NEAR(s.setCellValue("A2", "=TBILLEQ(DATE(2025,1,1),DATE(2025,3,1),0.05)")
             .getCell("A2")
             .getCalculatedValue()
             .number(),
        365 * 0.05 / (360 - 0.05 * 59));
}

TEST(names_and_operators_of_references) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Worksheet& other = wb.createSheet("Other");
    s.setCellValue("A1", 1).setCellValue("A2", 2).setCellValue("B1", 3);
    wb.addNamedRange("Rate", s, "A2");
    wb.addNamedRange("Rate", other, "B7", true);
    other.setCellValue("B7", 77);
    wb.addDefinedName({"Broken", "1+"});
    checkTable(s, __LINE__,
        {{"Rate", 2}, {"Other!Rate", 77}, {"Missing!Rate", ErrorCode::Ref}, {"NoSuchName", ErrorCode::Name},
            {"SUM(A1:A2:B1)", 6}, {"SUM((A1,A2):B1)", ErrorCode::Value}, {"SUM(Other!A1:Other!B2)", 0},
            {"SUM(A1:A2 A2:B2)", 2}, {"SUM(A1 B1)", ErrorCode::Null}, {"SUM((A1,B1,A2))", 6},
            {"SUM((A1,1/0))", ErrorCode::Div0}, {"SUM((A1,5))", ErrorCode::Value}, {"SUM(OFFSET(A1,1,0))", 2},
            {"SUM(OFFSET(A2,0,0,-2,1))", 3}, {"SUM(OFFSET(B1,0,0,1,-2))", 4},
            {"SUM(OFFSET(B1,0,0,-2,1))", ErrorCode::Ref}, {"SUM(OFFSET(A1:B1,1,0))", 2},
            {"OFFSET(A1,0,0,0)", ErrorCode::Ref}});
    s.setCellValue("C1", "=Broken");
    THROWS(s.getCell("C1").getCalculatedValue(), CalculationException);
    // References that are only known while calculating
    s.setCellValue("E1", "=INDIRECT(\"E2\")").setCellValue("E2", "=INDIRECT(\"E1\")");
    THROWS(s.getCell("E1").getCalculatedValue(), CalculationException);
    s.setCellValue("F1", 1);
    for (std::uint32_t r = 2; r <= 3000; ++r) s.setCellValue(6, r, "=INDIRECT(\"F" + std::to_string(r - 1) + "\")+1");
    EQUAL(wb.getCalculation().calculate("=INDIRECT(\"F3000\")", s), 3000);
    EQUAL(wb.getCalculation().calculateArray("=1/0", s).at(0, 0), ErrorCode::Div0);
    EQUAL(wb.getCalculation().calculate("=G9", s), 0);
    s.setCellValue("XFD1048576", 1);
    THROWS(wb.getCalculation().calculate("=SUMPRODUCT(A1:XFD1048576*1)", s), CalculationException);
}

TEST(basic_operations) {
    EQUAL(evaluate("=1+2*3^2"), 19);
    EQUAL(evaluate("=-2^2"), 4);
    EQUAL(evaluate("=\"5\"+3"), 8);
    EQUAL(evaluate("=\"a\"&1&TRUE"), "a1TRUE");
    EQUAL(evaluate("=1/0"), ErrorCode::Div0);
    EQUAL(evaluate("=NOSUCHTHING(1)"), ErrorCode::Name);
    EQUAL(evaluate("=IFERROR(1/0,\"none\")"), "none");
    EQUAL(evaluate("=IF(TRUE,1,1/0)"), 1);
    EQUAL(evaluate("=SUM({1,2;3,4})"), 10);
    THROWS(evaluate("=1+"), CalculationException);
    THROWS(evaluate("=SUM(1,2"), CalculationException);
    THROWS(evaluate("=(1"), CalculationException);
}

TEST(circular_reference) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "=B1+1")
        .setCellValue("B1", "=C1")
        .setCellValue("C1", "=A1")
        .setCellValue("D1", "=D1")
        .setCellValue("E1", "=SUM(E1:E5)")
        .setCellValue("F1", 1);
    for (const char* c : {"A1", "B1", "D1", "E1"}) THROWS(s.getCell(c).getCalculatedValue(), CalculationException);
    EQUAL(s.getCell("F1").getCalculatedValue(), 1);
    s.setCellValue("C1", 5);
    EQUAL(s.getCell("A1").getCalculatedValue(), 6);
}

TEST(long_chain) {
    // No recursion: a chain of hundreds of thousands of cells does not overflow the stack.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1);
    for (std::uint32_t r = 2; r <= 100000; ++r) s.setCellValue(1, r, "=A" + std::to_string(r - 1) + "+1");
    EQUAL(s.getCell("A100000").getCalculatedValue(), 100000);
}

TEST(recalculation) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 2).setCellValue("B1", "=A1*10");
    EQUAL(s.getCell("B1").getCalculatedValue(), 20);
    s.setCellValue("A1", 3);
    EQUAL(s.getCell("B1").getCalculatedValue(), 30);
}

TEST(filling_and_reading_in_turns) {
    // A running balance whose result is read at once: the earlier rows are not calculated again for each new row.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1).setCellValue("B1", 1);
    const auto start = std::chrono::steady_clock::now();
    for (std::uint32_t r = 2; r <= 30000; ++r) {
        s.setCellValue(1, r, r).setCellValue(2, r, "=B" + std::to_string(r - 1) + "+A" + std::to_string(r));
        s.setCellValue(3, r, s.getCell(2, r).getCalculatedValue());
    }
    EQUAL(s.getCell("C30000").getValue(), 30000 * 30001.0 / 2);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(30));  // it would take minutes
    // These may be different after any change.
    const CellValue before = s.setCellValue("D1", "=RAND()").getCell("D1").getCalculatedValue();
    CHECK(s.setCellValue("A40000", 1).getCell("D1").getCalculatedValue() != before);
    int calls = 0;
    wb.getCalculation().registerFunction(
        "CALLS", 0, 0, [&](const std::vector<CellArray>&) { return CellValue(++calls); });
    EQUAL(s.setCellValue("D1", "=CALLS()").getCell("D1").getCalculatedValue(), 1);
    EQUAL(s.setCellValue("A40001", 1).getCell("D1").getCalculatedValue(), 2);
    // A function that writes below everything else is still noticed.
    wb.getCalculation().registerFunction("APPEND", 0, 0, [&](const std::vector<CellArray>&) {
        s.setCellValue("A50000", ++calls);
        return CellValue(1);
    });
    THROWS(wb.getCalculation().calculate("APPEND()", s), CalculationException);
    THROWS(s.setCellValue("A60000", "=APPEND()").getCell("A60000").getCalculatedValue(), CalculationException);
}

// Results stay valid while cells are written that none of them can depend on. They must be the same as those of a
// calculation from scratch, whatever the formulas look at. {p}: the row above, {n}: the row below, {f}: five rows below
TEST(kept_results) {
    static const char* const kFormulas[] = {"=A{p}+1", "=B{p}+C{n}", "=SUM(A1:B{p})", "=SUM(A{n}:C{f})", "=SUM(A:A)",
        "=SUM(3:3)", "=COUNTA(A1:C{f})", "=COUNTBLANK(A1:B{f})", "=ISBLANK(B{n})", "=ISFORMULA(C{n})",
        "=IFERROR(FORMULATEXT(C{n}),\"none\")", "=OFFSET(A1,{f},1)", "=SUM(OFFSET(A1,0,0,{f},2))",
        "=INDIRECT(\"B{f}\")", "=INDIRECT(\"R{f}C2\",FALSE)", "=INDEX(A1:C{f},{n},2)", "=INDEX(B:B,{f})",
        "=SUMIF(A{p}:A{f},\">2\",B{n})", "=IFERROR(MATCH(3,B1:B{f},0),0)", "=IFERROR(VLOOKUP(4,A1:C{f},2,FALSE),-1)",
        "=IFERROR(LOOKUP(9,A{p}:A{f}),-1)", "=SUM(Second!A1:B{f})", "=Data!B{n}", "=SUM(Data:Second!A{n})",
        "=SUM(Total)", "=COUNT(Total Data!A{p}:D{f})", "=SUBTOTAL(9,A1:B{f})", "=ROWS(A1:A{f})+COLUMNS(B:B)",
        "=IF(A{p}>3,B{f},C{n})", "=MAX(A1:INDEX(B:B,{f}))", "=TWICE(A{n})", "=SUMPRODUCT(A1:A{f}*(B1:B{f}>1))",
        "=XLOOKUP(5,A1:A{f},B1:B{f},0)", "=TYPE(B{n})", "=CHOOSE(2,A1,B{f})", "=A{p}:A{n} A{n}:B{f}",
        "=AREAS((A1,B{f}))", "=ISFORMULA(OFFSET(C1,{n},0))", "=IFERROR(FORMULATEXT(INDIRECT(\"C{f}\")),\"none\")",
        "=SUM(INDIRECT(\"B:B\"))", "=SUMPRODUCT(INDIRECT(\"B:B\")*1)", "=IFERROR(MATCH(5,INDIRECT(\"B:B\"),0),0)",
        "=SUM(INDIRECT(\"{f}:{f}\"))"};
    // Workbook a keeps results, b calculates everything from scratch.
    struct Pair {
        Workbook a, b;
        int kept = 0;
        Pair() {
            for (Workbook* wb : {&a, &b}) {
                wb->getActiveSheet().setTitle("Data");
                wb->createSheet("Second");
                wb->addNamedRange("Total", wb->getSheet(0), "A1:B9");
                wb->getCalculation().registerFunction("TWICE", 1, 1,
                    [](const std::vector<CellArray>& x) { return CellValue(x[0].at(0, 0).isNumber() ? 2 : 0); });
            }
        }
        void write(std::size_t sheet, CellAddress at, std::string text) {
            for (const auto& [mark, number] : {std::pair("{p}", at.row > 1 ? at.row - 1 : 60),
                     std::pair("{n}", at.row + 1), std::pair("{f}", at.row + 5)})
                text = text::replaceAll(text, mark, std::to_string(number));
            const std::uint64_t revision = a.revision();
            for (Workbook* wb : {&a, &b}) {
                if (text.front() == '=') wb->getSheet(sheet).getCell(at).setValue(text);
                else wb->getSheet(sheet).getCell(at).setValue(std::stod(text));
            }
            kept += a.revision() == revision;
        }
        static CellValue result(Workbook& wb, std::size_t sheet, CellAddress at) {
            try {
                return wb.getSheet(sheet).getCell(at).getCalculatedValue();
            } catch (const CalculationException&) {
                return "cannot be calculated";
            }
        }
        void compare(std::size_t sheet, CellAddress at) {
            b.getCalculation().clearCache();
            EQUAL(result(a, sheet, at), result(b, sheet, at));
        }
    };
    int kept = 0;
    // Each formula on its own, while the cells below it are filled one by one
    for (const char* const formula : kFormulas) {
        Pair pair;
        for (std::uint32_t row = 1; row <= 5; ++row)
            for (std::uint32_t column = 1; column <= 3; ++column)
                pair.write(0, {column, row}, std::to_string(row * column));
        pair.write(0, {4, 6}, formula);
        pair.compare(0, {4, 6});
        for (std::uint32_t i = 0; i < 48; ++i) {
            const CellAddress at{1 + i / 2 % 3, 7 + i / 6};
            for (const char* const value : {"3", "=1+4"}) {
                pair.write(i % 2, at, value);
                pair.compare(0, {4, 6});
            }
        }
        kept += pair.kept;
    }
    // Many of them together, most of the time further down, like code that fills a table
    std::mt19937 random(5);
    const auto below = [&](std::size_t n) {
        return static_cast<std::uint32_t>(std::uniform_int_distribution<std::size_t>(0, n - 1)(random));
    };
    for (int round = 0; round < 60; ++round) {
        Pair pair;
        for (std::uint32_t step = 0; step < 100; ++step) {
            const std::size_t sheet = below(6) == 0 ? 1 : 0;
            const CellAddress at{1 + step % 4, 1 + (below(12) == 0 ? below(30) : step / 4)};
            pair.write(sheet, at, below(3) == 0 ? kFormulas[below(std::size(kFormulas))] : std::to_string(below(9)));
            if (below(2) == 0) pair.compare(sheet, at);
            if (below(4) == 0) pair.compare(below(2), {1 + below(4), 1 + below(at.row)});
        }
        for (std::uint32_t i = 0; i < 120; ++i) pair.compare(i % 7 == 0, {1 + i % 4, 1 + i / 4});
        kept += pair.kept;
    }
    CHECK(kept > 1000);
}

TEST(hidden_rows_in_totals) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, "=SUBTOTAL(9,A1:A4)"}, {2, "=SUBTOTAL(109,A1:A4)"}, {3, "=AGGREGATE(9,5,A1:A4)"}, {4}});
    const auto totals = [&](double all, double visible, double aggregate) {
        EQUAL(s.getCell("B1").getCalculatedValue(), all);
        EQUAL(s.getCell("B2").getCalculatedValue(), visible);
        EQUAL(s.getCell("B3").getCalculatedValue(), aggregate);
    };
    totals(10, 10, 10);
    s.getRowDimension(2).setVisible(false);
    totals(10, 8, 8);
    s.getRowDimension(2).setVisible(true);
    totals(10, 10, 10);
    s.setAutoFilter("A1:A4");
    s.getRowDimension(3).setVisible(false);  // now it counts as filtered out, not as hidden by hand
    totals(7, 7, 7);
    s.getAutoFilter().reset();
    totals(10, 7, 7);
}

TEST(array_formula) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 4}, {2, 5}, {3, 6}});
    s.setArrayFormula("C1:C3", "=A1:A3*B1:B3").setArrayFormula("D1", "=SUM(A1:A3*B1:B3)");
    EQUAL(s.getCell("C2").getCalculatedValue(), 10);
    EQUAL(s.getCell("C3").getCalculatedValue(), 18);
    EQUAL(s.getCell("D1").getCalculatedValue(), 32);
    // Part of an array cannot be changed; writing to the main cell removes the array.
    THROWS(s.setCellValue("C2", 1), Exception);
    s.setCellValue("C1", 7).setCellValue("C2", 1);
    EQUAL(s.getCell("C2").getCalculatedValue(), 1);
    CHECK(s.getArrayFormulaRanges().empty());
}

TEST(empty_cell_in_an_array_formula) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 5);
    s.setArrayFormula("C1:C2", "=A1:A2");
    EQUAL(s.getCell("C1").getCalculatedValue(), 5);
    EQUAL(s.getCell("C2").getCalculatedValue(), 0);
}

TEST(custom_function) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    wb.getCalculation().registerFunction("WITHVAT", 2, 2, [](const std::vector<CellArray>& a) -> CellValue {
        return a[0].at(0, 0).toNumber() * (1 + a[1].at(0, 0).toNumber());
    });
    s.setCellValue("A1", 100).setCellValue("A2", "=WITHVAT(A1,0.2)");
    EQUAL(s.getCell("A2").getCalculatedValue(), 120);
    EQUAL(wb.getCalculation().calculate("=SUM(A1:A2)", s), 220);
    for (const char* formula : {"WITHVAT(1)", "WITHVAT(1,2,3)"})
        THROWS(wb.getCalculation().calculate(formula, s), CalculationException);
    EQUAL(wb.getCalculation().calculate("WITHVAT(NA(),1)", s), ErrorCode::NA);
    CHECK(Calculation::isFunctionSupported("sum") && !Calculation::isFunctionSupported("WITHVAT"));
    // It may return the content of a cell and calculate others, but not change the workbook.
    wb.getCalculation().registerFunction(
        "CONTENT", 0, -1, [&](const std::vector<CellArray>&) { return s.getCell("C9").getValue(); });
    Formula stored("1+1");
    stored.cached = 7.0;
    s.setCellValueExplicit("C9", CellValue(stored), DataType::Formula);
    EQUAL(wb.getCalculation().calculate("CONTENT()", s), 7);  // of a formula, the result that came with it
    int calls = 0;
    wb.getCalculation().registerFunction("INTERFERE", 0, 0, [&](const std::vector<CellArray>&) -> CellValue {
        if (++calls > 5) return 1;
        s.setCellValue("C1", calls);
        return s.getCell("A2").getCalculatedValue();
    });
    s.setCellValue("B1", "=INTERFERE()").setCellValue("B2", "=B1+1").setCellValue("B3", "=INTERFERE(1)");
    for (const char* cell : {"B1", "B2", "B3"}) THROWS(s.getCell(cell).getCalculatedValue(), CalculationException);
    THROWS(wb.getCalculation().calculate("INTERFERE()", s), CalculationException);
    // Not even if the cells that are being calculated disappear
    wb.getCalculation().registerFunction("REMOVE", 0, 0, [&](const std::vector<CellArray>&) -> CellValue {
        s.removeRow(1, 9);
        return 1;
    });
    s.setCellValue("B1", "=REMOVE()").setCellValue("B2", "=B1+1").setCellValue("B9", "=SUM(B1:B2)");
    const Cell& last = s.getCell("B9");
    THROWS(last.getCalculatedValue(), CalculationException);
    EQUAL(s.getCellCount(), 0);
}

TEST(names) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    Worksheet& other = wb.createSheet("B");
    s.setCellValue("A1", 5);
    other.setCellValue("A1", 7);
    wb.addNamedRange("value", s, "A1");
    wb.addNamedRange("value", other, "A1", true);
    wb.addDefinedName({"rate", "0.18"});
    s.setCellValue("C1", "=VALUE*rate");
    other.setCellValue("C1", "=value*2");
    NEAR(s.getCell("C1").getCalculatedValue().number(), 0.9);
    EQUAL(other.getCell("C1").getCalculatedValue(), 14);
    THROWS(wb.addDefinedName({"A1", "1"}), Exception);
    THROWS(wb.addDefinedName({"two words", "1"}), Exception);
}

TEST(unions) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2, 3}, {4, 5, 6}});
    wb.addDefinedName({"List", "Sheet1!$A$1:$A$2,Sheet1!$C$1:$C$2"});
    EQUAL(s.setCellValue("E1", "=SUM(List)").getCell("E1").getCalculatedValue(), 14);
    EQUAL(s.setCellValue("E2", "=SUM((A1,B2),C1)").getCell("E2").getCalculatedValue(), 9);
    for (const char* type : {"Xlsx", "Xls", "Ods"}) {
        const auto back =
            IOFactory::createReader(type)->loadFromMemory(IOFactory::createWriter(wb, type)->saveToMemory());
        EQUAL(back->getSheet(0).getCell("E1").getCalculatedValue(), 14);
        EQUAL(back->getSheet(0).getCell("E2").getCalculatedValue(), 9);
    }
    // A number written with a decimal comma is not silently taken for a union.
    THROWS(s.setCellValue("E3", "=1,5").getCell("E3").getCalculatedValue(), CalculationException);
}

TEST(results_stored_by_excel) {
    // Stored values in real Excel files
    NEAR(evaluate("=VDB(1,0,14,2.5,3.5,1.25,FALSE)").number(), 0.0707476519386454);
    NEAR(evaluate("=VDB(1,0,14,3.5,4.5,1.25,FALSE)").number(), 0.0687262904546841);
    NEAR(evaluate("=VDB(1,0,14,13.5,14,1.25,FALSE)").number(), 0.034363145227342);
    NEAR(evaluate("=VDB(1,0,14,11,12,1.25,FALSE)").number(), 0.0686678993837795);
    EQUAL(evaluate("=VLOOKUP(9,{1,2;3,4},0,FALSE)"), ErrorCode::NA);
    EQUAL(evaluate("=VLOOKUP(3,{1,2;3,4},0,FALSE)"), ErrorCode::Value);
    EQUAL(evaluate("=VLOOKUP(3,{1,2;3,4},3,FALSE)"), ErrorCode::Ref);
    EQUAL(evaluate("=SUMIF(#REF!,\">0\")"), ErrorCode::Ref);
    EQUAL(evaluate("=DEC2BIN(-25,0)"), ErrorCode::Num);
    EQUAL(evaluate("=DEC2BIN(-25,5)"), "1111100111");
    EQUAL(evaluate("=DEC2HEX(-25,11)"), ErrorCode::Num);
}

TEST(formula_rewriting) {
    using namespace formula;
    EQUAL(shiftReferences("A1+$B$2+C$3+Data!D4", 1, 2), "B3+$B$2+D$3+Data!E6");
    EQUAL(shiftReferences("A1", -1, 0), "#REF!");
    EQUAL(renameSheet("Old!A1+'Old'!B1+\"Old!A1\"", "Old", "New Name"), "'New Name'!A1+'New Name'!B1+\"Old!A1\"");
    EQUAL(removeSheet("Old!A1+B1", "Old"), "#REF!+B1");
    EQUAL(addFunctionPrefixes("CONCAT(A1)+SUM(B1)+STDEV.S(C1:C3)"), "_xlfn.CONCAT(A1)+SUM(B1)+_xlfn.STDEV.S(C1:C3)");
    EQUAL(stripFunctionPrefixes("_xlfn.CONCAT(A1)+_xlfn._xlws.SORT(B1:B3)"), "CONCAT(A1)+SORT(B1:B3)");
    EQUAL(applyEdit("SUM(A1:A10)", "S", {"S", true, 11, 1, true}), "SUM(A1:A10)");
    EQUAL(applyEdit("SUM(A1:A10)", "S", {"S", true, 1, 10, false}), "SUM(#REF!)");
    EQUAL(applyEdit("A:C", "S", {"S", false, 2, 1, true}), "A:D");
    EQUAL(shiftReferences("A1+$B2+C$3+1:2+D:E", 0, 0), "A1+$B2+C$3+1:2+D:E");
    EQUAL(shiftReferences("A1048576+XFD1+A:A+1:1", 1, 1), "#REF!+#REF!+B:B+2:2");
    EQUAL(renameSheet("Old!Rate+New!A1+SUM(Old:New!A1)+[1]Old!A1+Rate", "old", "It's"),
        "'It''s'!Rate+New!A1+SUM('It''s:New'!A1)+[1]Old!A1+Rate");
    EQUAL(removeSheet("Old!Rate+SUM(New:Old!A1)+[1]Old!A1+Other!A1", "Old"), "#REF!+SUM(#REF!)+[1]Old!A1+Other!A1");
    // What cannot be parsed stays as it is.
    for (const char* f : {"\"Old!A1", "Old!A1+'"}) EQUAL(renameSheet(f, "Old", "New"), f);
    EQUAL(externalLinkOf("SUM([2]Data!A1:B2,[3]!Rate)+Data!A1"), 3);
    EQUAL(externalLinkOf("[Book.xlsx]Data!A1"), 1000000);
    EQUAL(externalLinkOf("Table1[Amount]"), 0);
}

TEST(tokens) {
    using namespace formula;
    const auto errorOf = [](const char* text) {
        return tokenize(text).at(0).type == TokenType::Error ? std::string(errorText(tokenize(text).at(0).error))
                                                             : "no error";
    };
    for (const char* error : {"#NULL!", "#DIV/0!", "#VALUE!", "#REF!", "#NAME?", "#NUM!", "#N/A"})
        EQUAL(errorOf(error), error);
    EQUAL(errorOf("#n/a"), "#N/A");
    EQUAL(errorOf("#REF!A1:B2"), "#REF!");
    EQUAL(errorOf("Data!#REF!"), "#REF!");
    for (const char* error : {"#SPILL!", "#CALC!", "#GETTING_DATA", "#BLOCKED!"})
        EQUAL(errorOf(error), "#N/A");  // newer than this library
    EQUAL(tokenize("#REF!A1:B2").size(), 1);
    for (const char* reference : {"A1", "$A$1:B$2", "A:$C", "$1:2", "Data!A1", "'It''s'!A1:B2", "Data:Other!A1",
             "'It''s:Other'!A1", "'[1]Data'!A1"}) {
        const auto tokens = tokenize(reference);
        EQUAL(tokens.size(), 1);
        CHECK(tokens.at(0).type == TokenType::Reference);
        EQUAL(tokens.at(0).reference.toString(), reference);
    }
    for (const char* unsupported : {"Table1[[#Data],[a'[b]:[c]]", "A1#", "[@Amount]"}) {
        CHECK(tokenize(unsupported).at(0).type == TokenType::Unsupported);
        EQUAL(tokenize(unsupported).at(0).text, unsupported);
    }
    for (const char* name : {"Rate", "Data!Rate", "XFE1", "A1048577", "_a.b", "größe"})
        CHECK(tokenize(name).at(0).type == TokenType::Name);
}

TEST(syntax_errors) {
    // Messages as in PHPExcel, but they say what is wrong and where.
    const std::pair<const char*, const char*> cases[] = {{"1+", "Formula Error: unexpected end in '1+'"},
        {"\"a", "Formula Error at position 1: unterminated string in '\"a'"},
        {"'a!A1", "Formula Error at position 1: unterminated sheet name in ''a!A1'"},
        {"'a'A1", "Formula Error at position 1: expected '!' after sheet name in ''a'A1'"},
        {"1+2a", "Formula Error at position 3: invalid number in '1+2a'"},
        {"1e999", "Formula Error at position 1: invalid number in '1e999'"},
        {"#", "Formula Error at position 1: unexpected '#' in '#'"},
        {"Data!", "Formula Error at position 6: expected a reference in 'Data!'"},
        {"A$B1", "Formula Error at position 1: invalid reference 'A$B1' in 'A$B1'"},
        {"[1", "Formula Error at position 1: unterminated '[' in '[1'"},
        {"T[[a]", "Formula Error at position 1: unterminated '[' in 'T[[a]'"},
        {"1~2", "Formula Error at position 2: unexpected character '~' in '1~2'"},
        {"SUM(1", "Formula Error: expected ')' in 'SUM(1'"}, {")", "Formula Error: unexpected ')' in ')'"},
        {"1 2", "Formula Error: unexpected '2' in '1 2'"}, {"1%:2", "Formula Error: unexpected ':' in '1%:2'"},
        {"{1,2;3}", "Formula Error: array rows have different lengths in '{1,2;3}'"},
        {"{A1}", "Formula Error: array constants may only hold values in '{A1}'"},
        {"{1", "Formula Error: expected '}' in '{1'"},
        {"IF()", "Wrong number of arguments for IF(): 0 given, 1-3 expected"}};
    Workbook wb;
    for (const auto& [formula, message] : cases) {
        try {
            wb.getCalculation().calculate(formula, wb.getActiveSheet());
            check::fail(__FILE__, __LINE__, std::string(formula) + " was accepted");
        } catch (const CalculationException& e) {
            check::equal(__FILE__, __LINE__, formula, std::string(e.what()), message);
        }
    }
}

TEST(what_cannot_be_calculated) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("B1", 2).setCellValue("B2", 3);
    const auto value = [&](const char* formula) { return wb.getCalculation().calculate(formula, s); };
    for (const char* formula : {"[1]Data!A1", "[1]!Rate", "SUM(A1#)", "Table1[Amount]", "Nowhere!A1"})
        EQUAL(value(formula), ErrorCode::Ref);
    EQUAL(value("NOFUNCTION(1)"), ErrorCode::Name);
    EQUAL(value("SUM(,)"), 0);
    EQUAL(value("@B1"), 2);
    EQUAL(value("_xlfn.CONCAT(1,2)"), "12");
    for (const char* formula : {"SUBTOTAL(12,B1)", "SUBTOTAL(99,B1)", "AGGREGATE(20,1,B1)", "NOT(\"x\")", "\"a\"+1"})
        EQUAL(value(formula), ErrorCode::Value);
    EQUAL(value("NOT(\"false\")"), true);
    EQUAL(value("MATCH(\"z*\",B1:B2,0)"), ErrorCode::NA);
    EQUAL(value("CONVERT(0,\"C\",\"K\")"), 273.15);
    EQUAL(value("CONVERT(273.15,\"K\",\"C\")"), 0);
    EQUAL(value("GAMMADIST(1E10,1E10,1,TRUE)"), ErrorCode::Num);  // would take too many steps
    EQUAL(value("GAMMADIST(1E14+2,1E14,1,TRUE)"), ErrorCode::Num);
    EQUAL(value("GAMMADIST(1E12,1.0000001E12,1,TRUE)"), ErrorCode::Num);
    EQUAL(value("GAMMADIST(1E11,1E10,1,TRUE)"), 1);
    // Results that would not fit into memory
    wb.createSheet("Large").setCellValue("XFD1048576", 1);
    THROWS(value("SUMPRODUCT(Large!A:XFD*1)"), CalculationException);
    THROWS(wb.getCalculation().calculateArray("Large!A:XFD*1", s), CalculationException);
    EQUAL(value("SUMPRODUCT(Large!A:A*Large!1:1)"), ErrorCode::Num);
    EQUAL(wb.getCalculation().calculateArray("Large!A:A*Large!1:1", s).at(0, 0), ErrorCode::Num);
    s.setArrayFormula("D1:E2", "=Large!A:A*Large!1:1");
    EQUAL(s.getCell("E2").getCalculatedValue(), ErrorCode::Num);
    // Arrays that are used again are kept, up to a limit.
    EQUAL(
        value(
            "SUMPRODUCT(Large!A:A+0)+SUMPRODUCT(Large!B:B+0)+SUMPRODUCT(Large!C:C+0)+SUMPRODUCT(Large!D:D+0)+SUMPRODUCT(Large!A:A+0)"),
        0);
}

TEST(hidden_dependencies) {
    // INDIRECT hides what a formula depends on; long chains and circles are found nevertheless.
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    const auto indirect = [](std::uint32_t row) { return "INDIRECT(\"A" + std::to_string(row) + "\")"; };
    for (std::uint32_t row = 1; row < 300; ++row) s.setCellValue(1, row, "=" + indirect(row + 1) + "+1");
    s.setCellValue("A300", 1);
    EQUAL(wb.getCalculation().calculate(indirect(1), s), 300);
    EQUAL(wb.getCalculation().calculateArray(indirect(2) + "+{1,2}", s).at(0, 1), 301);
    s.setCellValue("A300", "=" + indirect(1));
    try {
        wb.getCalculation().calculate(indirect(1), s);
        check::fail(__FILE__, __LINE__, "the circle was not found");
    } catch (const CalculationException& e) {
        CHECK(std::string(e.what()).find("Circular reference at Sheet1!A") != std::string::npos);
    }
    s.setCellValue("C1", "=2-1");
    // A formula that can be calculated on its own can also be calculated at the end of a long chain, where part of
    // the stack is in use. Whether a very deep one can be calculated at all depends on the compiler.
    const auto result = [&](const std::string& formula) {
        try {
            return wb.getCalculation().calculate(formula, s).toString();
        } catch (const CalculationException& e) {
            return std::string(e.what());
        }
    };
    for (int i = 0; i < 16; ++i) {
        const std::string name = "Deep" + std::to_string(i);
        std::string deep = i == 0 ? "INDIRECT(\"C1\")" : "Deep" + std::to_string(i - 1);
        for (int k = 0; k < 90; ++k) deep = "ABS(" + deep + ")";
        wb.addDefinedName({name, deep});
        for (std::uint32_t row = 1; row < 40; ++row) s.setCellValue(1, row, "=" + indirect(row + 1) + "+" + name);
        s.setCellValue("A40", 0);
        const std::string alone = result(name);
        CHECK(alone == "1" || (i > 0 && alone == "Formula is nested too deeply"));
        if (alone == "1") EQUAL(result(indirect(1)), "39");
    }
}

TEST(prefixes_of_new_functions) {
    using namespace formula;
    // A prefix read from a file has to be written back the same; one we do not know must never be removed.
    for (const char* f : {"_xlfn._xlws.FILTER(A1:A9,B1:B9>1)", "_xlfn._xlws.SORT(A1:A9)", "_xlfn.UNIQUE(A1:A9)",
             "_xlfn.LET(_xlpm.x,1,_xlpm.x+1)", "_xlfn.BRANDNEWFUNCTION(1)", "SUM(_xlfn.ANCHORARRAY(A1))",
             "_xlfn.STDEV.S(A1:A3)"})
        EQUAL(addFunctionPrefixes(stripFunctionPrefixes(f)), f);
    EQUAL(stripFunctionPrefixes("_xlfn._xlws.FILTER(A1,B1)"), "FILTER(A1,B1)");
    EQUAL(stripFunctionPrefixes("_xlfn.BRANDNEWFUNCTION(1)"), "_xlfn.BRANDNEWFUNCTION(1)");
}

TEST(table_references) {
    using namespace formula;
    Table t;
    t.name = "Verkäufe";
    t.sheet = "Data 1";
    t.range = CellRange::parse("B3:E10");
    t.totalsRows = 1;
    t.columns = {{"month", 0}, {"quantity", 1}, {"unit [usd]", 2}, {"amount", 3}};  // lowercase name → position
    TableSet tables;
    tables.add(t);
    const auto resolve = [&](const char* f, const char* sheet = "Data 1") {
        return resolveTables(f, tables, sheet, CellAddress::parse("G5"));
    };
    EQUAL(resolve("SUM(Verkäufe[Amount])"), "SUM($E$4:$E$9)");
    EQUAL(resolve("SUM(verkäufe[amount])", "Other"), "SUM('Data 1'!$E$4:$E$9)");
    EQUAL(resolve("Verkäufe[[#This Row],[Quantity]]*2"), "$C5*2");
    EQUAL(resolve("SUM(Verkäufe[[#This Row],[Quantity]:[Amount]])"), "SUM($C5:$E5)");
    EQUAL(resolve("COUNTA(Verkäufe[])"), "COUNTA($B$4:$E$9)");
    EQUAL(resolve("COUNTA(Verkäufe[#All])"), "COUNTA($B$3:$E$10)");
    EQUAL(resolve("Verkäufe[[#Headers],[Month]]"), "$B$3");
    EQUAL(resolve("Verkäufe[[#Totals],[Amount]]"), "$E$10");
    EQUAL(resolve("ROWS(Verkäufe[[#Headers],[#Data],[Quantity]])"), "ROWS($C$3:$C$9)");
    EQUAL(resolve("SUM(Verkäufe['Unit '[USD']])"), "SUM($D$4:$D$9)");
    EQUAL(resolve("SUM(Verkäufe[Missing])"), "SUM(#REF!)");
    EQUAL(resolve("SUM(Other[Amount])"), "SUM(Other[Amount])");
    EQUAL(resolve("Verkäufe[@Amount]+Verkäufe[@[Unit '[USD']]]"), "$E5+$D5");
    EQUAL(resolve("COUNTA(Verkäufe[@])"), "COUNTA($B5:$E5)");
    EQUAL(resolve("COUNTA(Verkäufe[[#Data],[#Totals]])"), "COUNTA($B$4:$E$10)");
    for (const char* f : {"Verkäufe[[#Nothing],[Month]]", "Verkäufe[[Month]x]"}) EQUAL(resolve(f), f);
    Table bare = t;
    bare.name = "Bare";
    bare.headerRows = bare.totalsRows = 0;
    bare.range = CellRange::parse("B3:B3");
    tables.add(bare);
    EQUAL(resolve("Bare[#Headers]"), "#REF!");
    EQUAL(resolve("Bare[[#Totals],[Month]]"), "#REF!");
    EQUAL(resolve("Bare[Amount]"), "#REF!");  // a column beyond the table
    EQUAL(resolve("Bare[Month]"), "$B$3");
    bare.name = "Empty";
    bare.headerRows = 1;
    tables.add(bare);
    EQUAL(resolve("Empty[Month]"), "#REF!");  // there are no rows
    EQUAL(resolve("\"Verkäufe[Amount]\""), "\"Verkäufe[Amount]\"");
    EQUAL(resolveTables("Verkäufe[[#This Row],[Quantity]]", tables, "Data 1", CellAddress::parse("G20")), "#VALUE!");
}

TEST(intersection_and_spill_operators) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1}, {2}, {3}});
    s.setArrayFormula("B1:B3", "=A1:A3*10");
    s.setCellValue("C2", "=SINGLE(A1:A3)")
        .setCellValue("D1", "=SUM(ANCHORARRAY(B1))")
        .setCellValue("D2", "=ANCHORARRAY(A1)");
    EQUAL(s.getCell("C2").getCalculatedValue(), 2);
    EQUAL(s.getCell("D1").getCalculatedValue(), 60);
    EQUAL(s.getCell("D2").getCalculatedValue(), ErrorCode::Ref);
}

TEST(localized_formulas) {
    const struct {
        const char* locale;
        const char* local;
        const char* english;
    } cases[] = {{"de", "=WENN(A1>0;SUMME(B1:B5);0,5)", "=IF(A1>0,SUM(B1:B5),0.5)"},
        {"de", "=SVERWEIS(A2;Preise!$A$1:$C$50;3;FALSCH)", "=VLOOKUP(A2,Preise!$A$1:$C$50,3,FALSE)"},
        {"de", "=ANZAHL2({1.2,5;\"a\".WAHR})", "=COUNTA({1,2.5;\"a\",TRUE})"},
        {"fr_FR", "=SOMMEPROD((A1:A9=\"x;1,5\")*1,25)", "=SUMPRODUCT((A1:A9=\"x;1,5\")*1.25)"},
        {"es", "=SI.ERROR(SUMA({1\\2;3\\4});#¡VALOR!)", "=IFERROR(SUM({1,2;3,4}),#VALUE!)"},
        {"pt-BR", "='Receita; Custo'!A1&\"ok\"&SE(VERDADEIRO;1;2)", "='Receita; Custo'!A1&\"ok\"&IF(TRUE,1,2)"},
        {"ru", "=СУММ({1;2:3;4};Лист1!A1)", "=SUM({1,2;3,4},Лист1!A1)"},
        {"tr", "=EĞER(DOĞRU;TOPLA.ÇARPIM(A1:A3);#YOK)", "=IF(TRUE,SUMPRODUCT(A1:A3),#N/A)"},
        {"en-GB", "=IF(A1>0,SUM({1,2;3,4}),0.5)", "=IF(A1>0,SUM({1,2;3,4}),0.5)"}};
    for (const auto& c : cases) {
        EQUAL(Calculation::translateToEnglish(c.local, c.locale), c.english);
        EQUAL(Calculation::translateToLocale(c.english, c.locale), c.local);
    }
    const auto german = [](const char* formula) { return Calculation::translateToEnglish(formula, "de"); };
    EQUAL(german("=SUM(A1;,5;1,5E-3)"), "=SUM(A1,.5,1.5E-3)");  // English names are accepted too
    EQUAL(german("=Monat+monat(A1)"), "=Monat+MONTH(A1)");      // only calls are translated
    EQUAL(german("=A1#+#+\"open"), "=A1#+#+\"open");            // what is not understood stays as it is
    EQUAL(evaluate(german("=RUNDEN(MITTELWERT(1,5;2,25);1)")), 1.9);
    // In Turkish the difference between ı and i does not matter.
    EQUAL(Calculation::translateToEnglish("=eğer(a1;min(1;2);MİN(3;4))", "tr"), "=IF(a1,MIN(1,2),MIN(3,4))");
    THROWS(Calculation::translateToLocale("=1", "xx"), Exception);
}

TEST(localized_names_do_not_clash) {
    // Every function name that is translated has to come back as the same name.
    for (const std::string& locale : Calculation::getLocales()) {
        for (const std::string& name : Calculation::getFunctionNames()) {
            const std::string english = "=" + name + "(1)";
            const std::string local = Calculation::translateToLocale(english, locale);
            const std::string back = Calculation::translateToEnglish(local, locale);
            if (back != english) check::fail("locale", 0, locale + ": " + name + " → " + local + " → " + back);
        }
    }
}

TEST(empty_argument) {
    // "VLOOKUP(x,A:B,2,)" passes an empty last argument: it counts as FALSE (exact match), not as the default
    // (approximate match).
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, "a"}, {2, "b"}, {4, "c"}});
    const auto show = [&](const char* f) {
        return Calculation(wb).calculate(std::string("=") + f, s, CellAddress{4, 9}).toString();
    };
    EQUAL(show("VLOOKUP(3,A1:B3,2,)"), "#N/A");
    EQUAL(show("VLOOKUP(3,A1:B3,2)"), "b");
    EQUAL(show("VLOOKUP(4,A1:B3,2,)"), "c");
    EQUAL(show("HLOOKUP(3,A1:B3,2,)"), "#N/A");
    EQUAL(show("MATCH(3,A1:A3,)"), "#N/A");
    EQUAL(show("MATCH(4,A1:A3,)"), "3");
    EQUAL(show("MATCH(3,A1:A3)"), "2");
    EQUAL(show("INDIRECT(\"R2C2\",)"), "b");
    EQUAL(show("LEFT(\"abc\",)&RIGHT(\"abc\",)"), "");
    EQUAL(show("LEFT(\"abc\")&RIGHT(\"abc\")"), "ac");
    EQUAL(show("FIXED(1234.567,)"), "1,235");
    EQUAL(show("DOLLAR(1234.567,)"), "$1,235");
    EQUAL(show("LOG(100,)"), "#NUM!");
    EQUAL(show("WEEKDAY(1,)"), "#NUM!");
    EQUAL(show("SEARCH(\"b\",\"abc\",)"), "#VALUE!");
    EQUAL(show("SUBSTITUTE(\"aa\",\"a\",\"b\",)"), "#VALUE!");
    // In these functions Excel, too, treats an empty argument as not written.
    EQUAL(show("ADDRESS(1,1,,,\"S\")"), "S!$A$1");
    EQUAL(show("OFFSET(A1,1,1,,)"), "b");
    EQUAL(show("XLOOKUP(3,A1:A3,B1:B3,,-1)"), "b");
}

TEST(function_details) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2, "x"}, {2, 2, 4}, {3, 2, 5}});
    const auto show = [&](const char* f) {
        return Calculation(wb).calculate(std::string("=") + f, s, CellAddress{8, 9}).toString();
    };
    // 1900 counts as a leap year
    EQUAL(show("DATE(1900,2,29)"), "60");
    EQUAL(show("DATE(1900,1,60)"), "60");
    EQUAL(show("DATE(1900,3,0)"), "60");
    EQUAL(show("DATE(1900,2,30)"), "61");
    EQUAL(show("DATEVALUE(\"1900-02-29\")"), "60");
    EQUAL(show("DATEVALUE(\"1901-02-29\")"), "#VALUE!");
    EQUAL(show("DATEVALUE(\"12/2008\")"), "39783");
    EQUAL(show("DATEVALUE(\"10/32\")"), "11963");
    EQUAL(show("DATEVALUE(\"5/13\")=DATE(YEAR(TODAY()),5,13)"), "TRUE");
    // YD: the end is moved to the year of the start
    EQUAL(show("DATEDIF(DATE(2007,1,1),DATE(2008,7,1),\"yd\")"), "181");
    EQUAL(show("DATEDIF(DATE(2007,12,25),DATE(2010,3,17),\"yd\")"), "82");
    EQUAL(show("DATEDIF(DATE(1960,12,19),DATE(2008,6,28),\"yd\")"), "191");
    EQUAL(show("DATEDIF(DATE(2016,1,1),DATE(2017,12,31),\"yd\")"), "365");
    EQUAL(show("DATEDIF(DATE(1960,12,19),DATE(2012,1,26),\"yd\")"), "38");
    // An array of delimiters, and an empty delimiter
    EQUAL(show("TEXTAFTER(\"red-blue+green\",{\"+\",\"-\"})"), "blue+green");
    EQUAL(show("TEXTAFTER(\"red-blue+green\",{\"+\",\"-\"},2)"), "green");
    EQUAL(show("TEXTBEFORE(\"red-blue+green\",{\"+\",\"-\"},-1)"), "red-blue");
    EQUAL(show("TEXTBEFORE(\"a::b:c\",{\":\",\"::\"})&TEXTAFTER(\"a::b:c\",{\":\",\"::\"})"), "ab:c");
    EQUAL(show("TEXTAFTER(\"abc\",\"\")&TEXTBEFORE(\"abc\",\"\")&TEXTBEFORE(\"abc\",\"\",-1)"), "abcabc");
    // Functions of the old Analysis ToolPak do not accept booleans
    for (const char* f :
        {"BIN2DEC(TRUE)", "DEC2HEX(TRUE)", "ERF(TRUE)", "DELTA(1,TRUE)", "COMPLEX(TRUE,1)", "BESSELJ(TRUE,1)",
            "EDATE(TRUE,1)", "LCM(6,FALSE)", "MROUND(TRUE,2)", "SQRTPI(TRUE)", "MULTINOMIAL(3,TRUE)"})
        EQUAL(show(f), "#VALUE!");
    EQUAL(show("BESSELJ(0,1)&BESSELI(0,3)&BESSELJ(0,0)"), "001");
    EQUAL(show("LCM(7,0,-1)"), "#NUM!");
    EQUAL(show("SERIESSUM(2,1,2,C1:C3)"), "#VALUE!");
    EQUAL(show("FVSCHEDULE(100,C1:C3)"), "#VALUE!");
    EQUAL(show("XNPV(0.1,C1:C3,A1:A3)"), "#VALUE!");
    EQUAL(show("CHITEST(A1:A3,{1;-1;2})"), "#NUM!");
    EQUAL(show("ROUND(DB(12000,2000,3.5,2,1),3)"), "4651.199");
    EQUAL(show("TYPE(A1:A3)&\"/\"&TYPE(A1)"), "64/1");
    // A variable that is constant or depends on the others is removed from the model; its coefficient becomes 0
    EQUAL(show("TREND({1;2;3},B1:B3,{4;5})"), "2");
    EQUAL(show("SUM(LINEST(A1:A3,B1:B3))"), "2");
    EQUAL(show("INDEX(LINEST({3;5;7;9},{1,2;2,4;3,6;4,8}),1,1)"), "0");
    EQUAL(show("INDEX(LINEST({3;5;7;9},{1,2;2,4;3,6;4,8}),1,2)"), "2");
}

TEST(argument_counts) {
    CHECK(Calculation::getFunctionArguments("vlookup") == std::pair(3, 4));
    CHECK(Calculation::getFunctionArguments("SUM") == std::pair(1, -1));
    CHECK(!Calculation::getFunctionArguments("NOSUCH"));
}

TEST(bond_day_counts) {
    // The expected values are Excel's; with day count methods 2 and 3 they differ from the documented formula.
    const auto price = [](int basis) {
        return evaluate("=PRICE(DATE(2008,2,15),DATE(2017,11,15),0.0575,0.065,100,2," + std::to_string(basis) + ")")
            .number();
    };
    CHECK(std::abs(price(2) - 94.636564030025099) < 1e-10);
    CHECK(std::abs(price(3) - 94.635174796784497) < 1e-10);
    CHECK(std::abs(price(0) - 94.634361621322) < 1e-10);
    const double yield = evaluate("=YIELD(DATE(2008,2,15),DATE(2017,11,15),0.0575,94.6365640300251,100,2,2)").number();
    CHECK(std::abs(yield - 0.065) < 1e-9);
}

TEST(value_locale) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    EQUAL(Calculation(wb).calculate("=VALUE(\"1,234.5\")", s).toString(), "1234.5");
    wb.getFormatOptions() = FormatOptions::forLanguage("de");
    EQUAL(Calculation(wb).calculate("=VALUE(\"1.234,5\")", s).toString(), "1234.5");
    EQUAL(Calculation(wb).calculate("=VALUE(\"1.250,00 €\")", s).toString(), "1250");
}

TEST(error_passed_to_a_custom_function) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, "=1/0"}});
    Calculation c(wb);
    int calls = 0;
    c.registerFunction("SIZE", 1, 1, [&](const std::vector<CellArray>& a) {
        ++calls;
        return CellValue(static_cast<double>(a[0].values.size()));
    });
    EQUAL(c.calculate("=SIZE(1/0)", s).toString(), "#DIV/0!");
    EQUAL(c.calculate("=SIZE(B1)", s).toString(), "#DIV/0!");
    EQUAL(calls, 0);
    EQUAL(c.calculate("=SIZE(A1:B1)", s).number(), 2);
}

// 1904 calendar of old Mac files: the same days have numbers lower by 1462, and the results do not change.
TEST(calendar_1904) {
    struct Case {
        const char* formula;  ///< the letters a, b and c are replaced with days
        bool isDate;
    };
    static constexpr Case kCases[] = {{"WEEKDAY({a})", false}, {"WEEKDAY({b},2)", false}, {"WEEKNUM({a})", false},
        {"WEEKNUM({b},2)", false}, {"WEEKNUM({b},21)", false}, {"ISOWEEKNUM({a})", false}, {"YEAR({a})", false},
        {"MONTH({b})", false}, {"DAY({c})", false}, {"DAYS({b},{a})", false}, {"DAYS360({a},{b})", false},
        {"DAYS360({a},{b},TRUE)", false}, {"DATEDIF({a},{b},\"y\")", false}, {"DATEDIF({a},{b},\"md\")", false},
        {"DATEDIF({a},{b},\"yd\")", false}, {"YEARFRAC({a},{b})", false}, {"YEARFRAC({a},{b},1)", false},
        {"YEARFRAC({a},{b},4)", false}, {"NETWORKDAYS({a},{b},{c})", false},
        {"NETWORKDAYS.INTL({a},{b},11,{c})", false}, {"WORKDAY({a},30,{c})", true}, {"WORKDAY({b},-700,{c})", true},
        {"WORKDAY.INTL({a},100,\"0000011\",{c})", true}, {"EDATE({a},1)", true}, {"EDATE({b},-13)", true},
        {"EOMONTH({a},0)", true}, {"EOMONTH({b},25)", true}, {"COUPPCD({a},{b},2)", true},
        {"COUPNCD({a},{b},4,1)", true}, {"COUPNUM({a},{b},4)", false}, {"COUPDAYBS({a},{b},2,1)", false},
        {"COUPDAYS({a},{b},2,1)", false}, {"COUPDAYSNC({a},{b},2,0)", false},
        {"PRICE({a},{b},0.05,0.06,100,2,1)", false}, {"YIELD({a},{b},0.05,95,100,2,0)", false},
        {"DURATION({a},{b},0.05,0.06,2)", false}, {"DISC({a},{b},97,100,1)", false},
        {"ACCRINT({a},{c},{b},0.1,1000,2,0)", false}, {"ACCRINTM({a},{b},0.1,1000,1)", false},
        {"AMORLINC(2400,{a},{b},300,1,0.15,1)", false}, {"TBILLPRICE({a},{c},0.09)", false},
        {"XNPV(0.09,H1:H3,G1:G3)", false}, {"XIRR(H1:H3,G1:G3)", false}, {"DATE(2026,2,28)", true},
        {"DATEVALUE(\"2026-12-24\")", true}, {"TEXT({a},\"yyyy-mm-dd\")", false}};
    const double days[][3] = {{45322, 47542, 45400}, {46080, 46082, 46081}, {44620, 46446, 44800}, {1500, 40000, 1700},
        {42369, 42735, 42600}};
    Workbook wb1900, wb1904;
    wb1904.setDate1904(true);
    for (const auto& d : days) {
        for (Workbook* wb : {&wb1900, &wb1904}) {
            Worksheet& s = wb->getActiveSheet();
            const double shift = wb == &wb1904 ? 1462 : 0;
            for (std::uint32_t i = 0; i < 3; ++i)
                s.setCellValue(7, i + 1, d[i == 0 ? 0 : 3 - i] - shift)
                    .setCellValue(8, i + 1, i == 0 ? -1000.0 : 700.0);
        }
        for (const Case& c : kCases) {
            const auto evaluate = [&](Workbook& wb, double shift) {
                std::string formula = c.formula;
                for (int i = 0; i < 3; ++i) {
                    const std::string mark = {'{', static_cast<char>('a' + i), '}'};
                    for (std::size_t at; (at = formula.find(mark)) != std::string::npos;)
                        formula.replace(at, 3, std::to_string(static_cast<int>(d[i] - shift)));
                }
                return wb.getCalculation().calculate("=" + formula, wb.getActiveSheet());
            };
            const CellValue a = evaluate(wb1900, 0), b = evaluate(wb1904, 1462);
            if (a.isNumber() && b.isNumber()) NEAR(b.number() + (c.isDate ? 1462 : 0), a.number());
            else check::equal(__FILE__, __LINE__, c.formula, b, a);
        }
    }
    // A result before the start of the calendar
    EQUAL(wb1904.getCalculation().calculate("=EDATE(10,-1)", wb1904.getActiveSheet()), CellValue(ErrorCode::Num));
    EQUAL(wb1904.getCalculation().calculate("=EDATE(0,1)", wb1904.getActiveSheet()), CellValue(31));
}

// WORKDAY, which skips whole weeks, gives the same result as counting day by day.
TEST(workday_skips) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    std::vector<int> holidays;
    for (int i = 0; i < 40; ++i) {
        holidays.push_back(46000 + (i * 37) % 500 - 200);
        s.setCellValue(1, static_cast<std::uint32_t>(i + 1), holidays.back());
    }
    const auto weekday = [](int day) { return ((day - 2) % 7 + 7) % 7; };  // 0 = Monday
    for (const std::string mask : {"0000011", "1000000", "1111110", "0101010"}) {
        for (int start = 45990; start < 46004; ++start) {
            for (const int n : {1, 2, 5, 6, 11, 40, 173, 300, -1, -4, -9, -90, -211}) {
                int day = start, left = std::abs(n);
                while (left > 0) {
                    day += n > 0 ? 1 : -1;
                    if (mask[static_cast<std::size_t>(weekday(day))] == '0' &&
                        std::find(holidays.begin(), holidays.end(), day) == holidays.end())
                        --left;
                }
                EQUAL(wb.getCalculation().calculate("=WORKDAY.INTL(" + std::to_string(start) + "," + std::to_string(n) +
                              ",\"" + mask + "\",A1:A40)",
                          s),
                    CellValue(day));
            }
        }
    }
    EQUAL(wb.getCalculation().calculate("=WORKDAY(46000,1000000)", s), CellValue(46000 + 1400000));
    EQUAL(wb.getCalculation().calculate("=WORKDAY(46015,0)", s), CellValue(46015));
}
