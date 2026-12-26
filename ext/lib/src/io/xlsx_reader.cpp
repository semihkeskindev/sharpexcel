// Reader for Excel 2007+ (.xlsx, .xlsm).
#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

#include "core/access.hpp"
#include "core/palette.hpp"
#include "formula/rewrite.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "io/ooxml.hpp"
#include "io/xlsx_chart.hpp"
#include "sharpexcel/datetime.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"
#include "util/zip.hpp"

namespace sharpexcel {

using namespace ooxml;

namespace {

using Event = xml::Reader::Event;

/// Resolves the target "../media/image1.png" against the folder of the part that has the relationship.
std::string resolvePath(std::string_view part, std::string_view target) {
    if (!target.empty() && target.front() == '/') return std::string(target.substr(1));
    std::vector<std::string_view> segments;
    const std::size_t slash = part.rfind('/');
    if (slash != std::string_view::npos) segments = text::split(part.substr(0, slash), '/');
    for (std::string_view segment : text::split(target, '/')) {
        if (segment == "..") {
            if (!segments.empty()) segments.pop_back();
        } else if (segment != "." && !segment.empty()) {
            segments.push_back(segment);
        }
    }
    std::string out;
    for (std::string_view segment : segments) {
        if (!out.empty()) out += '/';
        out += segment;
    }
    return out;
}

std::map<std::string, Relationship> readRelations(const zip::ZipReader& archive, const std::string& part) {
    std::map<std::string, Relationship> out;
    const std::size_t slash = part.rfind('/');
    const std::string folder = slash == std::string::npos ? "" : part.substr(0, slash + 1);
    const std::string path = folder + "_rels/" + part.substr(slash == std::string::npos ? 0 : slash + 1) + ".rels";
    if (!archive.contains(path)) return out;
    const std::string xml = archive.read(path);
    xml::Reader r(xml);
    for (Event event = r.next(); event != Event::Eof; event = r.next()) {
        if (event != Event::Start || r.name() != "Relationship") continue;
        Relationship relation;
        relation.id = r.attr("Id", "");
        const std::string type = r.attr("Type", "");
        relation.type = type.substr(type.rfind('/') + 1);
        relation.target = r.attr("Target", "");
        relation.external = r.attr("TargetMode", "") == "External";
        if (!relation.external && relation.type != "hyperlink") relation.target = resolvePath(part, relation.target);
        out.emplace(relation.id, std::move(relation));
    }
    return out;
}

struct SheetEntry {
    std::string name;
    std::string path;
    SheetState state = SheetState::Visible;
};

struct BookInfo {
    std::string path;
    std::map<std::string, Relationship> relations;
    std::vector<SheetEntry> sheets;  ///< without chart sheets
    std::vector<int> sheetOfIndex;   ///< order in the file → index in sheets (-1: skipped)
    bool date1904 = false;
    std::size_t activeTab = 0;
    WorkbookSecurity security;
    struct Name {
        std::string name, formula, comment;
        int scope;
        bool hidden;
    };
    std::vector<Name> names;
    std::vector<std::string> externalLinks;  ///< paths of the external workbook parts, in file order
};

BookInfo readBook(const zip::ZipReader& archive) {
    BookInfo book;
    for (const auto& [id, relation] : readRelations(archive, "")) {
        if (relation.type == "officeDocument") book.path = relation.target;
    }
    if (book.path.empty() || !archive.contains(book.path)) {
        if (archive.contains("xl/workbook.xml")) book.path = "xl/workbook.xml";
        else throw ReaderException("Not an XLSX workbook: main document part is missing");
    }
    book.relations = readRelations(archive, book.path);
    const std::string xml = archive.read(book.path);
    xml::Reader r(xml);
    for (Event event = r.next(); event != Event::Eof; event = r.next()) {
        if (event != Event::Start) continue;
        if (r.name() == "workbookPr") {
            book.date1904 = r.boolAttr("date1904", false);
        } else if (r.name() == "workbookView") {
            book.activeTab = static_cast<std::size_t>(std::max(0, r.intAttr("activeTab", 0)));
        } else if (r.name() == "workbookProtection") {
            book.security.lockStructure = r.boolAttr("lockStructure", false);
            book.security.lockWindows = r.boolAttr("lockWindows", false);
            book.security.passwordHash = text::asciiUpper(r.attr("workbookPassword", ""));
        } else if (r.name() == "sheet") {
            SheetEntry entry;
            entry.name = r.attr("name", "");
            entry.state = fromName(kStates, r.attr("state", "visible"), SheetState::Visible);
            const auto relation = book.relations.find(r.attr("r:id", r.attr("id", "")));
            if (relation != book.relations.end() && relation->second.type == "worksheet" &&
                archive.contains(relation->second.target)) {
                entry.path = relation->second.target;
                book.sheetOfIndex.push_back(static_cast<int>(book.sheets.size()));
                book.sheets.push_back(std::move(entry));
            } else {
                book.sheetOfIndex.push_back(-1);
            }
        } else if (r.name() == "externalReference") {
            const auto relation = book.relations.find(r.attr("r:id", r.attr("id", "")));
            book.externalLinks.push_back(relation == book.relations.end() ? "" : relation->second.target);
        } else if (r.name() == "definedName") {
            BookInfo::Name name;
            name.name = r.attr("name", "");
            name.scope = r.intAttr("localSheetId", -1);
            name.hidden = r.boolAttr("hidden", false);
            name.comment = r.attr("comment", "");
            name.formula = r.readText();
            book.names.push_back(std::move(name));
        }
    }
    return book;
}

/// Position and column names of the Excel tables on the sheet.
void readTables(
    const zip::ZipReader& archive, const std::string& sheetPath, const std::string& sheetName, formula::TableSet& out) {
    for (const auto& [id, relation] : readRelations(archive, sheetPath)) {
        if (relation.type != "table" || !archive.contains(relation.target)) continue;
        const std::string xml = archive.read(relation.target);
        xml::Reader r(xml);
        formula::Table table;
        table.sheet = sheetName;
        bool valid = false;
        std::uint32_t position = 0;
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            if (r.name() == "table") {
                table.name = r.attr("displayName", r.attr("name", ""));
                table.headerRows = r.intAttr("headerRowCount", 1) > 0 ? 1 : 0;
                table.totalsRows = r.intAttr("totalsRowCount", 0) > 0 ? 1 : 0;
                if (const auto range = CellRange::tryParse(r.rawAttr("ref"))) {
                    table.range = *range;
                    valid = !table.name.empty();
                }
            } else if (r.name() == "tableColumn") {
                table.columns.emplace(text::lower(unescapeText(r.attr("name", ""))), position++);
            }
        }
        if (valid) out.add(std::move(table));
    }
}

/// All of styles.xml.
struct Styles {
    std::vector<std::uint32_t> xfs;  ///< xf in the file → style number in the workbook
    std::vector<DifferentialStyle> differentials;
    std::vector<std::uint32_t> palette;  ///< custom indexed colors
};

class StylesParser {
public:
    explicit StylesParser(const std::vector<std::uint32_t>& palette) : palette_(palette) {}

