// Writer for Excel 2007+ (.xlsx).
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

#include "core/access.hpp"
#include "formula/rewrite.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "io/ooxml.hpp"
#include "io/xlsx_chart.hpp"
#include "sharpexcel/datetime.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"
#include "util/zip.hpp"

namespace sharpexcel {

using namespace ooxml;

namespace {

constexpr long long kEmuPerPixel = 9525;

void writeColor(xml::Writer& w, std::string_view element, const Color& color) {
    w.open(element);
    switch (color.kind) {
        case Color::Kind::Auto: w.attr("auto", "1"); break;
        case Color::Kind::Argb: w.attr("rgb", text::hex(color.value, 8)); break;
        case Color::Kind::Theme: w.attr("theme", color.value); break;
        case Color::Kind::Indexed: w.attr("indexed", color.value); break;
    }
    if (color.tint != 0) w.attr("tint", color.tint);
    w.close();
}

/// XML fragments without duplicates; numbered in the order they were first added.
class XmlPool {
public:
    std::uint32_t add(std::string xml) {
        const auto [it, added] = index_.try_emplace(std::move(xml), static_cast<std::uint32_t>(items_.size()));
        if (added) items_.push_back(&it->first);
        return it->second;
    }
    std::size_t size() const noexcept { return items_.size(); }
    void write(xml::Writer& w, std::string_view element) const {
        w.open(element).attr("count", items_.size());
        for (const std::string* item : items_) w.raw(*item);
        w.close();
    }

private:
    std::unordered_map<std::string, std::uint32_t, detail::TextHash> index_;
    std::vector<const std::string*> items_;
};

// --- Styles -------------------------------------------------------------------------

/// Moves only the styles in use from the pool to styles.xml.
class StyleTable {
public:
    explicit StyleTable(const Workbook& workbook) : workbook_(workbook) {
        Fill gray;
        gray.type = FillType::Gray125;
        fillId(Fill());
        fillId(gray);  // Excel expects the first two fills to be these
        index(0);
    }

    std::uint32_t index(std::uint32_t pool) {
        const auto [it, added] = xfs_.try_emplace(pool, static_cast<std::uint32_t>(order_.size()));
        if (added) order_.push_back(pool);
        return it->second;
    }

    std::uint32_t differential(const DifferentialStyle& style) {
        xml::Writer w;
        differentialXml(w, style);
        return differentials_.add(w.take());
    }

    std::string xml() {
        struct Xf {
            const Style* style;
            std::uint32_t font, fill, border;
            int format;
        };
        std::vector<Xf> xfs;
        for (std::uint32_t pool : order_) {
            const Style& s = workbook_.getStyleByIndex(pool);
            xfs.push_back({&s, fontId(s.font), fillId(s.fill), borderId(s.borders), format(s.numberFormat)});
        }

        xml::Writer w;
        w.declaration();
        w.open("styleSheet").attr("xmlns", kMain);
        if (!formats_.empty()) {
            w.open("numFmts").attr("count", formats_.size());
            for (const auto& [id, code] : orderedFormats())
                w.open("numFmt").attr("numFmtId", id).attr("formatCode", code).close();
            w.close();
        }
        fonts_.write(w, "fonts");
        fills_.write(w, "fills");
        borders_.write(w, "borders");
        w.open("cellStyleXfs").attr("count", 1);
        w.open("xf").attr("numFmtId", 0).attr("fontId", 0).attr("fillId", 0).attr("borderId", 0).close();
        w.close();
        w.open("cellXfs").attr("count", xfs.size());
        for (const Xf& xf : xfs) {
            const Style& s = *xf.style;
            w.open("xf")
                .attr("numFmtId", xf.format)
                .attr("fontId", xf.font)
                .attr("fillId", xf.fill)
                .attr("borderId", xf.border)
                .attr("xfId", 0);
            if (s.quotePrefix) w.attr("quotePrefix", true);
            if (xf.format != 0) w.attr("applyNumberFormat", true);
            if (xf.font != 0) w.attr("applyFont", true);
            if (xf.fill != 0) w.attr("applyFill", true);
            if (xf.border != 0) w.attr("applyBorder", true);
            const bool aligned = s.alignment != Alignment();
            const bool protection = s.protection != Protection();
            if (aligned) w.attr("applyAlignment", true);
            if (protection) w.attr("applyProtection", true);
            if (aligned) alignment(w, s.alignment);
            if (protection)
                w.open("protection").attr("locked", s.protection.locked).attr("hidden", s.protection.hidden).close();
            w.close();
        }
        w.close();
        w.open("cellStyles").attr("count", 1);
        w.open("cellStyle").attr("name", "Normal").attr("xfId", 0).attr("builtinId", 0).close();
        w.close();
        differentials_.write(w, "dxfs");
        w.open("tableStyles")
            .attr("count", 0)
            .attr("defaultTableStyle", "TableStyleMedium9")
            .attr("defaultPivotStyle", "PivotStyleLight16")
            .close();
        w.close();
        return w.take();
    }

    /// element: "font"/"name" in styles.xml, "rPr"/"rFont" in rich text
    static void font(xml::Writer& w, std::string_view element, std::string_view nameElement, const Font& f) {
        w.open(element);
        if (f.bold) w.open("b").close();
        if (f.italic) w.open("i").close();
        if (f.strikethrough) w.open("strike").close();
        if (f.underline == Underline::Single) w.open("u").close();
        else if (f.underline != Underline::None) w.open("u").attr("val", toName(kUnderlines, f.underline)).close();
        if (f.superscript || f.subscript)
            w.open("vertAlign").attr("val", f.superscript ? "superscript" : "subscript").close();
        w.open("sz").attr("val", f.size).close();
        if (!f.color.isAuto()) writeColor(w, "color", f.color);
        w.open(nameElement).attr("val", io::limited(f.name, io::kMaxFontName)).close();
        w.open("family").attr("val", 2).close();
        w.close();
    }

private:
    std::uint32_t fontId(const Font& f) {
        xml::Writer w;
        font(w, "font", "name", f);
        return fonts_.add(w.take());
    }
    std::uint32_t fillId(const Fill& f) {
        xml::Writer w;
        fill(w, f, false);
        return fills_.add(w.take());
    }
    std::uint32_t borderId(const Borders& b) {
        xml::Writer w;
        borders(w, b);
        return borders_.add(w.take());
    }

    /// A code cannot be cut; one that is too long for Excel becomes "General".
    static bool isUsable(const std::string& code) { return text::utf16Length(code) <= io::kMaxFormatCode; }
    int format(const std::string& code) {
        const int builtin = NumberFormat::builtinId(code);
        if (builtin >= 0) return builtin;
        if (!isUsable(code)) return 0;
        return formats_.try_emplace(code, 164 + static_cast<int>(formats_.size())).first->second;
    }
    std::map<int, std::string> orderedFormats() const {
        std::map<int, std::string> out;
        for (const auto& [code, id] : formats_) out.emplace(id, code);
        return out;
    }

