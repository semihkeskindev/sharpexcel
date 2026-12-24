// libFuzzer target. The first byte of the input selects what is tested; the rest is the content of that part.
// "make fuzz" in the root of the repository builds and runs it.
// Zip and OLE containers are built by hand: random bytes would never pass the CRC check and reach the actual
// readers.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

#include "core/access.hpp"
#include "core/input.hpp"
#include "formula/lexer.hpp"
#include "formula/parser.hpp"
#include "formula/rewrite.hpp"
#include "sharpexcel/sharpexcel.hpp"
#include "util/gif.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

constexpr std::uint64_t kLimit = 64u << 20;

/// Long but finite operations are cut short so that they do not slow down fuzzing. Some do a lot of work between two
/// calls, hence the clock; an operation that does not call at all for a long time is reported by libFuzzer.
struct Enough {};
int budget = 0;
std::chrono::steady_clock::time_point started;
void tick() {
    if (--budget < 0 || std::chrono::steady_clock::now() - started > std::chrono::seconds(5)) throw Enough();
}

const std::string& rels() {
    static const std::string all = [] {
        std::string s = "<Relationships>";
        const char* const items[][2] = {{"worksheet", "worksheets/sheet1.xml"}, {"styles", "styles.xml"},
            {"sharedStrings", "sharedStrings.xml"}, {"theme", "theme/theme1.xml"},
            {"externalLink", "externalLinks/externalLink1.xml"}};
        int id = 1;
        for (const auto& item : items)
            s += "<Relationship Id=\"rId" + std::to_string(id++) + "\" Type=\"x/" + item[0] + "\" Target=\"" + item[1] +
                "\"/>";
        return s + "</Relationships>";
    }();
    return all;
}

struct Part {
    const char* name;
    std::string content;
};

const std::vector<Part>& xlsxParts() {
    static const std::vector<Part> parts = {
        {"xl/worksheets/sheet1.xml",
            "<worksheet><sheetData><row r=\"1\"><c r=\"A1\" t=\"s\" s=\"1\"><v>0</v></c><c r=\"B1\"><f>SUM(C1:C9)</f><v>3</v></c></row></sheetData><drawing r:id=\"rId1\"/></worksheet>"},
        {"xl/styles.xml",
            "<styleSheet><fonts><font><sz val=\"11\"/></font></fonts><fills><fill/><fill/></fills><borders><border/></borders><cellXfs><xf/><xf numFmtId=\"14\"/></cellXfs></styleSheet>"},
        {"xl/sharedStrings.xml", "<sst><si><t>text</t></si></sst>"},
        {"xl/workbook.xml",
            "<workbook><sheets><sheet name=\"S\" sheetId=\"1\" r:id=\"rId1\"/></sheets><externalReferences><externalReference r:id=\"rId5\"/></externalReferences><definedNames><definedName name=\"name\">S!$A$1</definedName></definedNames></workbook>"},
        {"xl/drawings/drawing1.xml",
            "<wsDr><oneCellAnchor><from><col>1</col><row>1</row></from><ext cx=\"9525\" cy=\"9525\"/><graphicFrame><chart r:id=\"rId1\"/></graphicFrame></oneCellAnchor></wsDr>"},
        {"xl/charts/chart1.xml",
            "<chartSpace><chart><plotArea><barChart><ser><val><numRef><f>S!$A$1:$A$2</f></numRef></val></ser></barChart></plotArea></chart></chartSpace>"},
        {"xl/comments1.xml",
            "<comments><authors><author>a</author></authors><commentList><comment ref=\"A1\" authorId=\"0\"><text><t>x</t></text></comment></commentList></comments>"},
        {"xl/drawings/vmlDrawing1.vml",
            "<xml><v:shape style=\"width:99pt;visibility:visible\" fillcolor=\"#ffffe1\"><x:ClientData><x:Row>0</x:Row><x:Column>0</x:Column></x:ClientData></v:shape></xml>"},
        {"xl/tables/table1.xml",
            "<table displayName=\"T\" ref=\"A1:B3\"><tableColumns><tableColumn name=\"a\"/><tableColumn name=\"b\"/></tableColumns></table>"},
        {"xl/theme/theme1.xml", "<theme><clrScheme><lt1><srgbClr val=\"FFFFFF\"/></lt1></clrScheme></theme>"},
        {"docProps/core.xml",
            "<coreProperties><title>x</title><created>2026-01-01T00:00:00Z</created></coreProperties>"},
        {"xl/worksheets/_rels/sheet1.xml.rels",
            "<Relationships><Relationship Id=\"rId1\" Type=\"x/drawing\" Target=\"../drawings/drawing1.xml\"/><Relationship Id=\"rId2\" Type=\"x/comments\" Target=\"../comments1.xml\"/><Relationship Id=\"rId3\" Type=\"x/table\" Target=\"../tables/table1.xml\"/><Relationship Id=\"rId4\" Type=\"x/vmlDrawing\" Target=\"../drawings/vmlDrawing1.vml\"/></Relationships>"},
    };
    return parts;
}