    Color color(xml::Reader& r) const {
        Color out;
        if (r.hasAttr("rgb")) {
            const std::string hex = r.attr("rgb", "");
            if (hex.size() == 6 || hex.size() == 8) {
                try {
                    out = Color(hex);
                    // Some producers write 00 for alpha; Excel shows the color as opaque anyway.
                    if ((out.value >> 24) == 0) out.value |= 0xFF000000u;
                } catch (const Exception&) {
                }
            }
        } else if (r.hasAttr("theme")) {
            out = Color::theme(r.intAttr("theme", 0));
        } else if (r.hasAttr("indexed")) {
            const int index = r.intAttr("indexed", 64);
            if (index >= 0 && static_cast<std::size_t>(index) < palette_.size())
                out = Color::argb(palette_[static_cast<std::size_t>(index)]);
            else if (index >= 0 && index < 64) out = Color::indexed(index);
        }
        out.tint = r.numberAttr("tint", 0);
        return out;
    }

    /// Called while positioned at Start(font|rPr).
    Font font(xml::Reader& r) const {
        Font f;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string_view name = r.name();
            if (name == "name" || name == "rFont") f.name = io::usableFontName(r.attr("val", f.name));
            else if (name == "sz") f.size = std::clamp(r.numberAttr("val", 11), 1.0, 409.0);
            else if (name == "b") f.bold = r.boolAttr("val", true);
            else if (name == "i") f.italic = r.boolAttr("val", true);
            else if (name == "strike") f.strikethrough = r.boolAttr("val", true);
            else if (name == "u") f.underline = fromName(kUnderlines, r.attr("val", "single"), Underline::Single);
            else if (name == "color") f.color = color(r);
            else if (name == "vertAlign") {
                f.superscript = r.attr("val", "") == "superscript";
                f.subscript = r.attr("val", "") == "subscript";
            }
        }
        return f;
    }

    Fill fill(xml::Reader& r, bool differential) const {
        Fill f;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const int inner = r.depth();
            if (r.name() == "patternFill") {
                f.type = fromName(kPatterns, r.attr("patternType", differential ? "solid" : "none"), FillType::None);
                while (r.nextChild(inner)) {
                    if (r.name() == "fgColor") f.startColor = color(r);
                    else if (r.name() == "bgColor") f.endColor = color(r);
                }
                if (differential && f.type == FillType::Solid && !f.endColor.isAuto()) f.startColor = f.endColor;
                if (f.type == FillType::Solid) f.endColor = Color();
            } else if (r.name() == "gradientFill") {
                f.type = r.attr("type", "linear") == "path" ? FillType::GradientPath : FillType::GradientLinear;
                f.rotation = r.numberAttr("degree", 0);
                bool first = true;
                while (r.nextChild(inner)) {
                    const int stop = r.depth();
                    while (r.nextChild(stop)) {
                        if (r.name() != "color") continue;
                        (first ? f.startColor : f.endColor) = color(r);
                        first = false;
                    }
                }
            }
        }
        return f;
    }

    Borders borders(xml::Reader& r) const {
        Borders b;
        b.diagonalUp = r.boolAttr("diagonalUp", false);
        b.diagonalDown = r.boolAttr("diagonalDown", false);
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string_view name = r.name();
            Border* side = name == "left" || name == "start" ? &b.left
                : name == "right" || name == "end"           ? &b.right
                : name == "top"                              ? &b.top
                : name == "bottom"                           ? &b.bottom
                : name == "diagonal"                         ? &b.diagonal
                                                             : nullptr;
            const int inner = r.depth();
            Border border;
            border.style = fromName(kBorderStyles, r.attr("style", "none"), BorderStyle::None);
            while (r.nextChild(inner)) {
                if (r.name() == "color") border.color = color(r);
            }
            if (side) *side = border;
        }
        return b;
    }

private:
    const std::vector<std::uint32_t>& palette_;
};

/// The palette has to be known before reading child elements such as "rgb" and "theme", but it comes last in
/// the file.
std::vector<std::uint32_t> readPalette(const std::string& xml) {
    std::vector<std::uint32_t> palette;
    const std::size_t at = xml.find("indexedColors");
    if (at == std::string::npos) return palette;
    xml::Reader r(xml);
    for (Event event = r.next(); event != Event::Eof; event = r.next()) {
        if (event != Event::Start || r.name() != "rgbColor") continue;
        try {
            palette.push_back(Color(r.attr("rgb", "FF000000")).value | 0xFF000000u);
        } catch (const Exception&) {
            palette.push_back(0xFF000000u);
        }
    }
    return palette;
}

Styles readStyles(const std::string& xml, Workbook& workbook, detail::Budget& budget) {
    Styles styles;
    styles.palette = readPalette(xml);
    const StylesParser parser(styles.palette);
    std::map<int, std::string> formats;
    std::vector<Font> fonts;
    std::vector<Fill> fills;
    std::vector<Borders> borders;
    const auto formatCode = [&](int id) -> std::string {
        if (const auto it = formats.find(id); it != formats.end()) return it->second;
        const char* builtin = NumberFormat::builtinCode(id);
        return builtin ? builtin : "General";
    };

    xml::Reader r(xml);
    bool first = true;
    while (true) {
        const Event event = r.next();
        if (event == Event::Eof) break;
        if (event != Event::Start) continue;
        const std::string_view name = r.name();
        const int depth = r.depth();
        if (name == "numFmts") {
            while (r.nextChild(depth))
                formats[r.intAttr("numFmtId", 0)] = io::usableFormat(r.attr("formatCode", "General"));
        } else if (name == "fonts") {
            while (r.nextChild(depth)) fonts.push_back(parser.font(r));
        } else if (name == "fills") {
            while (r.nextChild(depth)) fills.push_back(parser.fill(r, false));
        } else if (name == "borders") {
            while (r.nextChild(depth)) borders.push_back(parser.borders(r));
        } else if (name == "cellStyleXfs") {
            r.skip();
        } else if (name == "cellXfs") {
            while (r.nextChild(depth)) {
                budget.spend(sizeof(Style));  // millions of different styles can be derived from a few fonts and fills
                Style s;
                const auto pick = [](const auto& list, int index, auto& target) {
                    if (index >= 0 && static_cast<std::size_t>(index) < list.size())
                        target = list[static_cast<std::size_t>(index)];
                };
                pick(fonts, r.intAttr("fontId", 0), s.font);
                pick(fills, r.intAttr("fillId", 0), s.fill);
                pick(borders, r.intAttr("borderId", 0), s.borders);
                s.numberFormat = formatCode(r.intAttr("numFmtId", 0));
                s.quotePrefix = r.boolAttr("quotePrefix", false);
                const int inner = r.depth();
                while (r.nextChild(inner)) {
                    if (r.name() == "alignment") {
                        Alignment& a = s.alignment;
                        a.horizontal =
                            fromName(kHorizontal, r.attr("horizontal", "general"), HorizontalAlignment::General);
                        a.vertical = fromName(kVertical, r.attr("vertical", "bottom"), VerticalAlignment::Bottom);
                        const int rotation = r.intAttr("textRotation", 0);
                        a.textRotation = rotation == 255       ? 255
                            : rotation > 90 && rotation <= 180 ? 90 - rotation
                                                               : std::clamp(rotation, 0, 90);
                        a.wrapText = r.boolAttr("wrapText", false);
                        a.shrinkToFit = r.boolAttr("shrinkToFit", false);
                        a.indent = std::clamp(r.intAttr("indent", 0), 0, 250);
                        a.readingOrder = std::clamp(r.intAttr("readingOrder", 0), 0, 2);
                    } else if (r.name() == "protection") {
                        s.protection.locked = r.boolAttr("locked", true);
                        s.protection.hidden = r.boolAttr("hidden", false);
                    }
                }
                if (first) workbook.getDefaultStyle().apply(s);
                first = false;
                styles.xfs.push_back(workbook.addStyle(s));
            }
        } else if (name == "dxfs") {
            while (r.nextChild(depth)) {
                DifferentialStyle d;
                const int inner = r.depth();
                while (r.nextChild(inner)) {
                    if (r.name() == "font") {
                        const int fontDepth = r.depth();
                        while (r.nextChild(fontDepth)) {
                            if (r.name() == "b") d.bold = r.boolAttr("val", true);
                            else if (r.name() == "i") d.italic = r.boolAttr("val", true);
                            else if (r.name() == "strike") d.strikethrough = r.boolAttr("val", true);
                            else if (r.name() == "u")
                                d.underline = fromName(kUnderlines, r.attr("val", "single"), Underline::Single);
                            else if (r.name() == "color") d.fontColor = parser.color(r);
                        }
                    } else if (r.name() == "numFmt") {
                        d.numberFormat = io::usableFormat(r.attr("formatCode", "General"));
                    } else if (r.name() == "fill") {
                        d.fill = parser.fill(r, true);
                    } else if (r.name() == "border") {
                        d.borders = parser.borders(r);
                    }
                }
                styles.differentials.push_back(std::move(d));
            }
        }
    }
    return styles;
}