    static void fill(xml::Writer& w, const Fill& f, bool differential) {
        w.open("fill");
        if (f.type == FillType::GradientLinear || f.type == FillType::GradientPath) {
            w.open("gradientFill");
            if (f.type == FillType::GradientPath)
                w.attr("type", "path").attr("left", 0.5).attr("right", 0.5).attr("top", 0.5).attr("bottom", 0.5);
            else w.attr("degree", f.rotation);
            w.open("stop").attr("position", 0);
            writeColor(w, "color", f.startColor);
            w.close().open("stop").attr("position", 1);
            writeColor(w, "color", f.endColor);
            w.close().close();
        } else {
            w.open("patternFill").attr("patternType", toName(kPatterns, f.type));
            if (f.type != FillType::None && f.type != FillType::Gray125) {
                if (!f.startColor.isAuto()) writeColor(w, "fgColor", f.startColor);
                // In a conditional format the color of a solid fill is, oddly, read from bgColor.
                if (differential && f.type == FillType::Solid) writeColor(w, "bgColor", f.startColor);
                else if (!f.endColor.isAuto()) writeColor(w, "bgColor", f.endColor);
                else if (f.type == FillType::Solid) writeColor(w, "bgColor", Color::indexed(64));
            }
            w.close();
        }
        w.close();
    }

    static void borders(xml::Writer& w, const Borders& b) {
        w.open("border");
        if (b.diagonalUp) w.attr("diagonalUp", true);
        if (b.diagonalDown) w.attr("diagonalDown", true);
        const auto side = [&](std::string_view name, const Border& border) {
            w.open(name);
            if (border.style != BorderStyle::None) {
                w.attr("style", toName(kBorderStyles, border.style));
                writeColor(w, "color", border.color);
            }
            w.close();
        };
        side("left", b.left);
        side("right", b.right);
        side("top", b.top);
        side("bottom", b.bottom);
        side("diagonal", b.diagonal);
        w.close();
    }

    static void alignment(xml::Writer& w, const Alignment& a) {
        w.open("alignment");
        if (a.horizontal != HorizontalAlignment::General) w.attr("horizontal", toName(kHorizontal, a.horizontal));
        if (a.vertical != VerticalAlignment::Bottom) w.attr("vertical", toName(kVertical, a.vertical));
        if (a.textRotation != 0) w.attr("textRotation", a.textRotation < 0 ? 90 - a.textRotation : a.textRotation);
        if (a.wrapText) w.attr("wrapText", true);
        if (a.indent > 0) w.attr("indent", a.indent);
        if (a.shrinkToFit) w.attr("shrinkToFit", true);
        if (a.readingOrder > 0) w.attr("readingOrder", a.readingOrder);
        w.close();
    }

    void differentialXml(xml::Writer& w, const DifferentialStyle& d) {
        w.open("dxf");
        if (d.bold || d.italic || d.strikethrough || d.underline || d.fontColor) {
            w.open("font");
            if (d.bold) w.open("b").attr("val", *d.bold).close();
            if (d.italic) w.open("i").attr("val", *d.italic).close();
            if (d.strikethrough) w.open("strike").attr("val", *d.strikethrough).close();
            if (d.underline) w.open("u").attr("val", toName(kUnderlines, *d.underline)).close();
            if (d.fontColor) writeColor(w, "color", *d.fontColor);
            w.close();
        }
        if (d.numberFormat && isUsable(*d.numberFormat))
            w.open("numFmt").attr("numFmtId", format(*d.numberFormat)).attr("formatCode", *d.numberFormat).close();
        if (d.fill) fill(w, *d.fill, true);
        if (d.borders) borders(w, *d.borders);
        w.close();
    }

    const Workbook& workbook_;
    std::unordered_map<std::uint32_t, std::uint32_t> xfs_;
    std::vector<std::uint32_t> order_;
    XmlPool fonts_, fills_, borders_, differentials_;
    std::unordered_map<std::string, int, detail::TextHash> formats_;
};

// --- Shared strings ---------------------------------------------------------------------

class StringTable {
public:
    std::uint32_t add(const std::string& s) {
        ++uses_;
        const auto [it, added] = index_.try_emplace(s, count_);
        if (added) {
            ++count_;
            body_.open("si").open("t");
            if (needsSpace(s)) body_.attr("xml:space", "preserve");
            body_.text(escapeText(s)).close().close();
        }
        return it->second;
    }

    std::uint32_t add(const RichText& rich) {
        ++uses_;
        body_.open("si");
        runs(body_, rich);
        body_.close();
        return count_++;
    }

    static void runs(xml::Writer& w, const RichText& rich) {
        for (const RichText::Run& run : rich.runs()) {
            if (run.text.empty()) continue;
            w.open("r");
            if (run.font) StyleTable::font(w, "rPr", "rFont", *run.font);
            w.open("t").attr("xml:space", "preserve").text(escapeText(run.text)).close().close();
        }
    }

    bool empty() const noexcept { return count_ == 0; }

    std::string xml() {
        xml::Writer w;
        w.declaration();
        w.open("sst").attr("xmlns", kMain).attr("count", uses_).attr("uniqueCount", count_);
        w.raw(body_.take());
        w.close();
        return w.take();
    }

private:
    static bool needsSpace(const std::string& s) {
        if (s.empty()) return false;
        const auto space = [](char c) { return c == ' ' || c == '\n' || c == '\t'; };
        return space(s.front()) || space(s.back()) || s.find('\n') != std::string::npos ||
            s.find("  ") != std::string::npos;
    }

    std::unordered_map<std::string, std::uint32_t, detail::TextHash> index_;
    std::uint32_t count_ = 0;
    std::size_t uses_ = 0;
    xml::Writer body_;
};

// --- Package -------------------------------------------------------------------------------

/// Relationships of a part: add them, then write them as _rels/...rels.
class Relations {
public:
    std::string add(std::string_view type, std::string target, bool external = false) {
        const std::string id = "rId" + std::to_string(items_.size() + 1);
        items_.push_back({id, std::string(kRelationships) + "/" + std::string(type), std::move(target), external});
        return id;
    }
    std::string addRaw(std::string type, std::string target) {
        const std::string id = "rId" + std::to_string(items_.size() + 1);
        items_.push_back({id, std::move(type), std::move(target), false});
        return id;
    }
    bool empty() const noexcept { return items_.empty(); }
    std::string xml() const {
        xml::Writer w;
        w.declaration();
        w.open("Relationships").attr("xmlns", kPackageRelationships);
        for (const Relationship& r : items_) {
            w.open("Relationship").attr("Id", r.id).attr("Type", r.type).attr("Target", r.target);
            if (r.external) w.attr("TargetMode", "External");
            w.close();
        }
        w.close();
        return w.take();
    }

private:
    std::vector<Relationship> items_;
};

class Package {
public:
    explicit Package(Workbook& workbook, const std::function<CellValue(const Cell&)>& result)
        : workbook_(workbook), result_(result), styles_(workbook) {}

