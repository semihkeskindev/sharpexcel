// Damaged and malicious files: the reader has to open them or throw sharpexcel::Exception;
// it must not crash, hang or ask for excessive memory.
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <random>

#include "check.hpp"
#include "util/ole.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

std::string sample(FileFormat format) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (std::uint32_t r = 1; r <= 30; ++r)
        s.setCellValue(1, r, "text " + std::to_string(r))
            .setCellValue(2, r, r * 1.5)
            .setCellValue(3, r, "=B" + std::to_string(r) + "*2");
    s.getStyle("A1:C1").getFont().setBold();
    s.mergeCells("E1:F2");
    s.getComment("A1") = Comment("not");
    s.setHyperlink("A2", {"https://example.com"});
    s.addDataValidation("B1:B9", DataValidation::whole(1, 9));
    DifferentialStyle style;
    style.bold = true;
    s.addConditionalRule("B1:B9", ConditionalRule::cellIs(DataValidation::Operator::Greater, "5", style));
    s.setArrayFormula("H1:H3", "=B1:B3*2");
    return IOFactory::createWriter(wb, format)->saveToMemory();
}

/// true: it was read, false: an understandable exception. Anything else is a test failure.
bool survives(FileFormat format, const std::string& data) {
    try {
        const auto wb = IOFactory::createReader(format)->loadFromMemory(data);
        for (std::size_t i = 0; i < wb->getSheetCount(); ++i) {
            for (const auto& row : wb->getSheet(i).rows()) {
                for (const Cell& c : row) static_cast<void>(c.getFormattedValue());
            }
        }
        return true;
    } catch (const Exception&) {
        return false;
    }
}

void mutate(std::string& data, std::mt19937& random) {
    const int changes = 1 + static_cast<int>(random() % 6);
    for (int i = 0; i < changes && !data.empty(); ++i) {
        const std::size_t at = random() % data.size();
        switch (random() % 4) {
            case 0: data[at] = static_cast<char>(random()); break;
            case 1: data[at] = static_cast<char>(data[at] ^ (1 << (random() % 8))); break;
            case 2: data.erase(at, 1 + random() % 8); break;
            default: data.insert(at, data.substr(random() % data.size(), 1 + random() % 16)); break;
        }
    }
}

/// Unpacks the XML files in a zip, damages them and packs them again, so that the format reader itself is
/// tested and not the CRC check.
std::string mutatePackage(const std::string& archive, std::mt19937& random) {
    const zip::ZipReader reader(archive);
    const std::size_t target = random() % reader.names().size();
    zip::ZipWriter writer;
    for (std::size_t i = 0; i < reader.names().size(); ++i) {
        std::string part = reader.read(reader.names()[i]);
        if (i == target) mutate(part, random);
        writer.add(reader.names()[i], part, false);
    }
    return writer.finish();
}

}  // namespace

TEST(damaged_packages) {
    std::mt19937 random(42);
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Ods}) {
        const std::string original = sample(format);
        CHECK(survives(format, original));
        int opened = 0;
        for (int i = 0; i < 400; ++i) opened += survives(format, mutatePackage(original, random));
        for (int i = 0; i < 100; ++i) {
            std::string data = original;
            mutate(data, random);
            survives(format, data);
        }
        CHECK(opened > 0 && opened < 400);
    }
}

TEST(damaged_xls) {
    std::mt19937 random(43);
    const std::string original = sample(FileFormat::Xls);
    const std::string workbook = ole::Reader(original).read("Workbook");
    int opened = 0;
    for (int i = 0; i < 1500; ++i) {
        std::string stream = workbook;
        mutate(stream, random);
        opened += survives(FileFormat::Xls, ole::write({{"Workbook", stream}}));
    }
    for (int i = 0; i < 300; ++i) {
        std::string data = original;
        mutate(data, random);
        survives(FileFormat::Xls, data);
    }
    CHECK(opened > 0 && opened < 1500);
}

TEST(truncated_files) {
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods}) {
        const std::string original = sample(format);
        for (std::size_t n = 0; n < original.size(); n += 1 + original.size() / 60)
            survives(format, original.substr(0, n));
        THROWS(IOFactory::createReader(format)->loadFromMemory(""), Exception);
        THROWS(IOFactory::createReader(format)->loadFromMemory("this is not a spreadsheet"), Exception);
    }
}