std::string xlsx(std::size_t replaced, const std::string& content) {
    zip::ZipWriter z;
    z.add("_rels/.rels",
        "<Relationships><Relationship Id=\"rId1\" Type=\"x/officeDocument\" Target=\"xl/workbook.xml\"/><Relationship Id=\"rId2\" Type=\"x/core-properties\" Target=\"docProps/core.xml\"/></Relationships>",
        false);
    z.add("xl/_rels/workbook.xml.rels", rels(), false);
    z.add("xl/drawings/_rels/drawing1.xml.rels",
        "<Relationships><Relationship Id=\"rId1\" Type=\"x/chart\" Target=\"../charts/chart1.xml\"/></Relationships>",
        false);
    z.add("xl/externalLinks/externalLink1.xml", "<externalLink/>", false);
    for (std::size_t i = 0; i < xlsxParts().size(); ++i)
        z.add(xlsxParts()[i].name, i == replaced ? content : xlsxParts()[i].content, false);
    return z.finish();
}

std::string ods(std::size_t replaced, const std::string& content) {
    static const Part parts[] = {
        {"content.xml",
            "<office:document-content><office:body><office:spreadsheet><table:table table:name=\"a\"><table:table-row><table:table-cell office:value-type=\"float\" office:value=\"1\"/></table:table-row></table:table></office:spreadsheet></office:body></office:document-content>"},
        {"styles.xml", "<office:document-styles/>"}, {"settings.xml", "<office:document-settings/>"},
        {"meta.xml", "<office:document-meta/>"}};
    zip::ZipWriter z;
    z.add("mimetype", "application/vnd.oasis.opendocument.spreadsheet", false);
    for (std::size_t i = 0; i < 4; ++i) z.add(parts[i].name, i == replaced ? content : parts[i].content, false);
    return z.finish();
}

/// Puts damaged document properties next to a valid workbook.
std::string xlsWithProperties(const std::string& properties) {
    static const std::string book = [] {
        Workbook wb;
        const std::string file = XlsWriter(wb).saveToMemory();
        return ole::Reader(file).read("Workbook");
    }();
    return ole::write({{"Workbook", book}, {"\x05SummaryInformation", properties},
        {"\x05"
         "DocumentSummaryInformation",
            properties}});
}

/// Use the workbook that was read, the way applications do.
void use(Workbook& wb, std::uint8_t how) {
    const std::size_t sheets = std::min<std::size_t>(wb.getSheetCount(), 3);
    for (std::size_t i = 0; i < sheets; ++i) {
        std::size_t seen = 0;
        for (const auto& row : wb.getSheet(i).rows()) {
            for (const Cell& c : row) {
                if (++seen > 500) break;
                try {
                    c.getFormattedValue();
                } catch (const Exception&) {
                }
            }
        }
        wb.getSheet(i).applyAutoFilter();
    }
    static constexpr FileFormat kFormats[] = {
        FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv, FileFormat::Html};
    const FileFormat format = kFormats[how % 5];
    const std::string saved = IOFactory::createWriter(wb, format)->saveToMemory();
    if (format == FileFormat::Html) {
        if (saved.find("<script") != std::string::npos || saved.find("onerror=\"") != std::string::npos) std::abort();
        return;
    }
    // We must always be able to read what we wrote.
    const auto reader = IOFactory::createReader(format);
    reader->setMaxExpandedSize(kLimit * 4);
    const auto back = reader->loadFromMemory(saved);
    if (format == FileFormat::Xlsx && back->getSheetCount() != wb.getSheetCount()) std::abort();
    if (how & 0x40) {
        Worksheet& s = back->getSheet(0);
        s.insertNewRowBefore(1 + (how >> 5 & 1), 2);
        s.removeColumn("A", 1);
        back->copySheet(s);
        back->removeSheetByIndex(0);
    }
}

void readAs(FileFormat format, const std::string& data, std::uint8_t how) {
    const auto reader = IOFactory::createReader(format);
    reader->setMaxExpandedSize(kLimit);
    reader->setReadDataOnly((how & 0x80) != 0);
    const auto wb = reader->loadFromMemory(data);
    use(*wb, how);
}

const std::string& locale(std::uint8_t how) {
    static const std::vector<std::string> all = Calculation::getLocales();
    return all[how % all.size()];
}