    std::string build() {
        const std::size_t count = workbook_.getSheetCount();
        for (std::size_t i = 0; i < count; ++i) sheet(workbook_.getSheet(i), i);

        Relations book;
        for (std::size_t i = 0; i < count; ++i)
            book.add("worksheet", "worksheets/sheet" + std::to_string(i + 1) + ".xml");
        book.add("styles", "styles.xml");
        book.add("theme", "theme/theme1.xml");
        if (!strings_.empty()) book.add("sharedStrings", "sharedStrings.xml");
        for (const detail::ExternalLink& link : detail::Access::externalLinks(workbook_)) {
            const std::string file = "externalLink" + std::to_string(linkIds_.size() + 1) + ".xml";
            linkIds_.push_back(book.add("externalLink", "externalLinks/" + file));
            part("xl/externalLinks/" + file, link.xml,
                "application/vnd.openxmlformats-officedocument.spreadsheetml.externalLink+xml");
            if (!link.relations.empty()) zip_.add("xl/externalLinks/_rels/" + file + ".rels", link.relations);
        }
        part("xl/workbook.xml", workbookXml(),
            "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml");
        zip_.add("xl/_rels/workbook.xml.rels", book.xml());
        part("xl/styles.xml", styles_.xml(), "application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml");
        part("xl/theme/theme1.xml", themeXml(), "application/vnd.openxmlformats-officedocument.theme+xml");
        if (!strings_.empty())
            part("xl/sharedStrings.xml", strings_.xml(),
                "application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml");

        Relations root;
        root.add("officeDocument", "xl/workbook.xml");
        root.addRaw("http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties",
            "docProps/core.xml");
        root.add("extended-properties", "docProps/app.xml");
        part("docProps/core.xml", coreXml(), "application/vnd.openxmlformats-package.core-properties+xml");
        part("docProps/app.xml", appXml(), "application/vnd.openxmlformats-officedocument.extended-properties+xml");
        if (!workbook_.getProperties().custom.empty()) {
            root.add("custom-properties", "docProps/custom.xml");
            part("docProps/custom.xml", customXml(),
                "application/vnd.openxmlformats-officedocument.custom-properties+xml");
        }
        zip_.add("_rels/.rels", root.xml());
        zip_.add("[Content_Types].xml", contentTypes());
        return zip_.finish();
    }

private:
    void part(const std::string& name, std::string_view data, std::string_view type) {
        zip_.add(name, data);
        types_.emplace_back("/" + name, type);
    }

    std::string contentTypes() const {
        xml::Writer w;
        w.declaration();
        w.open("Types").attr("xmlns", "http://schemas.openxmlformats.org/package/2006/content-types");
        const auto byExtension = [&](std::string_view extension, std::string_view type) {
            w.open("Default").attr("Extension", extension).attr("ContentType", type).close();
        };
        byExtension("rels", "application/vnd.openxmlformats-package.relationships+xml");
        byExtension("xml", "application/xml");
        if (hasVml_) byExtension("vml", "application/vnd.openxmlformats-officedocument.vmlDrawing");
        for (const std::string& extension : mediaExtensions_) byExtension(extension, "image/" + extension);
        for (const auto& [name, type] : types_)
            w.open("Override").attr("PartName", name).attr("ContentType", type).close();
        w.close();
        return w.take();
    }

    // --- Sheet ---

    void sheet(Worksheet& sheet, std::size_t index) {
        sheet.calculateColumnWidths();
        const std::string number = std::to_string(index + 1);
        Relations relations;
        const std::string name = "xl/worksheets/sheet" + number + ".xml";
        zip_.begin(name);
        types_.emplace_back("/" + name, "application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml");
        xml::Writer w([this](std::string_view chunk) { zip_.write(chunk); });
        w.declaration();
        w.open("worksheet").attr("xmlns", kMain).attr("xmlns:r", kRelationships);
        sheetProperties(w, sheet);
        w.open("dimension").attr("ref", refText(sheet.calculateWorksheetDimension())).close();
        sheetViews(w, sheet, index);
        sheetFormat(w, sheet);
        columns(w, sheet);
        rows(w, sheet);
        protection(w, sheet);
        autoFilter(w, sheet);
        if (!sheet.getMergedCells().empty()) {
            w.open("mergeCells").attr("count", sheet.getMergedCells().size());
            for (const CellRange& range : sheet.getMergedCells())
                w.open("mergeCell").attr("ref", refText(range)).close();
            w.close();
        }
        conditionalFormats(w, sheet);
        validations(w, sheet);
        hyperlinks(w, sheet, relations);
        pageSettings(w, sheet);
        breaks(w, "rowBreaks", sheet.rowBreaks, kMaxColumn - 1);
        breaks(w, "colBreaks", sheet.columnBreaks, kMaxRow - 1);
        const bool hasDrawing = !sheet.getDrawings().empty() || !sheet.getCharts().empty();
        if (hasDrawing)
            w.open("drawing").attr("r:id", relations.add("drawing", "../drawings/drawing" + number + ".xml")).close();
        const bool hasComments = !sheet.getComments().empty();
        if (hasComments) {
            w.open("legacyDrawing")
                .attr("r:id", relations.add("vmlDrawing", "../drawings/vmlDrawing" + number + ".vml"))
                .close();
            relations.add("comments", "../comments" + number + ".xml");
        }
        w.close();
        w.flush();
        zip_.end();
        if (!relations.empty()) zip_.add("xl/worksheets/_rels/sheet" + number + ".xml.rels", relations.xml());
        if (hasDrawing) drawing(sheet, number);
        if (hasComments) {
            part("xl/comments" + number + ".xml", commentsXml(sheet),
                "application/vnd.openxmlformats-officedocument.spreadsheetml.comments+xml");
            zip_.add("xl/drawings/vmlDrawing" + number + ".vml", commentShapes(sheet, index));
            hasVml_ = true;
        }
    }

    static void sheetProperties(xml::Writer& w, const Worksheet& sheet) {
        const bool outline = !sheet.summaryBelow || !sheet.summaryRight;
        const auto& filter = std::as_const(sheet).getAutoFilter();
        bool filtering = false;
        if (filter) {
            for (const auto& [column, rule] : filter->columns) filtering |= rule.active();
        }
        if (!sheet.tabColor && !outline && !sheet.getPageSetup().fitToPage && !filtering) return;
        w.open("sheetPr");
        if (filtering) w.attr("filterMode", true);
        if (sheet.tabColor) writeColor(w, "tabColor", *sheet.tabColor);
        if (outline)
            w.open("outlinePr")
                .attr("summaryBelow", sheet.summaryBelow)
                .attr("summaryRight", sheet.summaryRight)
                .close();
        if (sheet.getPageSetup().fitToPage) w.open("pageSetUpPr").attr("fitToPage", true).close();
        w.close();
    }

    void sheetViews(xml::Writer& w, const Worksheet& sheet, std::size_t index) const {
        w.open("sheetViews").open("sheetView");
        if (!sheet.showGridlines) w.attr("showGridLines", false);
        if (!sheet.showHeadings) w.attr("showRowColHeaders", false);
        if (!sheet.showZeros) w.attr("showZeros", false);
        if (sheet.rightToLeft) w.attr("rightToLeft", true);
        if (index == workbook_.getActiveSheetIndex()) w.attr("tabSelected", true);
        if (sheet.viewMode != SheetViewMode::Normal) w.attr("view", toName(kViewModes, sheet.viewMode));
        if (sheet.zoomScale != 100) w.attr("zoomScale", sheet.zoomScale).attr("zoomScaleNormal", sheet.zoomScale);
        w.attr("workbookViewId", 0);
        std::string pane;
        if (const auto& frozen = sheet.getFreezePane()) {
            const std::uint32_t x = frozen->column - 1, y = frozen->row - 1;
            pane = x > 0 && y > 0 ? "bottomRight" : x > 0 ? "topRight" : "bottomLeft";
            w.open("pane");
            if (x > 0) w.attr("xSplit", x);
            if (y > 0) w.attr("ySplit", y);
            w.attr("topLeftCell", frozen->toString()).attr("activePane", pane).attr("state", "frozen").close();
        }
        w.open("selection");
        if (!pane.empty()) w.attr("pane", pane);
        w.attr("activeCell", sheet.selection.first.toString()).attr("sqref", refText(sheet.selection)).close();
        w.close().close();
    }