TEST(wrong_format) {
    THROWS(XlsxReader().loadFromMemory(sample(FileFormat::Xls)), ReaderException);
    THROWS(XlsReader().loadFromMemory(sample(FileFormat::Xlsx)), ReaderException);
    THROWS(OdsReader().loadFromMemory(sample(FileFormat::Xlsx)), ReaderException);
    // An encrypted xlsx is inside an OLE container; the error has to say so.
    try {
        XlsxReader().loadFromMemory(
            ole::write({{"EncryptedPackage", std::string(5000, 'x')}, {"EncryptionInfo", "x"}}));
        CHECK(false);
    } catch (const ReaderException& e) {
        CHECK(std::string(e.what()).find("password") != std::string::npos);
    }
}

TEST(malicious_content) {
    // Huge repeat counts in a small file must not use up the memory.
    zip::ZipWriter ods;
    ods.add("mimetype", "application/vnd.oasis.opendocument.spreadsheet", false);
    ods.add("content.xml",
        "<office:document-content xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\" "
        "xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\"><office:body><office:spreadsheet><table:table table:name=\"a\">"
        "<table:table-row table:number-rows-repeated=\"1048576\"><table:table-cell table:number-columns-repeated=\"16384\" office:value-type=\"float\" office:value=\"1\">"
        "<text:p>1</text:p></table:table-cell></table:table-row></table:table></office:spreadsheet></office:body></office:document-content>");
    THROWS(OdsReader().loadFromMemory(ods.finish()), ReaderException);

    // Nested entity definitions (billion laughs) are not expanded.
    zip::ZipWriter xlsx;
    xlsx.add("xl/workbook.xml",
        "<!DOCTYPE a [<!ENTITY b \"xxxxxxxxxx\"><!ENTITY c \"&b;&b;&b;&b;&b;&b;\">]><workbook><sheets><sheet name=\"&c;\" sheetId=\"1\"/></sheets></workbook>");
    survives(FileFormat::Xlsx, xlsx.finish());

    // A deeply nested formula does not overflow the stack.
    Workbook wb;
    std::string deep = "=1";
    for (int i = 0; i < 20000; ++i) deep = "=(" + deep.substr(1) + ")";
    wb.getActiveSheet().setCellValue("A1", deep);
    THROWS(wb.getActiveSheet().getCell("A1").getCalculatedValue(), CalculationException);
}

namespace {

double seconds(const std::function<void()>& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

/// Longest time for a single calculation (s); exceeding it means an endless or quadratic loop. Can be changed
/// with SHARPEXCEL_PATIENCE.
#if defined(__SANITIZE_ADDRESS__)
constexpr double kSlowdown = 10;
#elif defined(__has_feature)
constexpr double kSlowdown = __has_feature(address_sanitizer) ? 10 : 1;
#else
constexpr double kSlowdown = 1;
#endif
const double kPatience =
    (std::getenv("SHARPEXCEL_PATIENCE") ? std::atof(std::getenv("SHARPEXCEL_PATIENCE")) : 20) * kSlowdown;

}  // namespace

// Every function with every kind of argument. For a long run: SHARPEXCEL_ROUNDS=3000 ./sharpexcel_tests
// every_function
TEST(every_function_with_every_value) {
    static constexpr const char* kValues[] = {"1", "0", "-1", "2.5", "3", "10", "1E+300", "-1E+300", "1E-300",
        "9007199254740993", "2147483647", "-2147483648", "4294967296", "1E+9", "32768", "0.5", "1%", "\"\"", "\"a\"",
        "\"5\"", "\" 1 \"", "\"A1\"", "\"*\"", "\"R1C1\"", "\"dd.mm.yyyy\"", "\"2026-12-24\"", "\"1+2i\"", "\"FF\"",
        "\"<>\"", "TRUE", "FALSE", "NA()", "1/0", "#REF!", "", "A1", "B3", "E9", "F1", "A1:C4", "A1:A4", "A2:C2", "A:A",
        "1:1", "A1:XFD1048576", "E5:F9", "{1,2;3,4}", "{1}", "{\"a\",\"b\"}", "{1;2;3}", "(A1,B2)", "(A1:B2,C3)",
        "S2!A1", "Missing!A1", "Sheet1:S2!A1", "A1:C4 B2:B9", "A1 C9", "AREA", "CONSTANT", "NOSUCHNAME", "NOSUCHFN(1)",
        "MINE(1,A1:B2)", "INDIRECT(\"A1:B2\")", "OFFSET(A1,1,1,2,2)", "ROW(A1:A3)", "A1:A3*2", "TRANSPOSE(A1:C2)",
        "IF({1,0},A1:A2,B1:B2)", "MMULT(A1:B2,{1E+300,-1E+300;1E+300,1E+300})", "46015", "2958465", "2958466", "-46015",
        "-A1:A3"};
    const char* const request = std::getenv("SHARPEXCEL_ROUNDS");
    const int rounds = request ? std::max(1, std::atoi(request)) : 12;
    std::mt19937 random(static_cast<std::mt19937::result_type>(rounds));

    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 1)
        .setCellValue("B1", "bir")
        .setCellValue("C1", true)
        .setCellValue("A2", 2)
        .setCellValue("B2", 5)
        .setCellValue("A3", 3);
    s.setCellValue("B3", "=1/0")
        .setCellValue("C3", "=A1+1")
        .setCellValue("A4", "=NA()")
        .setCellValue("B4", -4.5)
        .setCellValue("C4", "1E+300");
    wb.createSheet("S2").setCellValue("A1", 7);
    wb.addDefinedName({"AREA", "Sheet1!$A$1:$B$2"});
    wb.addDefinedName({"CONSTANT", "5"});
    Calculation& calculation = wb.getCalculation();
    calculation.registerFunction(
        "MINE", 0, -1, [](const std::vector<CellArray>& a) { return CellValue(static_cast<double>(a.size())); });