void tryFormula(const std::string& text, std::uint8_t how) {
    static Workbook& wb = [&]() -> Workbook& {
        static Workbook book;
        Worksheet& s = book.getActiveSheet();
        for (std::uint32_t r = 1; r <= 12; ++r)
            s.setCellValue(1, r, r * 1.25 - 4)
                .setCellValue(2, r, "text" + std::to_string(r))
                .setCellValue(3, r, r % 3 == 0);
        s.setCellValue("D1", "=1/0").setCellValue("D2", "=NA()").setCellValue("D3", 46000.5).setCellValue("D4", "a*b?");
        book.addDefinedName({"name", "Sheet1!$A$1:$A$9"});
        return book;
    }();
    Worksheet& s = wb.getActiveSheet();
    try {
        wb.getCalculation().calculate(text, s, {6, 3});
        wb.getCalculation().calculateArray(text, s, {6, 3});
    } catch (const Exception&) {
    }
    formula::shiftReferences(text, 3, -2);
    formula::applyEdit(text, "Sheet1", {"Sheet1", true, 3, 2, false});
    formula::renameSheet(text, "Sheet1", "New'name");
    try {
        Calculation::translateToLocale(text, locale(how));
        Calculation::translateToEnglish(text, locale(how));
    } catch (const Exception&) {
    }
}

/// Builds formulas with valid syntax from bytes. Raw text very rarely gets to calls that are meaningful but
/// incomplete or unsuitable, such as VLOOKUP(1,1,1) or AGGREGATE(14,1,A1:A9).
class FormulaBuilder {
public:
    explicit FormulaBuilder(const std::string& bytes) : bytes_(bytes) {}
    bool done() const { return at_ >= bytes_.size(); }
    std::string formula() { return "=" + expression(0); }

private:
    unsigned next() { return at_ < bytes_.size() ? static_cast<unsigned char>(bytes_[at_++]) : 0; }

    std::string expression(int depth) {
        static constexpr const char* kValues[] = {"1E+300", "-1E+300", "1E-300", "9007199254740993", "2147483647",
            "-2147483648", "0.5", "1%", "\"\"", "\"a\"", "\"5\"", "\"*\"", "\"B2\"", "\"dd.mm.yyyy\"", "\"2026-12-24\"",
            "\"1+2i\"", "TRUE", "FALSE", "NA()", "1/0", "#REF!", "", "A1", "D3", "D6", "F9", "A1:C4", "A1:A9", "A2:C2",
            "A:A", "1:1", "A1:XFD1048576", "D5:D12", "{1,2;3,4}", "{\"a\",\"b\"}", "{1;2;3}", "(A1,B2)", "(A1:B2,C3)",
            "A1:C4 B2:B9", "name", "missing", "Missing!A1", "NOSUCHFN(1)", "46015", "2958466"};
        static constexpr const char* kOperators[] = {"+", "-", "*", "/", "^", "&", "=", "<>", "<", ">="};
        static const std::vector<std::string> names = Calculation::getFunctionNames();
        const unsigned kind = next();
        if (kind < 90) return kValues[kind % std::size(kValues)];
        if (kind < 120) return std::to_string(static_cast<int>(next()) - (kind % 2 ? 100 : 0));
        if (depth > 4) return "A1";
        if (kind < 135)
            return expression(depth + 1) + kOperators[next() % std::size(kOperators)] + expression(depth + 1);
        if (kind < 140) return "-(" + expression(depth + 1) + ")";
        if (kind < 145) return "INDIRECT(\"D" + std::to_string(5 + next() % 8) + "\")";
        const std::string& name = names[(next() * 256 + next()) % names.size()];
        const auto [least, most] = *Calculation::getFunctionArguments(name);
        const int spare = most < 0 ? 3 : std::min(most - least, 3);
        const int count = least + (spare > 0 ? static_cast<int>(next() % static_cast<unsigned>(spare + 1)) : 0);
        std::string out = name + "(";
        for (int i = 0; i < count; ++i) out += (i ? "," : "") + expression(depth + 1);
        return out + ")";
    }

    const std::string& bytes_;
    std::size_t at_ = 0;
};