    static void sheetFormat(xml::Writer& w, const Worksheet& sheet) {
        int rowLevel = 0, columnLevel = 0;
        for (const auto& [index, d] : sheet.getRowDimensions()) rowLevel = std::max(rowLevel, d.outlineLevel);
        for (const auto& [index, d] : sheet.getColumnDimensions()) columnLevel = std::max(columnLevel, d.outlineLevel);
        w.open("sheetFormatPr");
        if (sheet.defaultColumnWidth > 0) w.attr("defaultColWidth", sheet.defaultColumnWidth);
        w.attr("defaultRowHeight", io::defaultRowPoints(sheet));
        if (sheet.defaultRowHeight > 0) w.attr("customHeight", true);
        if (rowLevel > 0) w.attr("outlineLevelRow", rowLevel);
        if (columnLevel > 0) w.attr("outlineLevelCol", columnLevel);
        w.close();
    }

    void columns(xml::Writer& w, const Worksheet& sheet) {
        const auto& dimensions = sheet.getColumnDimensions();
        const auto plain = [](const ColumnDimension& d) {
            return d.width < 0 && d.visible && d.outlineLevel == 0 && !d.collapsed && d.styleIndex == 0;
        };
        const auto same = [](const ColumnDimension& a, const ColumnDimension& b) {
            return a.width == b.width && a.visible == b.visible && a.outlineLevel == b.outlineLevel &&
                a.collapsed == b.collapsed && a.styleIndex == b.styleIndex && a.autoSize == b.autoSize;
        };
        bool opened = false;
        for (auto it = dimensions.begin(); it != dimensions.end();) {
            const ColumnDimension& d = it->second;
            const std::uint32_t first = it->first;
            std::uint32_t last = first;
            for (++it; it != dimensions.end() && it->first == last + 1 && same(it->second, d); ++it) ++last;
            if (plain(d)) continue;
            if (!opened) w.open("cols");
            opened = true;
            const double fallback = sheet.defaultColumnWidth > 0 ? sheet.defaultColumnWidth : 9.140625;
            w.open("col").attr("min", first).attr("max", last).attr("width", d.width >= 0 ? d.width : fallback);
            if (d.styleIndex != 0) w.attr("style", styles_.index(d.styleIndex));
            if (!d.visible) w.attr("hidden", true);
            if (d.autoSize) w.attr("bestFit", true);
            if (d.width >= 0) w.attr("customWidth", true);
            if (d.outlineLevel > 0) w.attr("outlineLevel", d.outlineLevel);
            if (d.collapsed) w.attr("collapsed", true);
            w.close();
        }
        if (opened) w.close();
    }

    void rows(xml::Writer& w, const Worksheet& sheet) {
        w.open("sheetData");
        const auto range = sheet.rows();
        auto row = range.begin();
        const auto rowEnd = range.end();
        auto dimension = sheet.getRowDimensions().begin();
        const auto dimensionEnd = sheet.getRowDimensions().end();
        std::string buffer;
        while (row != rowEnd || dimension != dimensionEnd) {
            const std::uint32_t cellRow = row != rowEnd ? (*row).getRowIndex() : kMaxRow + 1;
            const std::uint32_t index = std::min(cellRow, dimension != dimensionEnd ? dimension->first : kMaxRow + 1);
            const RowDimension* d =
                dimension != dimensionEnd && dimension->first == index ? &dimension->second : nullptr;
            buffer = "<row r=\"" + std::to_string(index) + "\"";
            if (d) {
                if (d->styleIndex != 0)
                    buffer += " s=\"" + std::to_string(styles_.index(d->styleIndex)) + "\" customFormat=\"1\"";
                if (d->height >= 0)
                    buffer += " ht=\"" + text::numberToString(std::min(d->height, io::kMaxRowPoints)) +
                        "\" customHeight=\"1\"";
                if (!d->visible) buffer += " hidden=\"1\"";
                if (d->outlineLevel > 0) buffer += " outlineLevel=\"" + std::to_string(d->outlineLevel) + "\"";
                if (d->collapsed) buffer += " collapsed=\"1\"";
                ++dimension;
            }
            if (cellRow != index) {
                buffer += "/>";
                w.raw(buffer);
                continue;
            }
            buffer += '>';
            for (const Cell& cell : *row) {
                poll_();
                this->cell(buffer, cell);
            }
            buffer += "</row>";
            w.raw(buffer);
            ++row;
        }
        w.close();
    }

    const std::string& letters(std::uint32_t column) {
        while (letters_.size() < column)
            letters_.push_back(columnLetter(static_cast<std::uint32_t>(letters_.size()) + 1));
        return letters_[column - 1];
    }

    static void appendEscaped(std::string& out, std::string_view s) {
        if (s.find_first_of("&<>\r") == std::string_view::npos && text::isAscii(s)) {
            out += s;
            return;
        }
        xml::Writer w;
        w.text(s);
        out += w.take();
    }

    void cell(std::string& out, const Cell& cell) {
        out += "<c r=\"";
        out += letters(cell.getColumn());
        out += std::to_string(cell.getRow());
        out += '"';
        if (cell.getStyleIndex() != 0) {
            out += " s=\"";
            out += std::to_string(styles_.index(cell.getStyleIndex()));
            out += '"';
        }
        const CellValue& stored = cell.getValue();
        std::string formula;
        CellValue value;
        if (stored.isFormula()) {
            io::requireBalanced(cell);
            value = result_(cell);
        } else {
            value = result_(cell);  // in a cell an array formula spills into, the result of the main cell
        }
        // An external reference without its link part damages the file; only the result of such a cell is
        // written.
        if (stored.isFormula() && isLinked(stored.formula().text)) {
            const Formula& f = stored.formula();
            const std::string text = escapeText(formula::addFunctionPrefixes(f.text));
            if (text.size() > 8192) throw WriterException(where(cell) + ": formula is longer than 8192 characters");
            formula = f.arrayRange ? "<f t=\"array\" ref=\"" + refText(*f.arrayRange) + "\">" : "<f>";
            appendEscaped(formula, text);
            formula += "</f>";
        }
        switch (value.type()) {
            case DataType::Null:
                if (formula.empty()) {
                    out += "/>";
                    return;
                }
                out += '>' + formula;
                break;
            case DataType::Number:
                out += '>' + formula;
                out += "<v>";
                out += text::numberToString(value.number());
                out += "</v>";
                break;
            case DataType::Boolean:
                out += " t=\"b\">" + formula + "<v>" + (value.boolean() ? "1" : "0") + "</v>";
                break;
            case DataType::Error:
                out += " t=\"e\">" + formula + "<v>" + std::string(errorText(value.error())) + "</v>";
                break;
            case DataType::String:
            case DataType::RichText: {
                const std::string plain = value.isString() ? std::string() : value.toString();
                const std::string& s = value.isString() ? value.string() : plain;
                if (s.size() > 32767 && text::toUtf16(s).size() > 32767)
                    throw WriterException(where(cell) + ": text is longer than Excel's limit of 32767 characters");
                if (!formula.empty()) {
                    out += " t=\"str\">" + formula + "<v>";
                    appendEscaped(out, escapeText(s));
                    out += "</v>";
                } else {
                    out += " t=\"s\"><v>";
                    out += std::to_string(value.isString() ? strings_.add(s) : strings_.add(value.richText()));
                    out += "</v>";
                }
                break;
            }
            case DataType::Formula: break;
        }
        out += "</c>";
    }

    bool isLinked(std::string_view formula) const {
        return formula::externalLinkOf(formula) <= static_cast<int>(detail::Access::externalLinks(workbook_).size());
    }

    static std::string where(const Cell& cell) {
        return quoteSheetName(cell.getWorksheet().getTitle()) + "!" + cell.getCoordinate();
    }