RichText readRichText(xml::Reader& r, const StylesParser& parser, std::string& plain, bool& formatted) {
    RichText rich;
    const int depth = r.depth();
    while (r.nextChild(depth)) {
        if (r.name() == "t") {
            const std::string s = unescapeText(r.readText());
            plain += s;
            rich.addText(s);
        } else if (r.name() == "r") {
            std::optional<Font> font;
            std::string s;
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                if (r.name() == "rPr") font = parser.font(r);
                else if (r.name() == "t") s += unescapeText(r.readText());
            }
            plain += s;
            if (font) {
                rich.addRun(s, *font);
                formatted = true;
            } else {
                rich.addText(s);
            }
        } else {
            r.skip();  // rPh: phonetic reading
        }
    }
    return rich;
}

/// Parts written back without being interpreted: a DTD or entity definition inside them must not be passed on
/// to another program that reads the file after us.
bool isPlainXml(std::string_view xml) {
    if (text::startsWith(xml, "\xEF\xBB\xBF")) xml.remove_prefix(3);
    if (xml.empty() || xml.front() != '<' || xml.find("<!D") != std::string_view::npos ||
        xml.find("<!E") != std::string_view::npos)
        return false;
    const std::string_view head = xml.substr(0, xml.find("?>"));
    const std::size_t encoding = head.find("encoding");
    return !text::startsWith(xml, "<?xml") || encoding == std::string_view::npos ||
        text::lower(head.substr(encoding, 20)).find("utf-8") != std::string::npos;
}

/// Parts of a "Strict" file that are written back go into an ordinary file, which has other namespaces and
/// percentages such as "50000" instead of "50%".
std::string toTransitional(std::string xml) {
    const std::string strict = kStrict;
    if (xml.find(strict) == std::string::npos) return xml;
    xml = text::replaceAll(std::move(xml), strict + "spreadsheetml/main", kMain);
    xml = text::replaceAll(std::move(xml), strict + "drawingml/main", kDrawingMain);
    xml = text::replaceAll(std::move(xml), strict + "officeDocument/relationships", kRelationships);
    std::string out;
    std::size_t done = 0;
    for (std::size_t end = xml.find("%\""); end != std::string::npos; end = xml.find("%\"", end + 2)) {
        const std::size_t start = xml.rfind('"', end) + 1;
        const auto percent = text::parseNumber(std::string_view(xml).substr(start, end - start));
        if (!percent || std::abs(*percent) > 1e6) continue;
        out.append(xml, done, start - done).append(std::to_string(std::lround(*percent * 1000)));
        done = end + 1;
    }
    return out.append(xml, done);
}

/// Pictures in the background of a theme are not kept, so what refers to them cannot be written back either.
bool refersToOtherParts(const std::string& xml) {
    return xml.find("r:embed=") != std::string::npos || xml.find("r:link=") != std::string::npos ||
        xml.find("r:id=") != std::string::npos;
}

void readTheme(const std::string& xml, Theme& theme) {
    if (isPlainXml(xml) && !refersToOtherParts(xml)) theme.xml = toTransitional(xml);
    xml::Reader r(xml);
    for (Event event = r.next(); event != Event::Eof; event = r.next()) {
        if (event != Event::Start || r.name() != "clrScheme") continue;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            static constexpr std::string_view kNames[] = {"lt1", "dk1", "lt2", "dk2", "accent1", "accent2", "accent3",
                "accent4", "accent5", "accent6", "hlink", "folHlink"};
            const auto it = std::find(std::begin(kNames), std::end(kNames), r.name());
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                const std::string hex = r.name() == "sysClr" ? r.attr("lastClr", "") : r.attr("val", "");
                if (it == std::end(kNames) || hex.size() != 6) continue;
                try {
                    theme.colors[static_cast<std::size_t>(it - std::begin(kNames))] = Color(hex).value;
                } catch (const Exception&) {
                }
            }
        }
        return;
    }
}

void readProperties(const zip::ZipReader& archive, DocumentProperties& p) {
    for (const auto& [id, relation] : readRelations(archive, "")) {
        if (!archive.contains(relation.target)) continue;
        if (relation.type != "core-properties" && relation.type != "extended-properties" &&
            relation.type != "custom-properties")
            continue;
        const std::string xml = archive.read(relation.target);
        xml::Reader r(xml);
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            const std::string name(r.name());
            if (relation.type == "custom-properties") {
                if (name != "property") continue;
                const std::string key = r.attr("name", "");
                const int depth = r.depth();
                while (r.nextChild(depth)) {
                    const std::string type(r.name());
                    const std::string value = r.readText();
                    if (type == "bool") p.custom[key] = value == "true" || value == "1";
                    else if (type == "filetime" || type == "date")
                        p.custom[key] = DateProperty{Date::fromIso8601(value).value_or(0)};
                    else if (const auto n = text::parseNumber(value); n && type != "lpwstr") p.custom[key] = *n;
                    else p.custom[key] = value;
                }
                continue;
            }
            if (name == "title") p.title = r.readText();
            else if (name == "subject") p.subject = r.readText();
            else if (name == "creator") p.creator = r.readText();
            else if (name == "keywords") p.keywords = r.readText();
            else if (name == "description") p.description = r.readText();
            else if (name == "lastModifiedBy") p.lastModifiedBy = r.readText();
            else if (name == "category") p.category = r.readText();
            else if (name == "created") p.created = Date::fromIso8601(r.readText()).value_or(p.created);
            else if (name == "modified") p.modified = Date::fromIso8601(r.readText()).value_or(p.modified);
            else if (name == "Manager") p.manager = r.readText();
            else if (name == "Company") p.company = r.readText();
        }
    }
}