    int done = 0;
    for (const std::string& name : Calculation::getFunctionNames()) {
        const auto [least, most] = *Calculation::getFunctionArguments(name);
        const int highest = most < 0 ? least + 3 : std::min(most, least + 3);
        for (int count = least; count <= highest; ++count) {
            for (int round = 0; round < (count == 0 ? 1 : rounds); ++round) {
                std::string formula = "=" + name + "(";
                for (int i = 0; i < count; ++i) {
                    if (i) formula += ",";
                    // Small integers: the codes of functions such as SUBTOTAL, AGGREGATE and WEEKDAY
                    if (random() % 4 == 0) formula += std::to_string(random() % 21 + (random() % 5 == 0 ? 100 : 0));
                    else formula += kValues[random() % std::size(kValues)];
                }
                formula += random() % 6 == 0 ? ")+1" : ")";
                const double took = seconds([&] {
                    for (const bool array : {false, true}) {
                        try {
                            if (array) calculation.calculateArray(formula, s, {6, 1});
                            else s.setCellValue("F1", formula).getCell("F1").getCalculatedValue();
                        } catch (const CalculationException&) {
                        }
                    }
                });
                ++done;
                if (took > kPatience) check::fail(__FILE__, __LINE__, formula + " " + std::to_string(took) + " s");
            }
        }
    }
    CHECK(done > 5000);
}

// The stack does not overflow, and no internal exception leaks out, even when a function is nested 199 times in
// itself.
TEST(deep_formulas) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "=1+1").setCellValue("B1", "=A1+1");
    const auto repeat = [](const std::string& piece, int n) {
        std::string out;
        for (int i = 0; i < n; ++i) out += piece;
        return out;
    };
    for (const std::string& name : Calculation::getFunctionNames()) {
        const int least = std::max(1, Calculation::getFunctionArguments(name)->first);
        for (int place = 0; place < std::min(least, 4); ++place) {
            const std::string formula = "=" + repeat(name + "(" + repeat("1,", place), 199) + "INDIRECT(\"B1\")+B1" +
                repeat(repeat(",1", least - place - 1) + ")", 199);
            try {
                wb.getCalculation().clearCache();
                wb.getCalculation().calculate(formula, s);
            } catch (const CalculationException&) {
            }
            try {
                s.setCellValue("C1", formula).getCell("C1").getCalculatedValue();
            } catch (const CalculationException&) {
            }
        }
    }
    const std::string deep = "=" + repeat("IF(TRUE,", 190) + "INDIRECT(\"B1\")+B1" + repeat(")", 190);
    wb.getCalculation().clearCache();
    EQUAL(wb.getCalculation().calculate(deep, s), CellValue(6));
    EQUAL(s.setCellValue("C1", deep).getCell("C1").getCalculatedValue(), CellValue(6));
    // Deep formulas that call each other with INDIRECT: the invisible chain is resolved too.
    for (int r = 1; r <= 300; ++r)
        s.setCellValue(5, static_cast<std::uint32_t>(r),
            r == 300
                ? "=1"
                : "=" + repeat("IF(TRUE,", 100) + "INDIRECT(\"E" + std::to_string(r + 1) + "\")+1" + repeat(")", 100));
    EQUAL(s.getCell("E1").getCalculatedValue(), CellValue(300));
}