    static void protection(xml::Writer& w, const Worksheet& sheet) {
        const SheetProtection& p = sheet.getProtection();
        if (p.enabled) {
            w.open("sheetProtection");
            if (!p.passwordHash.empty()) w.attr("password", p.passwordHash);
            if (!p.hashValue.empty())
                w.attr("algorithmName", p.algorithmName)
                    .attr("hashValue", p.hashValue)
                    .attr("saltValue", p.saltValue)
                    .attr("spinCount", p.spinCount);
            w.attr("sheet", true).attr("objects", p.protectObjects).attr("scenarios", p.protectScenarios);
            for (const ProtectionFlag& flag : kProtectionFlags) {
                const bool locked = !(p.*flag.allow);
                if (locked != flag.lockedByDefault) w.attr(flag.name, locked);
            }
            w.close();
        }
        if (!sheet.protectedRanges.empty()) {
            w.open("protectedRanges");
            for (const ProtectedRange& range : sheet.protectedRanges) {
                w.open("protectedRange");
                if (!range.passwordHash.empty()) w.attr("password", range.passwordHash);
                w.attr("sqref", refText(range.ranges)).attr("name", range.name).close();
            }
            w.close();
        }
    }

    static void autoFilter(xml::Writer& w, const Worksheet& sheet) {
        const auto& filter = sheet.getAutoFilter();
        if (!filter) return;
        w.open("autoFilter").attr("ref", refText(filter->range));
        for (const auto& [column, rule] : filter->columns) {
            if (!rule.active() || column < filter->range.first.column || column > filter->range.last.column) continue;
            w.open("filterColumn").attr("colId", column - filter->range.first.column);
            if (rule.top) {
                w.open("top10");
                if (rule.top->bottom) w.attr("top", false);
                if (rule.top->percent) w.attr("percent", true);
                w.attr("val", rule.top->count).close();
            } else if (!rule.dynamic.empty()) {
                w.open("dynamicFilter").attr("type", rule.dynamic).close();
            } else if (!rule.conditions.empty()) {
                w.open("customFilters");
                if (rule.matchAll) w.attr("and", true);
                for (std::size_t i = 0; i < rule.conditions.size() && i < 2; ++i) {
                    w.open("customFilter");
                    if (rule.conditions[i].op != DataValidation::Operator::Equal)
                        w.attr("operator", toName(kOperators, rule.conditions[i].op));
                    w.attr("val", rule.conditions[i].value).close();
                }
                w.close();
            } else {
                w.open("filters");
                if (rule.includeBlank) w.attr("blank", true);
                for (const std::string& value : rule.values) w.open("filter").attr("val", value).close();
                for (const AutoFilter::DateGroup& group : rule.dateGroups) {
                    w.open("dateGroupItem").attr("year", group.year);
                    std::string_view grouping = "year";
                    const auto part = [&](std::string_view name, int value) {
                        if (value < 0) return;
                        w.attr(name, value);
                        grouping = name;
                    };
                    part("month", group.month);
                    part("day", group.day);
                    part("hour", group.hour);
                    part("minute", group.minute);
                    part("second", group.second);
                    w.attr("dateTimeGrouping", grouping).close();
                }
                w.close();
            }
            w.close();
        }
        w.close();
    }

    static void threshold(xml::Writer& w, const ConditionalRule::Threshold& t) {
        w.open("cfvo").attr("type", t.type);
        if (!t.value.empty()) w.attr("val", t.value);
        w.close();
    }

    void conditionalFormats(xml::Writer& w, const Worksheet& sheet) {
        using Type = ConditionalRule::Type;
        int next = 1;
        for (const ConditionalFormat& format : sheet.getConditionalFormats()) {
            for (const ConditionalRule& rule : format.rules) next = std::max(next, rule.priority + 1);
        }
        for (const ConditionalFormat& format : sheet.getConditionalFormats()) {
            if (format.ranges.empty() || format.rules.empty()) continue;
            w.open("conditionalFormatting").attr("sqref", refText(format.ranges));
            for (const ConditionalRule& rule : format.rules) {
                w.open("cfRule").attr("type", toName(kRuleTypes, rule.type));
                const bool visual =
                    rule.type == Type::ColorScale || rule.type == Type::DataBar || rule.type == Type::IconSet;
                if (!visual) w.attr("dxfId", styles_.differential(rule.style));
                w.attr("priority", rule.priority > 0 ? rule.priority : next++);
                if (rule.stopIfTrue) w.attr("stopIfTrue", true);
                if (rule.type == Type::CellIs) w.attr("operator", toName(kOperators, rule.op));
                if (rule.type == Type::ContainsText) w.attr("operator", "containsText").attr("text", rule.text);
                if (rule.type == Type::NotContainsText) w.attr("operator", "notContains").attr("text", rule.text);
                if (rule.type == Type::BeginsWith || rule.type == Type::EndsWith)
                    w.attr("operator", toName(kRuleTypes, rule.type)).attr("text", rule.text);
                if (rule.type == Type::Top10) {
                    if (rule.percent) w.attr("percent", true);
                    if (rule.bottom) w.attr("bottom", true);
                    w.attr("rank", rule.rank);
                }
                if (rule.type == Type::AboveAverage) {
                    if (!rule.aboveAverage) w.attr("aboveAverage", false);
                    if (rule.equalAverage) w.attr("equalAverage", true);
                }
                if (visual) {
                    w.open(toName(kRuleTypes, rule.type));
                    if (rule.type == Type::IconSet) {
                        w.attr("iconSet", rule.iconSet);
                        if (rule.reverseIcons) w.attr("reverse", true);
                    }
                    if (!rule.showValue) w.attr("showValue", false);
                    for (const auto& t : rule.thresholds) threshold(w, t);
                    for (const Color& color : rule.colors) writeColor(w, "color", color);
                    w.close();
                } else {
                    const std::string generated = ruleFormula(rule, format.ranges.front().first);
                    if (!rule.formulas.empty()) {
                        for (const std::string& formula : rule.formulas)
                            w.element("formula", formula::addFunctionPrefixes(formula));
                    } else if (!generated.empty()) {
                        w.element("formula", generated);
                    }
                }
                w.close();
            }
            w.close();
        }
    }

    static void validations(xml::Writer& w, const Worksheet& sheet) {
        const auto& all = sheet.getDataValidations();
        if (all.empty()) return;
        w.open("dataValidations").attr("count", all.size());
        for (const auto& [ranges, v] : all) {
            w.open("dataValidation");
            if (v.type != DataValidation::Type::None) w.attr("type", toName(kValidationTypes, v.type));
            if (v.errorStyle != DataValidation::ErrorStyle::Stop)
                w.attr("errorStyle", toName(kErrorStyles, v.errorStyle));
            const bool compares = v.type != DataValidation::Type::List && v.type != DataValidation::Type::Custom &&
                v.type != DataValidation::Type::None;
            if (compares && v.op != DataValidation::Operator::Between) w.attr("operator", toName(kOperators, v.op));
            if (v.allowBlank) w.attr("allowBlank", true);
            if (!v.showDropDown) w.attr("showDropDown", true);  // reversed in the XML: "1" hides the arrow
            if (v.showInputMessage) w.attr("showInputMessage", true);
            if (v.showErrorMessage) w.attr("showErrorMessage", true);
            const auto message = [&](std::string_view name, const std::string& value, std::size_t size) {
                if (!value.empty()) w.attr(name, escapeText(io::limited(value, size)));
            };
            message("errorTitle", v.errorTitle, io::kMaxMessageTitle);
            message("error", v.error, io::kMaxMessage);
            message("promptTitle", v.promptTitle, io::kMaxMessageTitle);
            message("prompt", v.prompt, io::kMaxMessage);
            w.attr("sqref", refText(ranges));
            if (!v.formula1.empty()) w.element("formula1", formula::addFunctionPrefixes(v.formula1));
            if (!v.formula2.empty()) w.element("formula2", formula::addFunctionPrefixes(v.formula2));
            w.close();
        }
        w.close();
    }