// --- Sheet ----------------------------------------------------------------------------

class SheetParser {
public:
    using WantsCell = std::function<bool(std::uint32_t, std::uint32_t)>;

    SheetParser(const zip::ZipReader& archive, detail::Budget& budget, Worksheet& sheet, const Styles& styles,
        const std::vector<CellValue>& strings, const formula::TableSet& tables, bool dataOnly, WantsCell wantsCell)
        : archive_(archive),
          budget_(budget),
          sheet_(sheet),
          styles_(styles),
          parser_(styles.palette),
          strings_(strings),
          tables_(tables),
          dataOnly_(dataOnly),
          wantsCell_(std::move(wantsCell)) {}

    void parse(const std::string& path) {
        relations_ = readRelations(archive_, path);
        const std::string xml = archive_.read(path);
        xml::Reader r(xml);
        while (true) {
            const Event event = r.next();
            if (event == Event::Eof) break;
            if (event != Event::Start) continue;
            const std::string_view name = r.name();
            if (name == "sheetData") rows(r);
            else if (name == "worksheet") continue;
            else if (dataOnly_ && name != "mergeCells") r.skip();
            else if (name == "sheetPr") properties(r);
            else if (name == "sheetViews") views(r);
            else if (name == "sheetFormatPr") {
                if (r.hasAttr("defaultColWidth"))
                    sheet_.defaultColumnWidth = std::min(r.numberAttr("defaultColWidth", -1), io::kMaxColumnCharacters);
                if (r.boolAttr("customHeight", false))
                    sheet_.defaultRowHeight = std::min(r.numberAttr("defaultRowHeight", -1), io::kMaxRowPoints);
            } else if (name == "cols") columns(r);
            else if (name == "sheetProtection") protection(r);
            else if (name == "protectedRanges") protectedRanges(r);
            else if (name == "autoFilter") autoFilter(r);
            else if (name == "mergeCells") merges(r);
            else if (name == "conditionalFormatting") conditionalFormatting(r);
            else if (name == "dataValidations") validations(r);
            else if (name == "hyperlinks") hyperlinks(r);
            else if (name == "printOptions") {
                PageSetup& p = sheet_.getPageSetup();
                p.horizontalCentered = r.boolAttr("horizontalCentered", false);
                p.verticalCentered = r.boolAttr("verticalCentered", false);
                p.printGridlines = r.boolAttr("gridLines", false);
                p.printHeadings = r.boolAttr("headings", false);
            } else if (name == "pageMargins") {
                PageMargins& m = sheet_.getPageMargins();
                m.left = r.numberAttr("left", m.left);
                m.right = r.numberAttr("right", m.right);
                m.top = r.numberAttr("top", m.top);
                m.bottom = r.numberAttr("bottom", m.bottom);
                m.header = r.numberAttr("header", m.header);
                m.footer = r.numberAttr("footer", m.footer);
            } else if (name == "pageSetup") {
                PageSetup& p = sheet_.getPageSetup();
                p.paperSize = r.intAttr("paperSize", 0);
                p.scale = r.intAttr("scale", 100);
                if (p.scale < 10 || p.scale > 400) p.scale = 100;  // the range Excel accepts
                p.fitToWidth = r.intAttr("fitToWidth", 1);
                p.fitToHeight = r.intAttr("fitToHeight", 1);
                p.orientation = fromName(kOrientations, r.attr("orientation", "default"), Orientation::Default);
                if (r.boolAttr("useFirstPageNumber", false)) p.firstPageNumber = r.intAttr("firstPageNumber", 1);
            } else if (name == "headerFooter") headerFooter(r);
            else if (name == "rowBreaks" || name == "colBreaks") {
                auto& breaks = name == "rowBreaks" ? sheet_.rowBreaks : sheet_.columnBreaks;
                const int depth = r.depth();
                while (r.nextChild(depth)) {
                    const int id = r.intAttr("id", 0);
                    if (id > 0) breaks.push_back(static_cast<std::uint32_t>(id));
                }
            } else if (name == "drawing") {
                if (const Relationship* relation = related(r.attr("r:id", r.attr("id", ""))))
                    drawings(relation->target);
            } else {
                r.skip();
            }
        }
        if (!dataOnly_) {
            for (const auto& [id, relation] : relations_) {
                if (relation.type == "comments" && archive_.contains(relation.target)) comments(relation.target);
            }
            for (const auto& [id, relation] : relations_) {
                if (relation.type == "vmlDrawing" && archive_.contains(relation.target)) commentBoxes(relation.target);
            }
        }
    }

private:
    const Relationship* related(const std::string& id) const {
        const auto it = relations_.find(id);
        return it == relations_.end() ? nullptr : &it->second;
    }

    std::uint32_t styleOf(int index) const {
        return !dataOnly_ && index > 0 && static_cast<std::size_t>(index) < styles_.xfs.size()
            ? styles_.xfs[static_cast<std::size_t>(index)]
            : 0;
    }

    static std::vector<CellRange> rangesOf(const std::string& text) {
        try {
            return parseRangeList(text);
        } catch (const Exception&) {
            return {};
        }
    }

    // --- Cells ------