// A cell that cannot be calculated is tried once. Without remembering it, each of these would take time
// quadratic in the number of rows.
TEST(chains_of_broken_cells) {
    const auto chain = [](const std::string& first, std::uint32_t rows) {
        auto wb = std::make_unique<Workbook>();
        Worksheet& s = wb->getActiveSheet();
        s.setCellValue("A1", first);
        for (std::uint32_t r = 2; r <= rows; ++r) s.setCellValue(1, r, "=A" + std::to_string(r - 1) + "+1");
        return wb;
    };
    for (const std::string first : {"=A1", "=A20000", "=1+", "=INDIRECT(\"A20000\")", "=PI(1)"}) {
        const auto wb = chain(first, 20000);
        const double took = seconds([&] { IOFactory::createWriter(*wb, FileFormat::Csv)->saveToMemory(); });
        if (took > kPatience) check::fail(__FILE__, __LINE__, first + " " + std::to_string(took) + " s");
        THROWS(wb->getActiveSheet().getCell("A20000").getCalculatedValue(), CalculationException);
        THROWS(wb->getActiveSheet().getCell("A1").getCalculatedValue(), CalculationException);
        wb->getActiveSheet().setCellValue("A1", 1);  // once it is fixed, all of them are calculated
        EQUAL(wb->getActiveSheet().getCell("A20000").getCalculatedValue(), CellValue(20000));
    }
    // Every cell covered by a broken array formula, every cell that uses a broken name
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    std::string deep = "=";
    for (int i = 0; i < 150; ++i) deep += "1+(";
    deep += "1" + std::string(150, ')');
    s.setArrayFormula("A1:A60000", deep);
    for (std::uint32_t r = 1; r <= 60000; ++r) s.getCell(1, r);
    wb.addDefinedName({"BROKEN", deep.substr(1)});
    for (std::uint32_t r = 1; r <= 60000; ++r) s.setCellValue(3, r, "=BROKEN+1");
    CHECK(seconds([&] { IOFactory::createWriter(wb, FileFormat::Ods)->saveToMemory(); }) < kPatience);
}

// A loop error is only reported for cells that really are in a loop.
TEST(loops_and_branches_not_taken) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    const auto value = [&](const char* cell) { return s.getCell(cell).getCalculatedValue(); };
    // A broken or circular cell in the branch that is not taken does not affect the result.
    s.setCellValue("A1", "=IF(TRUE,1,B1)").setCellValue("B1", "=A1+1");
    EQUAL(value("B1"), CellValue(2));
    EQUAL(value("A1"), CellValue(1));
    s.setCellValue("C1", "=IF(FALSE,C2,5)").setCellValue("C2", "=1+").setCellValue("C3", "=IF(TRUE,C2,5)");
    EQUAL(value("C1"), CellValue(5));
    THROWS(value("C3"), CalculationException);
    THROWS(value("C2"), CalculationException);
    EQUAL(value("C1"), CellValue(5));
    // D1 requests E1 invisibly, and E2, which E1 does not use, requests D1. E2 looks circular at first and is
    // calculated later.
    for (const auto& order : {std::vector<const char*>{"D1", "E1", "E2"}, {"E2", "D1", "E1"}, {"E1", "E2", "D1"}}) {
        wb.getCalculation().clearCache();
        s.setCellValue("D1", "=INDIRECT(\"E1\")").setCellValue("E1", "=IF(TRUE,1,E2)").setCellValue("E2", "=D1+1");
        for (const char* cell : order) EQUAL(value(cell), CellValue(std::string(cell) == "E2" ? 2 : 1));
    }
    // A real loop is a loop from wherever you look at it; cells that depend on it are not calculated either.
    s.setCellValue("G1", "=G2+1")
        .setCellValue("G2", "=INDIRECT(\"G3\")")
        .setCellValue("G3", "=G1")
        .setCellValue("G4", "=G2")
        .setCellValue("G5", "=IF(FALSE,G4,7)");
    for (const char* cell : {"G4", "G2", "G5", "G1", "G3", "G4"}) {
        if (std::string(cell) == "G5") EQUAL(value(cell), CellValue(7));
        else THROWS(value(cell), CalculationException);
    }
    s.setCellValue("G3", 4);
    EQUAL(value("G4"), CellValue(4));
}