/// A few cells that refer to each other: loops, broken branches, array formulas
void tryCells(const std::string& bytes) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (std::uint32_t r = 1; r <= 4; ++r)
        s.setCellValue(1, r, r * 1.25 - 2)
            .setCellValue(2, r, "text" + std::to_string(r))
            .setCellValue(3, r, r % 2 == 0);
    FormulaBuilder builder(bytes);
    for (std::uint32_t r = 5; r <= 12 && !builder.done(); ++r) {
        const std::string formula = builder.formula();
        if (r % 4 == 0) s.setArrayFormula("D" + std::to_string(r) + ":E" + std::to_string(r), formula);
        else s.setCellValue(4, r, formula);
    }
    wb.addDefinedName({"name", "Sheet1!$D$5:$D$7"});
    for (std::uint32_t r = 5; r <= 12; ++r) {
        for (std::uint32_t c = 4; c <= 5; ++c) {
            const Cell* cell = s.findCell({c, r});
            if (!cell) continue;
            try {
                cell->getFormattedValue();
            } catch (const Exception&) {
            }
        }
    }
}

void tryFormat(const std::string& data, std::uint8_t how) {
    const std::size_t cut = data.find('\n');
    const std::string code = data.substr(0, cut), value = cut == std::string::npos ? "1234.5678" : data.substr(cut + 1);
    const FormatOptions options = FormatOptions::forLanguage(locale(how));
    const double number = text::parseNumber(text::trim(value)).value_or(-0.5);
    for (const double v : {number, -number, 0.0, 46000.999988}) NumberFormat::format(v, code, options);
    NumberFormat::format(value, code, options);
    static const FormatOptions php = [] {
        FormatOptions o;
        o.phpStyle = true;
        return o;
    }();
    NumberFormat::format(number, code, php);
    NumberFormat::toText(number, "General", php);
    NumberFormat::isDate(code);
    detail::parseInput(value, options);
    detail::parseInput(value, FormatOptions());
    detail::Wildcard(code).matches(value);
    detail::Wildcard(code).search(value, 0);
    Date::parse(value, true, false, locale(how));
    Date::fromIso8601(value);
    try {
        parseRangeList(value);
    } catch (const Exception&) {
    }
    if (how % 4 == 0) {
        // ods describes a number format with elements, so it is taken apart and put together again.
        Workbook wb;
        wb.getActiveSheet().setCellValue("A1", number).getStyle("A1").getNumberFormat().setFormatCode(code);
        const auto back = OdsReader().loadFromMemory(OdsWriter(wb).saveToMemory());
        back->getSheet(0).getCell("A1").getFormattedValue();
    }
}

void tryEncoding(const std::string& data, std::uint8_t how) {
    static constexpr const char* kNames[] = {"utf-16", "utf-16be", "cp437", "cp737", "cp850", "cp866", "tis-620",
        "windows-1250", "windows-1251", "windows-1252", "windows-1255", "windows-1258", "koi8-u", "iso-8859-2",
        "iso-8859-15", "macintosh"};
    const std::size_t which = how % std::size(kNames);
    const int codepage = text::codepageFromName(kNames[which]);
    const std::string decoded = text::decode(data, codepage);
    if (!text::isValidUtf8(decoded)) std::abort();
    // Every byte of a single-byte code page has a character of its own.
    if (text::encode(decoded, codepage) != data && which >= 2) std::abort();
    text::codepageFromName(data);
    xml::unescape(data);
    detail::gifToPng(how & 1 ? "GIF89a" + data : data);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* bytes, std::size_t size) {
    if (size < 2) return 0;
    const std::uint8_t kind = bytes[0], how = bytes[1];
    const std::string data(reinterpret_cast<const char*>(bytes + 2), size - 2);
    budget = 3000;
    started = std::chrono::steady_clock::now();
    setInterruptHandler(tick);
    try {
        const std::size_t parts = xlsxParts().size();
        if (kind < 2 * parts) readAs(FileFormat::Xlsx, xlsx(kind % parts, data), how);
        else if (kind < 40) readAs(FileFormat::Ods, ods(kind % 4, data), how);
        else if (kind < 80) readAs(FileFormat::Xls, ole::write({{"Workbook", data}}), how);
        else if (kind < 90) readAs(FileFormat::Xls, data, how);
        else if (kind < 100) readAs(FileFormat::Xlsx, data, how);
        else if (kind < 110)
            readAs(
                IOFactory::identifyData(data) == FileFormat::Unknown ? FileFormat::Csv : IOFactory::identifyData(data),
                data, how);
        else if (kind < 120) readAs(FileFormat::Csv, data, how);
        else if (kind < 140) tryFormula(data, how);
        else if (kind < 160) tryFormula(FormulaBuilder(data).formula(), how);
        else if (kind < 180) tryCells(data);
        else if (kind < 220) tryFormat(data, how);
        else if (kind < 230) zip::inflate(data, how * 64u);
        else if (kind < 240) readAs(FileFormat::Xls, xlsWithProperties(data), how & 0x7F);
        else tryEncoding(data, how);
    } catch (const Exception&) {
    } catch (const Enough&) {
    }
    setInterruptHandler(nullptr);
    return 0;
}