    void rows(xml::Reader& r) {
        const int depth = r.depth();
        std::uint32_t row = 0;
        while (r.nextChild(depth)) {
            if (r.name() != "row") {
                r.skip();
                continue;
            }
            const int given = r.intAttr("r", static_cast<int>(row) + 1);
            if (given < 1 || given > static_cast<int>(kMaxRow))
                throw ReaderException("Row number out of range in sheet '" + sheet_.getTitle() + "'");
            row = static_cast<std::uint32_t>(given);
            if (!dataOnly_) rowDimension(r, row);
            std::uint32_t column = 0;
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                if (r.name() != "c") {
                    r.skip();
                    continue;
                }
                CellAddress at{column + 1, row};
                if (const auto parsed = CellAddress::tryParse(r.rawAttr("r"))) at = *parsed;
                if (at.column > kMaxColumn)
                    throw ReaderException("Column out of range in sheet '" + sheet_.getTitle() + "'");
                column = at.column;
                cell(r, at);
            }
        }
        io::setArrays(sheet_, std::move(arrays_));
    }

    void rowDimension(xml::Reader& r, std::uint32_t row) {
        const bool customHeight = r.boolAttr("customHeight", false);
        const bool hidden = r.boolAttr("hidden", false);
        const int level = r.intAttr("outlineLevel", 0);
        const bool collapsed = r.boolAttr("collapsed", false);
        const std::uint32_t style = r.boolAttr("customFormat", false) ? styleOf(r.intAttr("s", 0)) : 0;
        if (!customHeight && r.hasAttr("ht")) automaticHeights_[row] = std::clamp(r.numberAttr("ht", 15), 0.0, 409.5);
        if (!customHeight && !hidden && level == 0 && !collapsed && style == 0) return;
        RowDimension& d = sheet_.getRowDimension(row);
        if (customHeight) d.height = std::min(r.numberAttr("ht", -1), io::kMaxRowPoints);
        d.visible = !hidden;
        d.outlineLevel = std::clamp(level, 0, 7);
        d.collapsed = collapsed;
        d.styleIndex = style;
    }

    void cell(xml::Reader& r, CellAddress at) {
        const int style = r.intAttr("s", 0);
        const std::string type(r.rawAttr("t"));
        if (!wantsCell_(at.column, at.row)) {
            r.skip();
            return;
        }
        std::string value, formula;
        bool hasValue = false, hasFormula = false, array = false;
        std::optional<CellRange> arrayRange;
        CellValue inlined;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (r.name() == "v") {
                value = r.readText();
                hasValue = true;
            } else if (r.name() == "f") {
                const std::string kind(r.rawAttr("t"));
                const int shared = r.intAttr("si", -1);
                const std::string ref(r.rawAttr("ref"));
                formula = formula::stripFunctionPrefixes(unescapeText(r.readText()));
                hasFormula = true;
                if (kind == "shared" && shared >= 0) {
                    if (!formula.empty()) {
                        shared_[shared] = {formula, at};
                    } else if (const auto it = shared_.find(shared); it != shared_.end()) {
                        const auto& [text, origin] = it->second;
                        budget_.spend(
                            text.size() * 4);  // a cell of 35 bytes makes us copy and parse the whole of a long formula
                        formula = formula::shiftReferences(text, static_cast<std::int64_t>(at.column) - origin.column,
                            static_cast<std::int64_t>(at.row) - origin.row);
                    }
                } else if (kind == "array") {
                    array = true;
                    arrayRange = CellRange::tryParse(ref);
                }
                if (formula.empty()) hasFormula = false;  // a data table, for instance: only its result is kept
            } else if (r.name() == "is") {
                std::string plain;
                bool formatted = false;
                RichText rich = readRichText(r, parser_, plain, formatted);
                inlined = formatted && !dataOnly_ ? CellValue(std::move(rich)) : CellValue(std::move(plain));
                hasValue = true;
            } else {
                r.skip();
            }
        }
        if (hasFormula) formula = formula::resolveTables(formula, tables_, sheet_.getTitle(), at);
        const std::uint32_t styleIndex = styleOf(style);
        if (!hasValue && !hasFormula && (dataOnly_ || style == 0)) return;

        Cell& target = sheet_.getCell(at);
        target.setStyleIndex(styleIndex);
        CellValue result;
        if (type == "s") {
            const auto index = text::parseInteger(text::trim(value));
            if (index && *index >= 0 && static_cast<std::size_t>(*index) < strings_.size())
                result = strings_[static_cast<std::size_t>(*index)];
        } else if (type == "inlineStr") {
            result = std::move(inlined);
        } else if (type == "str") {
            result = unescapeText(value);
        } else if (type == "b") {
            result = text::trim(value) == "1" || text::trim(value) == "true";
        } else if (type == "e") {
            const auto code = parseErrorText(text::trim(value));
            result = code ? CellValue(*code) : CellValue(ErrorCode::NA);
        } else if (type == "d") {
            const auto serial = Date::parse(value, false, sheet_.getWorkbook().isDate1904());
            result = serial ? CellValue(*serial) : CellValue(value);
        } else if (hasValue) {
            const auto number = text::parseNumber(text::trim(value));
            if (number) result = *number;
            else if (!value.empty()) result = value;
        }
        if (!hasFormula) {
            target.setValueExplicit(result, result.type());
            return;
        }
        Formula f(std::move(formula));
        switch (result.type()) {
            case DataType::Number: f.cached = result.number(); break;
            case DataType::Boolean: f.cached = result.boolean(); break;
            case DataType::Error: f.cached = result.error(); break;
            case DataType::String:
            case DataType::RichText: f.cached = result.toString(); break;
            default: break;
        }
        if (array) {
            f.arrayRange = arrayRange && arrayRange->first == at ? *arrayRange : CellRange(at, at);
            arrays_.push_back(*f.arrayRange);
        }
        target.setValueExplicit(CellValue(std::move(f)), DataType::Formula);
    }

    // --- Sheet settings ---

    void properties(xml::Reader& r) {
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (r.name() == "tabColor") sheet_.tabColor = parser_.color(r);
            else if (r.name() == "outlinePr") {
                sheet_.summaryBelow = r.boolAttr("summaryBelow", true);
                sheet_.summaryRight = r.boolAttr("summaryRight", true);
            } else if (r.name() == "pageSetUpPr") {
                sheet_.getPageSetup().fitToPage = r.boolAttr("fitToPage", false);
            }
        }
    }

    void views(xml::Reader& r) {
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            sheet_.showGridlines = r.boolAttr("showGridLines", true);
            sheet_.showHeadings = r.boolAttr("showRowColHeaders", true);
            sheet_.showZeros = r.boolAttr("showZeros", true);
            sheet_.rightToLeft = r.boolAttr("rightToLeft", false);
            sheet_.zoomScale = std::clamp(r.intAttr("zoomScale", 100), 10, 400);
            sheet_.viewMode = fromName(kViewModes, r.attr("view", "normal"), SheetViewMode::Normal);
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                if (r.name() == "pane") {
                    const std::string state = r.attr("state", "split");
                    const double x = r.numberAttr("xSplit", 0), y = r.numberAttr("ySplit", 0);
                    if ((state == "frozen" || state == "frozenSplit") && x < kMaxColumn && y < kMaxRow &&
                        (x > 0 || y > 0))
                        sheet_.freezePane(
                            CellAddress{static_cast<std::uint32_t>(x) + 1, static_cast<std::uint32_t>(y) + 1}
                                .toString());
                } else if (r.name() == "selection") {
                    const auto ranges = rangesOf(r.attr("sqref", "A1"));
                    if (!ranges.empty()) sheet_.selection = ranges.front();
                }
            }
        }
    }

    void columns(xml::Reader& r) {
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const int first = r.intAttr("min", 1);
            int last = r.intAttr("max", first);
            if (first < 1 || first > static_cast<int>(kMaxColumn) || last < first) continue;
            last = std::min(last, static_cast<int>(kMaxColumn));
            budget_.spend(static_cast<std::uint64_t>(last - first + 1) * kColumnCost);
            detail::checkInterrupt();
            ColumnDimension d;
            if (r.boolAttr("customWidth", false) || r.boolAttr("bestFit", false))
                d.width = std::min(r.numberAttr("width", -1), io::kMaxColumnCharacters);
            d.visible = !r.boolAttr("hidden", false);
            d.outlineLevel = std::clamp(r.intAttr("outlineLevel", 0), 0, 7);
            d.collapsed = r.boolAttr("collapsed", false);
            d.styleIndex = styleOf(r.intAttr("style", 0));
            for (int c = first; c <= last; ++c) sheet_.getColumnDimension(static_cast<std::uint32_t>(c)) = d;
        }
    }

    void protection(xml::Reader& r) {
        SheetProtection& p = sheet_.getProtection();
        p.enabled = r.boolAttr("sheet", false);
        p.passwordHash = text::asciiUpper(r.attr("password", ""));
        p.algorithmName = r.attr("algorithmName", "");
        p.hashValue = r.attr("hashValue", "");
        p.saltValue = r.attr("saltValue", "");
        p.spinCount = r.intAttr("spinCount", 0);
        p.protectObjects = r.boolAttr("objects", false);
        p.protectScenarios = r.boolAttr("scenarios", false);
        for (const ProtectionFlag& flag : kProtectionFlags)
            p.*flag.allow = !r.boolAttr(flag.name, flag.lockedByDefault);
    }

    void protectedRanges(xml::Reader& r) {
        const int depth = r.depth();
        while (r.nextChild(depth))
            sheet_.protectedRanges.push_back(
                {r.attr("name", ""), rangesOf(r.attr("sqref", "")), r.attr("password", "")});
    }

    void autoFilter(xml::Reader& r) {
        const auto range = CellRange::tryParse(r.attr("ref", ""));
        if (!range) return r.skip();
        AutoFilter& filter = sheet_.setAutoFilter(range->toString());
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (r.name() != "filterColumn") {
                r.skip();
                continue;
            }
            const std::uint32_t column =
                range->first.column + static_cast<std::uint32_t>(std::max(0, r.intAttr("colId", 0)));
            AutoFilter::Column rule;
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                const int items = r.depth();
                if (r.name() == "filters") {
                    rule.includeBlank = r.boolAttr("blank", false);
                    while (r.nextChild(items)) {
                        if (r.name() == "filter") {
                            rule.values.push_back(r.attr("val", ""));
                        } else if (r.name() == "dateGroupItem") {
                            const std::string grouping = r.attr("dateTimeGrouping", "day");
                            AutoFilter::DateGroup group;
                            group.year = r.intAttr("year", 1900);
                            for (const auto& [name, field] : {std::pair("month", &group.month),
                                     std::pair("day", &group.day), std::pair("hour", &group.hour),
                                     std::pair("minute", &group.minute), std::pair("second", &group.second)}) {
                                if (grouping == "year") break;
                                *field = r.intAttr(name, -1);
                                if (grouping == name) break;
                            }
                            rule.dateGroups.push_back(group);
                        }
                    }
                } else if (r.name() == "dynamicFilter") {
                    rule.dynamic = r.attr("type", "");
                    r.skip();
                } else if (r.name() == "top10") {
                    rule.top = AutoFilter::Top{
                        r.numberAttr("val", 10), r.boolAttr("percent", false), !r.boolAttr("top", true)};
                    r.skip();
                } else if (r.name() == "customFilters") {
                    rule.matchAll = r.boolAttr("and", false);
                    while (r.nextChild(items))
                        rule.conditions.push_back(
                            {fromName(kOperators, r.attr("operator", "equal"), DataValidation::Operator::Equal),
                                r.attr("val", "")});
                } else {
                    r.skip();
                }
            }
            filter.columns[column] = std::move(rule);
        }
    }

    void merges(xml::Reader& r) {
        std::vector<CellRange> ranges;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (const auto range = CellRange::tryParse(r.attr("ref", ""))) ranges.push_back(*range);
        }
        io::setMerges(sheet_, std::move(ranges));
    }

    void conditionalFormatting(xml::Reader& r) {
        ConditionalFormat format;
        format.ranges = rangesOf(r.attr("sqref", ""));
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string typeName = r.attr("type", "");
            if (r.name() != "cfRule" ||
                std::find(std::begin(kRuleTypes), std::end(kRuleTypes), typeName) == std::end(kRuleTypes)) {
                r.skip();
                continue;
            }
            ConditionalRule rule;
            rule.type = fromName(kRuleTypes, typeName, ConditionalRule::Type::Expression);
            rule.op = fromName(kOperators, r.attr("operator", "equal"), DataValidation::Operator::Equal);
            rule.priority = r.intAttr("priority", 0);
            rule.stopIfTrue = r.boolAttr("stopIfTrue", false);
            rule.text = r.attr("text", "");
            rule.rank = r.intAttr("rank", 10);
            rule.percent = r.boolAttr("percent", false);
            rule.bottom = r.boolAttr("bottom", false);
            rule.aboveAverage = r.boolAttr("aboveAverage", true);
            rule.equalAverage = r.boolAttr("equalAverage", false);
            budget_.spend(sizeof(ConditionalRule));
            const int dxf = r.intAttr("dxfId", -1);
            if (dxf >= 0 && static_cast<std::size_t>(dxf) < styles_.differentials.size())
                rule.style = styles_.differentials[static_cast<std::size_t>(dxf)];
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                if (r.name() == "formula") {
                    rule.formulas.push_back(formula::stripFunctionPrefixes(r.readText()));
                } else if (r.name() == "colorScale" || r.name() == "dataBar" || r.name() == "iconSet") {
                    if (r.name() == "iconSet") {
                        rule.iconSet = r.attr("iconSet", "3TrafficLights1");
                        rule.reverseIcons = r.boolAttr("reverse", false);
                    }
                    rule.showValue = r.boolAttr("showValue", true);
                    const int items = r.depth();
                    while (r.nextChild(items)) {
                        if (r.name() == "cfvo") rule.thresholds.push_back({r.attr("type", "min"), r.attr("val", "")});
                        else if (r.name() == "color") rule.colors.push_back(parser_.color(r));
                    }
                } else {
                    r.skip();
                }
            }
            format.rules.push_back(std::move(rule));
        }
        if (!format.ranges.empty() && !format.rules.empty())
            sheet_.getConditionalFormats().push_back(std::move(format));
    }

    void validations(xml::Reader& r) {
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            DataValidation v;
            v.type = fromName(kValidationTypes, r.attr("type", "none"), DataValidation::Type::None);
            v.op = fromName(kOperators, r.attr("operator", "between"), DataValidation::Operator::Between);
            v.errorStyle = fromName(kErrorStyles, r.attr("errorStyle", "stop"), DataValidation::ErrorStyle::Stop);
            v.allowBlank = r.boolAttr("allowBlank", false);
            v.showDropDown = !r.boolAttr("showDropDown", false);
            v.showInputMessage = r.boolAttr("showInputMessage", false);
            v.showErrorMessage = r.boolAttr("showErrorMessage", false);
            v.errorTitle = unescapeText(r.attr("errorTitle", ""));
            v.error = unescapeText(r.attr("error", ""));
            v.promptTitle = unescapeText(r.attr("promptTitle", ""));
            v.prompt = unescapeText(r.attr("prompt", ""));
            const auto ranges = rangesOf(r.attr("sqref", ""));
            const int inner = r.depth();
            while (r.nextChild(inner)) {
                if (r.name() == "formula1") v.formula1 = formula::stripFunctionPrefixes(r.readText());
                else if (r.name() == "formula2") v.formula2 = formula::stripFunctionPrefixes(r.readText());
                else r.skip();
            }
            if (!ranges.empty()) sheet_.getDataValidations().emplace_back(ranges, std::move(v));
        }
    }

    void hyperlinks(xml::Reader& r) {
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const auto range = CellRange::tryParse(r.attr("ref", ""));
            Hyperlink link;
            link.tooltip = unescapeText(r.attr("tooltip", ""));
            const std::string location = r.attr("location", "");
            const Relationship* relation = related(r.attr("r:id", ""));
            if (relation) link.url = relation->target + (location.empty() ? "" : "#" + location);
            else if (!location.empty()) link.url = "sheet://" + location;
            if (!range || link.url.empty()) continue;
            budget_.spend(link.url.size());
            sheet_.setHyperlink(range->first.toString(), std::move(link));
        }
    }

    void headerFooter(xml::Reader& r) {
        HeaderFooter& h = sheet_.getHeaderFooter();
        h.differentOddEven = r.boolAttr("differentOddEven", false);
        h.differentFirst = r.boolAttr("differentFirst", false);
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string name(r.name());
            std::string value = unescapeText(r.readText());
            if (name == "oddHeader") h.oddHeader = std::move(value);
            else if (name == "oddFooter") h.oddFooter = std::move(value);
            else if (name == "evenHeader") h.evenHeader = std::move(value);
            else if (name == "evenFooter") h.evenFooter = std::move(value);
            else if (name == "firstHeader") h.firstHeader = std::move(value);
            else if (name == "firstFooter") h.firstFooter = std::move(value);
        }
    }

    // --- Pictures, charts and comments ---

    io::GridPoint anchorPoint(xml::Reader& r) const {
        io::GridPoint p;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string name(r.name());
            const auto value = static_cast<double>(text::parseInteger(text::trim(r.readText())).value_or(0));
            const double pixels = std::clamp(value / 9525, -30000.0, 30000.0);
            if (name == "col") p.column = static_cast<std::uint32_t>(std::clamp(value, 0.0, kMaxColumn - 1.0)) + 1;
            else if (name == "row") p.row = static_cast<std::uint32_t>(std::clamp(value, 0.0, kMaxRow - 1.0)) + 1;
            else if (name == "colOff") p.x = static_cast<int>(std::lround(pixels));
            else if (name == "rowOff") p.y = static_cast<int>(std::lround(pixels));
        }
        return p;
    }

    void drawings(const std::string& path) {
        if (!archive_.contains(path)) return;
        const auto relations = readRelations(archive_, path);
        const io::Grid grid(sheet_, &automaticHeights_);
        const std::string xml = archive_.read(path);
        xml::Reader r(xml);
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            const std::string kind(r.name());
            if (kind != "twoCellAnchor" && kind != "oneCellAnchor" && kind != "absoluteAnchor") continue;
            io::GridPoint from, to;
            double cx = 0, cy = 0;
            int rotation = 0;
            std::string name, description, image, chart;
            const int depth = r.depth();
            while (true) {
                event = r.next();
                if (event == Event::Eof || (event == Event::End && r.depth() < depth)) break;
                if (event != Event::Start) continue;
                if (r.name() == "from") from = anchorPoint(r);
                else if (r.name() == "to") to = anchorPoint(r);
                else if (r.name() == "ext" && r.hasAttr("cx")) {
                    if (cx <= 0) cx = r.numberAttr("cx", 0);
                    if (cy <= 0) cy = r.numberAttr("cy", 0);
                } else if (r.name() == "xfrm") rotation = r.intAttr("rot", 0) / 60000;
                else if (r.name() == "cNvPr") {
                    name = r.attr("name", "");
                    description = r.attr("descr", "");
                } else if (r.name() == "blip") image = r.attr("r:embed", r.attr("embed", ""));
                else if (r.name() == "chart") chart = r.attr("r:id", r.attr("id", ""));
            }
            const auto relation = relations.find(image.empty() ? chart : image);
            if (relation == relations.end() || !archive_.contains(relation->second.target)) continue;
            if (!chart.empty()) {
                Chart c;
                if (!io::readChart(archive_.read(relation->second.target), c)) continue;
                c.name = name;
                c.topLeft = {from.column, from.row};
                c.bottomRight = kind == "twoCellAnchor" ? CellAddress{to.column, to.row}
                                                        : CellAddress{from.column + 8, from.row + 15};
                sheet_.getCharts().push_back(std::move(c));
                continue;
            }
            Drawing d;
            d.data = archive_.read(relation->second.target);
            const std::string& target = relation->second.target;
            d.extension = io::imageExtension(d.data, target);
            if (d.extension == "jpg") d.extension = "jpeg";
            d.name = name;
            d.description = description;
            d.rotation = rotation;
            d.anchor = {from.column, from.row};
            d.offsetX = from.x;
            d.offsetY = from.y;
            if (kind == "twoCellAnchor") grid.distance(from, to, d.width, d.height);
            if (d.width <= 0 || d.height <= 0) {
                d.width = static_cast<int>(std::lround(std::clamp(cx / 9525, 0.0, 30000.0)));
                d.height = static_cast<int>(std::lround(std::clamp(cy / 9525, 0.0, 30000.0)));
            }
            sheet_.getDrawings().push_back(std::move(d));
        }
    }

    void comments(const std::string& path) {
        const std::string xml = archive_.read(path);
        xml::Reader r(xml);
        std::vector<std::string> authors;
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            if (r.name() == "author") {
                authors.push_back(r.readText());
            } else if (r.name() == "comment") {
                const auto at = CellAddress::tryParse(r.attr("ref", ""));
                const auto author = static_cast<std::size_t>(std::max(0, r.intAttr("authorId", 0)));
                Comment comment;
                if (author < authors.size()) comment.author = authors[author];
                budget_.spend(sizeof(Comment) + comment.author.size());
                const int depth = r.depth();
                while (r.nextChild(depth)) {
                    if (r.name() != "text") {
                        r.skip();
                        continue;
                    }
                    std::string plain;
                    bool formatted = false;
                    comment.text = readRichText(r, parser_, plain, formatted);
                }
                if (at) sheet_.getComments()[*at] = std::move(comment);
            }
        }
    }

    /// Size, color and visibility of the comment boxes, which are kept in a drawing in the old VML format.
    void commentBoxes(const std::string& path) {
        if (sheet_.getComments().empty()) return;
        const std::string xml = archive_.read(path);
        try {
            xml::Reader r(xml);
            for (Event event = r.next(); event != Event::Eof; event = r.next()) {
                if (event != Event::Start || r.name() != "shape") continue;
                const std::string style = r.attr("style", ""), fill = r.attr("fillcolor", "");
                std::int64_t row = -1, column = -1;
                const int depth = r.depth();
                while (true) {
                    event = r.next();
                    if (event == Event::Eof || (event == Event::End && r.depth() < depth)) break;
                    if (event != Event::Start) continue;
                    if (r.name() == "Row") row = text::parseInteger(text::trim(r.readText())).value_or(-1);
                    else if (r.name() == "Column") column = text::parseInteger(text::trim(r.readText())).value_or(-1);
                }
                if (row < 0 || row >= kMaxRow || column < 0 || column >= kMaxColumn) continue;
                const auto found = sheet_.getComments().find(
                    CellAddress{static_cast<std::uint32_t>(column) + 1, static_cast<std::uint32_t>(row) + 1});
                if (found != sheet_.getComments().end()) commentBox(found->second, style, fill);
            }
        } catch (const ReaderException&) {
            // Excel's VML is not always well-formed XML; the remaining boxes keep the default size.
        }
    }

    static void commentBox(Comment& comment, const std::string& style, const std::string& fill) {
        for (std::string_view part : text::split(style, ';')) {
            const std::size_t colon = part.find(':');
            if (colon == std::string_view::npos) continue;
            const std::string_view name = text::trim(part.substr(0, colon)), value = text::trim(part.substr(colon + 1));
            if (name == "visibility") {
                comment.visible = value == "visible";
            } else if ((name == "width" || name == "height") && value.size() > 2) {
                const std::string_view unit = value.substr(value.size() - 2);
                const auto size = text::parseNumber(text::trim(value.substr(0, value.size() - 2)));
                if (!size || (unit != "pt" && unit != "px")) continue;
                const double pixels = std::clamp(unit == "pt" ? *size / 0.75 : *size, 1.0, 30000.0);
                (name == "width" ? comment.width : comment.height) = static_cast<int>(std::lround(pixels));
            }
        }
        // "#ffffe1", also followed by the number of a system color: "#ffffe1 [80]"
        if (fill.size() >= 7 && fill[0] == '#' && fill.find_first_not_of("0123456789abcdefABCDEF", 1) >= 7)
            comment.fillColor = Color(std::string_view(fill).substr(1, 6));
    }

    static constexpr std::uint64_t kColumnCost = 128;  ///< approximate size of a column record in memory

    const zip::ZipReader& archive_;
    detail::Budget& budget_;
    Worksheet& sheet_;
    io::RowHeights automaticHeights_;
    std::vector<CellRange>
        arrays_;  ///< recorded after the cells have been filled; writing inside the area is forbidden afterwards
    const Styles& styles_;
    StylesParser parser_;
    const std::vector<CellValue>& strings_;
    const formula::TableSet& tables_;
    bool dataOnly_;
    WantsCell wantsCell_;
    std::map<std::string, Relationship> relations_;
    std::unordered_map<int, std::pair<std::string, CellAddress>> shared_;
};