// A few names that use each other hundreds of times (the formula version of "billion laughs") are not expanded
// forever.
TEST(multiplying_names) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (int i = 0; i < 12; ++i) {
        std::string formula = "1";
        for (int k = 0; k < 60; ++k) formula += "+LAYER_" + std::to_string(i + 1);
        wb.addDefinedName({"LAYER_" + std::to_string(i), i == 11 ? "1" : formula});
    }
    s.setCellValue("A1", "=LAYER_0");
    s.setCellValue("A2", "=LAYER_10");
    CHECK(seconds([&] { THROWS(s.getCell("A1").getCalculatedValue(), CalculationException); }) < kPatience);
    EQUAL(s.getCell("A2").getCalculatedValue(), CellValue(61));
}

// Short versions of recurring findings
TEST(missing_or_unsuitable_arguments) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", 3).setCellValue("A2", 1).setCellValue("A3", 2);
    const auto result = [&](const char* formula) { return wb.getCalculation().calculate(formula, s); };
    for (const char* code : {"14", "15", "16", "17", "18", "19"}) {
        EQUAL(result(("=AGGREGATE(" + std::string(code) + ",1,A1:A3)").c_str()), CellValue(ErrorCode::Value));
    }
    EQUAL(result("=AGGREGATE(14,1,A1:A3,1)"), CellValue(3));
    EQUAL(result("=AGGREGATE(13,1,{1,5,5,2,2})"), CellValue(5));
    EQUAL(result("=VLOOKUP(1,1,1)"), CellValue(1));
    EQUAL(result("=HLOOKUP(TRUE,TRUE,1)"), CellValue(true));
    EQUAL(result("=VLOOKUP(5,1,1)"), CellValue(1));
    EQUAL(result("=CELL(3)"), CellValue(ErrorCode::Value));
    EQUAL(result("=REPT(\"\",2147483647)"), CellValue(""));
    // An intermediate result that overflows becomes NaN; it must never reach a sort or a loop condition.
    EQUAL(result("=SMALL(MMULT({1E+300,1E+300;1E+300,1E+300},{1E+300,1;-1E+300,1}),1)"), CellValue(ErrorCode::Num));
    EQUAL(result("=LCM(1E+300,7)"), CellValue(ErrorCode::Num));
    EQUAL(result("=GCD(1E+300,7)"), CellValue(ErrorCode::Num));
    EQUAL(result("=LCM(4,6)"), CellValue(12));
    EQUAL(result("=ROUND(5,-2147483647)"), CellValue(0));
    // Days outside Excel's date range
    for (const char* formula :
        {"=ACCRINTM(1,1E+300,0.1,1000,1)", "=ACCRINT(1,2,1E+300,0.1,1000,1,1)", "=PRICEMAT(1,1E+300,1,0.1,0.1,1)",
            "=YIELDMAT(1,1E+300,1,0.1,100,1)", "=DISC(1,1E+300,97,100,1)", "=COUPNUM(1,1E+300,4)", "=EDATE(1E+300,1)",
            "=EOMONTH(2958466,0)", "=DAYS(1E+300,1)", "=YEARFRAC(1,1E+300,1)", "=BINOM.INV(1E+300,0.5,0.5)",
            "=CUMIPMT(1,1E+300,1,1E+300,1E+300,0)", "=WORKDAY(1,2147483647)", "=WORKDAY(1000,-5000)"})
        EQUAL(result(formula), CellValue(ErrorCode::Num));
}

namespace {

/// The plainest interpretation of formulas: every cell is calculated from scratch without looking at anything
/// stored.
/// Empty result: a broken formula or a loop was found.
struct PlainModel {
    struct Rule {
        enum Kind { Constant, Add, Choose, Hidden, Sum, Broken, Name } kind = Constant;
        int a = 0, b = 0, c = 0;
    };
    std::vector<Rule> rules;