    static void hyperlinks(xml::Writer& w, const Worksheet& sheet, Relations& relations) {
        const auto& all = sheet.getHyperlinks();
        const auto isUsable = [](const auto& item) { return text::utf16Length(item.second.url) <= io::kMaxUrl; };
        if (std::none_of(all.begin(), all.end(), isUsable)) return;
        w.open("hyperlinks");
        for (const auto& item : all) {
            const auto& [cell, link] = item;
            if (!isUsable(item)) continue;
            w.open("hyperlink").attr("ref", cell.toString());
            if (link.isInternal()) w.attr("location", link.url.substr(8));
            else w.attr("r:id", relations.add("hyperlink", text::replaceAll(link.url, " ", "%20"), true));
            if (!link.tooltip.empty()) w.attr("tooltip", escapeText(io::limited(link.tooltip, io::kMaxMessage)));
            w.close();
        }
        w.close();
    }

    static void pageSettings(xml::Writer& w, const Worksheet& sheet) {
        const PageSetup& p = sheet.getPageSetup();
        if (p.horizontalCentered || p.verticalCentered || p.printGridlines || p.printHeadings) {
            w.open("printOptions");
            if (p.horizontalCentered) w.attr("horizontalCentered", true);
            if (p.verticalCentered) w.attr("verticalCentered", true);
            if (p.printHeadings) w.attr("headings", true);
            if (p.printGridlines) w.attr("gridLines", true);
            w.close();
        }
        const PageMargins& m = sheet.getPageMargins();
        const auto margin = [](double inches) { return inches > 0 ? std::min(inches, 48.99) : 0; };
        w.open("pageMargins")
            .attr("left", margin(m.left))
            .attr("right", margin(m.right))
            .attr("top", margin(m.top))
            .attr("bottom", margin(m.bottom))
            .attr("header", margin(m.header))
            .attr("footer", margin(m.footer))
            .close();
        if (p.paperSize > 0 || p.orientation != Orientation::Default || p.scale != 100 || p.fitToPage ||
            p.firstPageNumber >= 0) {
            w.open("pageSetup");
            if (p.paperSize > 0) w.attr("paperSize", p.paperSize);
            if (!p.fitToPage && p.scale != 100) w.attr("scale", p.scale);
            if (p.firstPageNumber >= 0) w.attr("firstPageNumber", p.firstPageNumber);
            if (p.fitToPage) w.attr("fitToWidth", p.fitToWidth).attr("fitToHeight", p.fitToHeight);
            if (p.orientation != Orientation::Default) w.attr("orientation", toName(kOrientations, p.orientation));
            if (p.firstPageNumber >= 0) w.attr("useFirstPageNumber", true);
            w.close();
        }
        const HeaderFooter& h = sheet.getHeaderFooter();
        if (!h.empty()) {
            w.open("headerFooter");
            if (h.differentOddEven) w.attr("differentOddEven", true);
            if (h.differentFirst) w.attr("differentFirst", true);
            const auto write = [&](std::string_view name, const std::string& value) {
                if (!value.empty()) w.element(name, escapeText(io::limitedHeader(value)));
            };
            write("oddHeader", h.oddHeader);
            write("oddFooter", h.oddFooter);
            write("evenHeader", h.evenHeader);
            write("evenFooter", h.evenFooter);
            write("firstHeader", h.firstHeader);
            write("firstFooter", h.firstFooter);
            w.close();
        }
    }

    static void breaks(
        xml::Writer& w, std::string_view element, std::vector<std::uint32_t> positions, std::uint32_t extent) {
        if (positions.empty()) return;
        std::sort(positions.begin(), positions.end());
        positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
        w.open(element).attr("count", positions.size()).attr("manualBreakCount", positions.size());
        for (std::uint32_t p : positions) w.open("brk").attr("id", p).attr("max", extent).attr("man", true).close();
        w.close();
    }

    // --- Pictures and charts ---

    void anchorPoint(xml::Writer& w, std::string_view element, const io::GridPoint& p) {
        w.open(element);
        w.element("xdr:col", std::to_string(p.column - 1)).element("xdr:colOff", std::to_string(p.x * kEmuPerPixel));
        w.element("xdr:row", std::to_string(p.row - 1)).element("xdr:rowOff", std::to_string(p.y * kEmuPerPixel));
        w.close();
    }

    void drawing(const Worksheet& sheet, const std::string& number) {
        Relations relations;
        xml::Writer w;
        w.declaration();
        w.open("xdr:wsDr").attr("xmlns:xdr", kDrawing).attr("xmlns:a", kDrawingMain).attr("xmlns:r", kRelationships);
        int id = 1;
        for (const Drawing& d : sheet.getDrawings()) {
            const std::string extension = io::imageExtension(d.data, "." + d.extension);
            const std::string media = "image" + std::to_string(++mediaCount_) + "." + extension;
            zip_.add("xl/media/" + media, d.data, false);
            mediaExtensions_.insert(extension);
            const std::string relation = relations.add("image", "../media/" + media);
            ++id;
            w.open("xdr:oneCellAnchor");
            anchorPoint(w, "xdr:from", {d.anchor.column, d.anchor.row, d.offsetX, d.offsetY});
            const std::string cx = std::to_string(d.width * kEmuPerPixel), cy = std::to_string(d.height * kEmuPerPixel);
            w.open("xdr:ext").attr("cx", cx).attr("cy", cy).close();
            w.open("xdr:pic").open("xdr:nvPicPr");
            w.open("xdr:cNvPr")
                .attr("id", id)
                .attr("name", d.name.empty() ? "Picture " + std::to_string(id - 1) : d.name);
            if (!d.description.empty()) w.attr("descr", d.description);
            w.close();
            w.open("xdr:cNvPicPr").open("a:picLocks").attr("noChangeAspect", true).close().close().close();
            w.open("xdr:blipFill").open("a:blip").attr("r:embed", relation).close();
            w.open("a:stretch").open("a:fillRect").close().close().close();
            w.open("xdr:spPr").open("a:xfrm");
            if (d.rotation != 0) w.attr("rot", ((d.rotation % 360 + 360) % 360) * 60000);
            w.open("a:off")
                .attr("x", 0)
                .attr("y", 0)
                .close()
                .open("a:ext")
                .attr("cx", cx)
                .attr("cy", cy)
                .close()
                .close();
            w.open("a:prstGeom").attr("prst", "rect").open("a:avLst").close().close().close();
            w.close();
            w.open("xdr:clientData").close();
            w.close();
        }
        for (const Chart& chart : sheet.getCharts()) {
            const std::string file = "chart" + std::to_string(++chartCount_) + ".xml";
            part("xl/charts/" + file, io::writeChart(chart, workbook_),
                "application/vnd.openxmlformats-officedocument.drawingml.chart+xml");
            const std::string relation = relations.add("chart", "../charts/" + file);
            ++id;
            w.open("xdr:twoCellAnchor");
            anchorPoint(w, "xdr:from", {chart.topLeft.column, chart.topLeft.row, 0, 0});
            anchorPoint(w, "xdr:to", {chart.bottomRight.column, chart.bottomRight.row, 0, 0});
            w.open("xdr:graphicFrame").attr("macro", "").open("xdr:nvGraphicFramePr");
            w.open("xdr:cNvPr")
                .attr("id", id)
                .attr("name", chart.name.empty() ? "Chart " + std::to_string(id - 1) : chart.name)
                .close();
            w.open("xdr:cNvGraphicFramePr").close().close();
            w.open("xdr:xfrm")
                .open("a:off")
                .attr("x", 0)
                .attr("y", 0)
                .close()
                .open("a:ext")
                .attr("cx", 0)
                .attr("cy", 0)
                .close()
                .close();
            w.open("a:graphic").open("a:graphicData").attr("uri", kChart);
            w.open("c:chart").attr("xmlns:c", kChart).attr("r:id", relation).close();
            w.close().close().close();
            w.open("xdr:clientData").close();
            w.close();
        }
        w.close();
        part("xl/drawings/drawing" + number + ".xml", w.take(),
            "application/vnd.openxmlformats-officedocument.drawing+xml");
        zip_.add("xl/drawings/_rels/drawing" + number + ".xml.rels", relations.xml());
    }