/// Applies built-in names such as _xlnm.Print_Area to the sheet settings and the others to the workbook.
void applyNames(
    const BookInfo& book, const std::vector<Worksheet*>& loaded, const formula::TableSet& tables, Workbook& workbook) {
    for (const BookInfo::Name& name : book.names) {
        Worksheet* scope = nullptr;
        if (name.scope >= 0) {
            if (static_cast<std::size_t>(name.scope) >= book.sheetOfIndex.size()) continue;
            const int index = book.sheetOfIndex[static_cast<std::size_t>(name.scope)];
            scope = index < 0 ? nullptr : loaded[static_cast<std::size_t>(index)];
            if (!scope) continue;
        }
        const bool builtin = text::startsWith(name.name, "_xlnm.");
        if (builtin && scope) {
            io::applyBuiltinName(name.name.substr(6), name.formula, *scope);
            continue;
        }
        if (builtin) continue;
        try {
            const std::string formula =
                formula::resolveTables(formula::stripFunctionPrefixes(name.formula), tables, "", std::nullopt);
            workbook.addDefinedName({name.name, formula, scope, name.hidden, name.comment});
        } catch (const Exception&) {
            // Invalid names, such as Excel's own internal ones, are skipped.
        }
    }
}

}  // namespace

std::vector<std::string> XlsxReader::listWorksheetNamesFromMemory(std::string_view data) {
    io::rejectEncrypted(data);
    detail::Budget budget(maxExpandedSize_);
    const zip::ZipReader archive(data, &budget);
    std::vector<std::string> names;
    for (const SheetEntry& entry : readBook(archive).sheets) names.push_back(entry.name);
    return names;
}