    std::string formula(int i) const {
        const Rule& r = rules[static_cast<std::size_t>(i)];
        const auto cell = [](int k) { return "A" + std::to_string(k + 1); };
        switch (r.kind) {
            case Rule::Constant: return "=" + std::to_string(r.a - 2);
            case Rule::Add: return "=" + cell(r.a) + "+" + cell(r.b);
            case Rule::Choose: return "=IF(" + cell(r.a) + ">0," + cell(r.b) + "," + cell(r.c) + ")";
            case Rule::Hidden: return "=INDIRECT(\"" + cell(r.a) + "\")+1";
            case Rule::Sum:
                return "=SUM(" + cell(r.a) + ":" + cell(std::min(r.a + 2, static_cast<int>(rules.size()) - 1)) + ")";
            case Rule::Name: return "=AD_" + std::to_string(r.a) + "*2";
            case Rule::Broken: return "=1+";
        }
        return "";
    }

    std::optional<double> value(int i, unsigned running = 0) const {
        if (running >> i & 1) return std::nullopt;
        running |= 1u << i;
        const Rule& r = rules[static_cast<std::size_t>(i)];
        switch (r.kind) {
            case Rule::Constant: return r.a - 2;
            case Rule::Add: {
                const auto x = value(r.a, running);
                const auto y = x ? value(r.b, running) : x;
                return y ? std::optional(*x + *y) : std::nullopt;
            }
            case Rule::Choose: {
                const auto x = value(r.a, running);
                return x ? value(*x > 0 ? r.b : r.c, running) : x;
            }
            case Rule::Hidden:
            case Rule::Name: {
                const auto x = value(r.a, running);
                return x ? std::optional(r.kind == Rule::Name ? *x * 2 : *x + 1) : x;
            }
            case Rule::Sum: {
                double total = 0;
                for (int k = r.a; k <= std::min(r.a + 2, static_cast<int>(rules.size()) - 1); ++k) {
                    const auto x = value(k, running);
                    if (!x) return x;
                    total += *x;
                }
                return total;
            }
            case Rule::Broken: return std::nullopt;
        }
        return std::nullopt;
    }
};

}  // namespace

// The results and errors kept by the engine must equal the plain interpretation, whichever cell it starts from.
TEST(random_dependencies) {
    std::mt19937 random(7);
    const char* const request = std::getenv("SHARPEXCEL_ROUNDS");
    const int graphs = request ? 100 * std::max(1, std::atoi(request)) : 3000;
    int failing = 0, computed = 0;
    for (int g = 0; g < graphs; ++g) {
        const int n = 2 + static_cast<int>(random() % 8);
        const auto pick = [&] { return static_cast<int>(random() % static_cast<unsigned>(n)); };
        PlainModel model;
        for (int i = 0; i < n; ++i) {
            const unsigned kind = static_cast<unsigned>(random() % 13);
            using Rule = PlainModel::Rule;
            Rule r;
            r.a = pick(), r.b = pick(), r.c = pick();
            r.kind = kind < 3 ? Rule::Constant
                : kind < 5    ? Rule::Add
                : kind < 8    ? Rule::Choose
                : kind < 10   ? Rule::Hidden
                : kind < 11   ? Rule::Sum
                : kind < 12   ? Rule::Name
                              : Rule::Broken;
            model.rules.push_back(r);
        }
        Workbook wb;
        Worksheet& s = wb.getActiveSheet();
        std::vector<int> order;
        for (int i = 0; i < n; ++i) {
            s.setCellValue(1, static_cast<std::uint32_t>(i + 1), model.formula(i));
            wb.addDefinedName({"AD_" + std::to_string(i), "Sheet1!$A$" + std::to_string(i + 1)});
            order.push_back(i);
        }
        for (int round = 0; round < 3; ++round) {
            std::shuffle(order.begin(), order.end(), random);
            wb.getCalculation().clearCache();
            for (const int i : order) {
                const auto expected = model.value(i);
                std::optional<double> actual;
                try {
                    actual = s.getCell(1, static_cast<std::uint32_t>(i + 1)).getCalculatedValue().number();
                } catch (const CalculationException&) {
                }
                ++(expected ? computed : failing);
                if (actual == expected) continue;
                std::string all;
                for (int k = 0; k < n; ++k) all += " A" + std::to_string(k + 1) + model.formula(k);
                check::fail(__FILE__, __LINE__,
                    "A" + std::to_string(i + 1) + " → " + (actual ? std::to_string(*actual) : "error") + ", expected " +
                        (expected ? std::to_string(*expected) : "error") + ":" + all);
                return;
            }
        }
    }
    CHECK(failing > graphs && computed > graphs);
}