    // --- Comments ---

    static std::string commentsXml(const Worksheet& sheet) {
        std::vector<std::string> authors;
        std::map<std::string, std::size_t> known;
        const auto authorIndex = [&](const std::string& name) {
            const auto [it, added] = known.try_emplace(name, authors.size());
            if (added) authors.push_back(name);
            return it->second;
        };
        xml::Writer list;
        for (const auto& [cell, comment] : sheet.getComments()) {
            list.open("comment")
                .attr("ref", cell.toString())
                .attr("authorId", authorIndex(comment.author))
                .open("text");
            Font small;
            small.name = "Tahoma";
            small.size = 9;
            RichText body;
            for (const RichText::Run& run : comment.text.runs()) body.addRun(run.text, run.font.value_or(small));
            StringTable::runs(list, body);
            list.close().close();
        }
        xml::Writer w;
        w.declaration();
        w.open("comments").attr("xmlns", kMain).open("authors");
        for (const std::string& author : authors) w.element("author", author);
        w.close().open("commentList").raw(list.take()).close().close();
        return w.take();
    }

    /// Comment boxes are still defined with the old VML format; Excel does not show them otherwise.
    static std::string commentShapes(const Worksheet& sheet, std::size_t index) {
        xml::Writer w;
        w.open("xml")
            .attr("xmlns:v", "urn:schemas-microsoft-com:vml")
            .attr("xmlns:o", "urn:schemas-microsoft-com:office:office")
            .attr("xmlns:x", "urn:schemas-microsoft-com:office:excel");
        w.open("o:shapelayout")
            .attr("v:ext", "edit")
            .open("o:idmap")
            .attr("v:ext", "edit")
            .attr("data", index + 1)
            .close()
            .close();
        w.open("v:shapetype")
            .attr("id", "_x0000_t202")
            .attr("coordsize", "21600,21600")
            .attr("o:spt", "202")
            .attr("path", "m,l,21600r21600,l21600,xe");
        w.open("v:stroke")
            .attr("joinstyle", "miter")
            .close()
            .open("v:path")
            .attr("gradientshapeok", "t")
            .attr("o:connecttype", "rect")
            .close()
            .close();
        std::size_t shape = (index + 1) * 1024;
        const io::Grid grid(sheet);
        for (const auto& [cell, comment] : sheet.getComments()) {
            const io::GridPoint from{
                std::min(cell.column + 1, kMaxColumn), cell.row > 1 ? cell.row - 1 : 1, 15, cell.row > 1 ? 10 : 2};
            const io::GridPoint to = grid.advance(from, comment.width, comment.height);
            const std::string fill = "#" + text::lower(comment.fillColor.toHex().substr(2));
            w.open("v:shape").attr("id", "_x0000_s" + std::to_string(++shape)).attr("type", "#_x0000_t202");
            w.attr("style",
                "position:absolute;width:" + text::numberToString(comment.width * 0.75) +
                    "pt;height:" + text::numberToString(comment.height * 0.75) +
                    "pt;z-index:1;visibility:" + (comment.visible ? "visible" : "hidden"));
            w.attr("fillcolor", fill).attr("o:insetmode", "auto");
            w.open("v:fill").attr("color2", fill).close();
            w.open("v:shadow").attr("on", "t").attr("color", "black").attr("obscured", "t").close();
            w.open("v:path").attr("o:connecttype", "none").close();
            w.open("v:textbox")
                .attr("style", "mso-direction-alt:auto")
                .open("div")
                .attr("style", "text-align:left")
                .close()
                .close();
            w.open("x:ClientData").attr("ObjectType", "Note");
            w.open("x:MoveWithCells").close().open("x:SizeWithCells").close();
            std::string anchor;
            for (std::uint32_t v :
                {from.column - 1, static_cast<std::uint32_t>(from.x), from.row - 1, static_cast<std::uint32_t>(from.y),
                    to.column - 1, static_cast<std::uint32_t>(to.x), to.row - 1, static_cast<std::uint32_t>(to.y)})
                anchor += (anchor.empty() ? "" : ", ") + std::to_string(v);
            w.element("x:Anchor", anchor).element("x:AutoFill", "False");
            w.element("x:Row", std::to_string(cell.row - 1)).element("x:Column", std::to_string(cell.column - 1));
            if (comment.visible) w.open("x:Visible").close();
            w.close().close();
        }
        w.close();
        return w.take();
    }

    // --- Workbook-level parts ----

    std::string workbookXml() const {
        xml::Writer w;
        w.declaration();
        w.open("workbook").attr("xmlns", kMain).attr("xmlns:r", kRelationships);
        w.open("workbookPr");
        if (workbook_.isDate1904()) w.attr("date1904", true);
        w.close();
        const WorkbookSecurity& security = workbook_.getSecurity();
        if (security.lockStructure || security.lockWindows) {
            w.open("workbookProtection");
            if (!security.passwordHash.empty()) w.attr("workbookPassword", security.passwordHash);
            if (security.lockStructure) w.attr("lockStructure", true);
            if (security.lockWindows) w.attr("lockWindows", true);
            w.close();
        }
        w.open("bookViews")
            .open("workbookView")
            .attr("xWindow", 0)
            .attr("yWindow", 0)
            .attr("windowWidth", 24000)
            .attr("windowHeight", 12000);
        w.attr("activeTab", workbook_.getActiveSheetIndex()).close().close();
        w.open("sheets");
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_.getSheet(i);
            w.open("sheet").attr("name", sheet.getTitle()).attr("sheetId", i + 1);
            if (sheet.getSheetState() != SheetState::Visible) w.attr("state", toName(kStates, sheet.getSheetState()));
            w.attr("r:id", "rId" + std::to_string(i + 1)).close();
        }
        w.close();
        if (!linkIds_.empty()) {
            w.open("externalReferences");
            for (const std::string& id : linkIds_) w.open("externalReference").attr("r:id", id).close();
            w.close();
        }
        definedNames(w);
        w.open("calcPr").attr("calcId", 0).attr("fullCalcOnLoad", true).close();
        w.close();
        return w.take();
    }