std::unique_ptr<Workbook> XlsxReader::loadFromMemory(std::string_view data) {
    io::rejectEncrypted(data);
    detail::Budget budget(maxExpandedSize_);
    const zip::ZipReader archive(data, &budget);
    const BookInfo book = readBook(archive);
    if (book.sheets.empty()) throw ReaderException("Workbook contains no worksheets");

    auto workbook = std::make_unique<Workbook>();
    workbook->setDate1904(book.date1904);
    workbook->getSecurity() = book.security;
    const auto partOf = [&](std::string_view type) -> std::string {
        for (const auto& [id, relation] : book.relations) {
            if (relation.type == type && archive.contains(relation.target)) return relation.target;
        }
        return "";
    };
    if (!readDataOnly_) {
        if (const std::string path = partOf("theme"); !path.empty()) readTheme(archive.read(path), workbook->theme);
        readProperties(archive, workbook->getProperties());
    }
    Styles styles;
    if (const std::string path = partOf("styles"); !path.empty())
        styles = readStyles(archive.read(path), *workbook, budget);

    std::vector<CellValue> strings;
    if (const std::string path = partOf("sharedStrings"); !path.empty()) {
        const std::string xml = archive.read(path);
        const StylesParser parser(styles.palette);
        xml::Reader r(xml);
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start || r.name() != "si") continue;
            std::string plain;
            bool formatted = false;
            RichText rich = readRichText(r, parser, plain, formatted);
            strings.push_back(formatted && !readDataOnly_ ? CellValue(std::move(rich)) : CellValue(std::move(plain)));
        }
    }

    // Create all sheets first, because formulas can refer to each other's sheets.
    io::SheetSet sheets(*workbook, budget);
    std::vector<Worksheet*> loaded;
    for (const SheetEntry& entry : book.sheets)
        loaded.push_back(wantsSheet(entry.name) ? &sheets.add(entry.name) : nullptr);
    if (sheets.empty()) throw ReaderException("None of the requested sheets exist in the workbook");
    formula::TableSet tables;
    for (std::size_t i = 0; i < loaded.size(); ++i)
        readTables(archive, book.sheets[i].path, loaded[i] ? loaded[i]->getTitle() : book.sheets[i].name, tables);
    for (const std::string& path : book.externalLinks) {
        if (path.empty() || !archive.contains(path)) break;
        detail::ExternalLink link;
        link.xml = toTransitional(archive.read(path));
        const std::size_t slash = path.rfind('/');
        const std::string relations = path.substr(0, slash + 1) + "_rels/" + path.substr(slash + 1) + ".rels";
        if (archive.contains(relations)) link.relations = toTransitional(archive.read(relations));
        if (!isPlainXml(link.xml) || (!link.relations.empty() && !isPlainXml(link.relations))) break;
        detail::Access::externalLinks(*workbook).push_back(std::move(link));
    }
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        if (!loaded[i]) continue;
        const std::string& name = book.sheets[i].name;
        SheetParser(archive, budget, *loaded[i], styles, strings, tables, readDataOnly_,
            [&](std::uint32_t column, std::uint32_t row) { return wantsCell(column, row, name); })
            .parse(book.sheets[i].path);
    }
    applyNames(book, loaded, tables, *workbook);
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        if (loaded[i] && book.sheets[i].state != SheetState::Visible) io::setState(*loaded[i], book.sheets[i].state);
    }
    if (book.activeTab < book.sheetOfIndex.size() && book.sheetOfIndex[book.activeTab] >= 0) {
        if (Worksheet* active = loaded[static_cast<std::size_t>(book.sheetOfIndex[book.activeTab])])
            workbook->setActiveSheetIndex(workbook->getIndex(*active));
    }
    workbook->touch();
    return workbook;
}

}  // namespace sharpexcel