    void definedNames(xml::Writer& w) const {
        struct Entry {
            std::string name, formula, comment;
            int scope = -1;
            bool hidden = false;
        };
        std::vector<Entry> entries;
        const auto add = [&entries](
                             std::string_view name, std::string formula, int scope, bool hidden = false) -> Entry& {
            Entry& e = entries.emplace_back();
            e.name = name;
            e.formula = std::move(formula);
            e.scope = scope;
            e.hidden = hidden;
            return e;
        };
        for (const DefinedName& n : workbook_.getDefinedNames())
            add(n.name, isLinked(n.formula) ? formula::addFunctionPrefixes(n.formula) : "#REF!",
                n.scope ? static_cast<int>(workbook_.getIndex(*n.scope)) : -1, n.hidden)
                .comment = n.comment;
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_.getSheet(i);
            const std::string prefix = quoteSheetName(sheet.getTitle()) + "!";
            const int scope = static_cast<int>(i);
            if (sheet.getAutoFilter())
                add("_xlnm._FilterDatabase", prefix + sheet.getAutoFilter()->range.toAbsolute(), scope, true);
            const PageSetup& p = sheet.getPageSetup();
            if (!p.printArea.empty()) {
                std::string areas;
                for (const CellRange& range : p.printArea)
                    areas += (areas.empty() ? "" : ",") + prefix + range.toAbsolute();
                add("_xlnm.Print_Area", std::move(areas), scope);
            }
            if (p.repeatRows || p.repeatColumns) {
                std::string titles;
                if (p.repeatColumns)
                    titles =
                        prefix + CellRange(p.repeatColumns->first, 1, p.repeatColumns->second, kMaxRow).toAbsolute();
                if (p.repeatRows)
                    titles += (titles.empty() ? "" : ",") + prefix +
                        CellRange(1, p.repeatRows->first, kMaxColumn, p.repeatRows->second).toAbsolute();
                add("_xlnm.Print_Titles", std::move(titles), scope);
            }
        }
        if (entries.empty()) return;
        w.open("definedNames");
        for (const Entry& e : entries) {
            w.open("definedName").attr("name", e.name);
            if (!e.comment.empty()) w.attr("comment", e.comment);
            if (e.scope >= 0) w.attr("localSheetId", e.scope);
            if (e.hidden) w.attr("hidden", true);
            w.text(e.formula).close();
        }
        w.close();
    }

    std::string themeXml() const {
        if (!workbook_.theme.xml.empty()) return workbook_.theme.xml;
        xml::Writer w;
        w.declaration();
        w.open("a:theme").attr("xmlns:a", kDrawingMain).attr("name", "SharpExcel").open("a:themeElements");
        w.open("a:clrScheme").attr("name", "SharpExcel");
        static constexpr std::string_view kNames[] = {"a:lt1", "a:dk1", "a:lt2", "a:dk2", "a:accent1", "a:accent2",
            "a:accent3", "a:accent4", "a:accent5", "a:accent6", "a:hlink", "a:folHlink"};
        for (int i : {1, 0, 3, 2, 4, 5, 6, 7, 8, 9, 10, 11}) {
            const std::uint32_t argb = workbook_.theme.colors[static_cast<std::size_t>(i)];
            w.open(kNames[i]).open("a:srgbClr").attr("val", text::hex(argb & 0xFFFFFF, 6)).close().close();
        }
        w.close();
        w.open("a:fontScheme").attr("name", "SharpExcel");
        const std::string face = workbook_.getStyleByIndex(0).font.name;
        for (std::string_view element : {"a:majorFont", "a:minorFont"}) {
            w.open(element).open("a:latin").attr("typeface", face).close();
            w.open("a:ea").attr("typeface", "").close().open("a:cs").attr("typeface", "").close().close();
        }
        w.close();
        w.open("a:fmtScheme").attr("name", "SharpExcel");
        const auto placeholder = [&] {
            w.open("a:solidFill").open("a:schemeClr").attr("val", "phClr").close().close();
        };
        w.open("a:fillStyleLst");
        for (int i = 0; i < 3; ++i) placeholder();
        w.close().open("a:lnStyleLst");
        for (int width : {6350, 12700, 19050}) {
            w.open("a:ln").attr("w", width);
            placeholder();
            w.close();
        }
        w.close().open("a:effectStyleLst");
        for (int i = 0; i < 3; ++i) w.open("a:effectStyle").open("a:effectLst").close().close();
        w.close().open("a:bgFillStyleLst");
        for (int i = 0; i < 3; ++i) placeholder();
        w.close().close().close().close();
        return w.take();
    }

    std::string coreXml() const {
        const DocumentProperties& p = workbook_.getProperties();
        xml::Writer w;
        w.declaration();
        w.open("cp:coreProperties")
            .attr("xmlns:cp", "http://schemas.openxmlformats.org/package/2006/metadata/core-properties");
        w.attr("xmlns:dc", "http://purl.org/dc/elements/1.1/")
            .attr("xmlns:dcterms", "http://purl.org/dc/terms/")
            .attr("xmlns:xsi", "http://www.w3.org/2001/XMLSchema-instance");
        const auto write = [&](std::string_view name, const std::string& value) {
            if (!value.empty()) w.element(name, value);
        };
        write("dc:title", p.title);
        write("dc:subject", p.subject);
        write("dc:creator", p.creator);
        write("cp:keywords", p.keywords);
        write("dc:description", p.description);
        write("cp:lastModifiedBy", p.lastModifiedBy);
        write("cp:category", p.category);
        w.open("dcterms:created").attr("xsi:type", "dcterms:W3CDTF").text(Date::toIso8601(p.created)).close();
        w.open("dcterms:modified").attr("xsi:type", "dcterms:W3CDTF").text(Date::toIso8601(p.modified)).close();
        w.close();
        return w.take();
    }

    std::string appXml() const {
        const DocumentProperties& p = workbook_.getProperties();
        xml::Writer w;
        w.declaration();
        w.open("Properties").attr("xmlns", "http://schemas.openxmlformats.org/officeDocument/2006/extended-properties");
        w.element("Application", "SharpExcel");
        if (!p.manager.empty()) w.element("Manager", p.manager);
        if (!p.company.empty()) w.element("Company", p.company);
        w.close();
        return w.take();
    }

    std::string customXml() const {
        xml::Writer w;
        w.declaration();
        w.open("Properties").attr("xmlns", "http://schemas.openxmlformats.org/officeDocument/2006/custom-properties");
        w.attr("xmlns:vt", "http://schemas.openxmlformats.org/officeDocument/2006/docPropsVTypes");
        int id = 2;
        for (const auto& [name, value] : workbook_.getProperties().custom) {
            w.open("property")
                .attr("fmtid", "{D5CDD505-2E9C-101B-9397-08002B2CF9AE}")
                .attr("pid", id++)
                .attr("name", name);
            if (const auto* s = std::get_if<std::string>(&value)) w.element("vt:lpwstr", *s);
            else if (const auto* n = std::get_if<double>(&value))
                w.element(
                    *n == std::floor(*n) && std::fabs(*n) < 2147483648.0 ? "vt:i4" : "vt:r8", text::numberToString(*n));
            else if (const auto* t = std::get_if<DateProperty>(&value))
                w.element("vt:filetime", Date::toIso8601(t->timestamp));
            else w.element("vt:bool", std::get<bool>(value) ? "true" : "false");
            w.close();
        }
        w.close();
        return w.take();
    }

    Workbook& workbook_;
    std::vector<std::string> linkIds_;
    const std::function<CellValue(const Cell&)>& result_;
    zip::ZipWriter zip_;
    StyleTable styles_;
    StringTable strings_;
    std::vector<std::pair<std::string, std::string>> types_;
    std::set<std::string> mediaExtensions_;
    std::vector<std::string> letters_;
    int mediaCount_ = 0;
    int chartCount_ = 0;
    bool hasVml_ = false;
    detail::Poll poll_;
};

}  // namespace

std::string XlsxWriter::saveToMemory() {
    const std::function<CellValue(const Cell&)> result = [this](const Cell& cell) { return resultOf(cell); };
    return Package(workbook_, result).build();
}

}  // namespace sharpexcel
