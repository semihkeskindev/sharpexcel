// HTML writer: lays the sheets out as tables together with their formatting.
#include <algorithm>
#include <map>
#include <vector>

#include "io/common.hpp"
#include "io/layout.hpp"
#include "sharpexcel/io.hpp"
#include "sharpexcel/range_set.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"

namespace sharpexcel {

namespace {

/// A font name that can be quoted safely in CSS. A name from a file may contain line breaks, quotes or "&#39",
/// which could break out of the style and add rules to the page.
std::string cssName(std::string_view name) {
    std::string out;
    for (char c : name.substr(0, 100)) {
        const auto u = static_cast<unsigned char>(c);
        if (u >= 0x80 || (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || c == ' ' ||
            c == '-' || c == '_' || c == '.' || c == ',')
            out += c;
    }
    return out;
}

/// A picture type browsers can show; empty for the others (EMF, TIFF...), which are skipped.
std::string_view imageType(const Drawing& d) {
    static constexpr std::string_view kTypes[] = {"png", "jpeg", "gif", "bmp", "webp"};
    const std::string found = io::imageExtension(d.data, "");
    for (std::string_view type : kTypes) {
        if (type == found) return type;
    }
    return {};
}

std::string escape(std::string_view s) {
    xml::Writer w;
    w.attr("x", s);  // attribute escaping is safe for text too
    std::string out = w.take();
    out = out.substr(4, out.size() - 5);
    return text::replaceAll(text::replaceAll(std::move(out), "&#10;", "<br>"), "&#9;", "&emsp;");
}

std::string escapeAttribute(std::string_view s) {
    xml::Writer w;
    w.attr("x", s);
    const std::string out = w.take();
    return out.substr(4, out.size() - 5);
}

/// Addresses such as "javascript:" are not turned into links.
bool isSafeUrl(std::string_view url) {
    const std::string lower = text::lower(text::trim(url));
    for (std::string_view scheme : {"http://", "https://", "mailto:", "ftp://", "tel:", "#"}) {
        if (text::startsWith(lower, scheme)) return true;
    }
    return lower.find(':') == std::string::npos;
}

std::string number(double v) { return text::numberToText(text::roundDecimal(v, 2)); }

class Page {
public:
    Page(Workbook& workbook, bool fragment, const std::function<CellValue(const Cell&)>& result)
        : workbook_(workbook), fragment_(fragment), result_(result) {}

    std::string build(int sheetIndex) {
        std::string body;
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            Worksheet& sheet = workbook_.getSheet(i);
            if (sheetIndex >= 0 ? static_cast<std::size_t>(sheetIndex) != i
                                : sheet.getSheetState() != SheetState::Visible)
                continue;
            if (!fragment_ && sheetIndex < 0) body += "<h2>" + escape(sheet.getTitle()) + "</h2>\n";
            table(body, sheet);
        }
        if (fragment_) return body;
        const std::string& title = workbook_.getProperties().title;
        std::string out = "<!DOCTYPE html>\n<html lang=\"" + escapeAttribute(workbook_.getFormatOptions().language) +
            "\">\n<head>\n<meta charset=\"utf-8\">\n";
        out +=
            "<title>" + escape(title.empty() ? workbook_.getActiveSheet().getTitle() : title) + "</title>\n<style>\n";
        out += "body{margin:16px;background:#fff;color:#000}\n";
        out += "table{border-collapse:collapse;table-layout:fixed;" +
            fontCss(workbook_.getStyleByIndex(0).font, false) + "}\n";
        out +=
            "td{padding:0 3px;overflow:hidden;vertical-align:bottom;white-space:pre}\ntable.g td{border:1px solid #d9d9d9}\n";
        out += ".n{text-align:right}.b{text-align:center}\n";
        for (const auto& [index, name] : classes_)
            out += "td." + name + "{" + css(workbook_.getStyleByIndex(index)) + "}\n";
        return out + "</style>\n</head>\n<body>\n" + body + "</body>\n</html>\n";
    }

private:
    std::string color(const Color& c, std::uint32_t automatic = 0xFF000000) const {
        return "#" + text::lower(text::hex(c.resolve(workbook_.theme.colors.data(), automatic) & 0xFFFFFF, 6));
    }

    std::string fontCss(const Font& f, bool onlyDifferences) const {
        static const Font kPlain;
        const Font& base = onlyDifferences ? workbook_.getStyleByIndex(0).font : kPlain;
        std::string out;
        if (!onlyDifferences || f.name != base.name) {
            out += "font-family:'" + cssName(f.name) + "',sans-serif;";
        }
        if (!onlyDifferences || f.size != base.size) out += "font-size:" + number(f.size) + "pt;";
        if (f.bold) out += "font-weight:bold;";
        if (f.italic) out += "font-style:italic;";
        if (f.underline != Underline::None || f.strikethrough) {
            out += "text-decoration:";
            if (f.underline != Underline::None) out += "underline";
            if (f.strikethrough) out += f.underline != Underline::None ? " line-through" : "line-through";
            out += ";";
        }
        if (!f.color.isAuto()) out += "color:" + color(f.color) + ";";
        if (f.superscript) out += "vertical-align:super;font-size:smaller;";
        if (f.subscript) out += "vertical-align:sub;font-size:smaller;";
        return out;
    }

    std::string css(const Style& s) const {
        std::string out = fontCss(s.font, true);
        if (s.fill.type == FillType::Solid) out += "background-color:" + color(s.fill.startColor, 0xFFFFFFFF) + ";";
        else if (s.fill.type == FillType::GradientLinear)
            out += "background:linear-gradient(" + number(s.fill.rotation + 90) + "deg," +
                color(s.fill.startColor, 0xFFFFFFFF) + "," + color(s.fill.endColor, 0xFFFFFFFF) + ");";
        else if (s.fill.type == FillType::GradientPath)
            out += "background:radial-gradient(" + color(s.fill.startColor, 0xFFFFFFFF) + "," +
                color(s.fill.endColor, 0xFFFFFFFF) + ");";
        else if (s.fill.type != FillType::None && !s.fill.endColor.isAuto())
            out += "background-color:" + color(s.fill.endColor, 0xFFFFFFFF) + ";";

        const auto border = [&](std::string_view side, const Border& b) {
            static constexpr std::string_view kCss[] = {"", "1px solid", "2px solid", "1px dashed", "1px dotted",
                "3px solid", "3px double", "1px dotted", "2px dashed", "1px dashed", "2px dashed", "1px dotted",
                "2px dotted", "2px dashed"};
            if (b.style == BorderStyle::None) return;
            out += "border-" + std::string(side) + ":" + std::string(kCss[static_cast<std::size_t>(b.style)]) + " " +
                color(b.color) + ";";
        };
        border("left", s.borders.left);
        border("right", s.borders.right);
        border("top", s.borders.top);
        border("bottom", s.borders.bottom);

        static constexpr std::string_view kHorizontal[] = {
            "", "left", "center", "right", "left", "justify", "center", "justify"};
        const std::string_view horizontal = kHorizontal[static_cast<std::size_t>(s.alignment.horizontal)];
        if (!horizontal.empty()) out += "text-align:" + std::string(horizontal) + ";";
        static constexpr std::string_view kVertical[] = {"top", "middle", "", "middle", "middle"};
        const std::string_view vertical = kVertical[static_cast<std::size_t>(s.alignment.vertical)];
        if (!vertical.empty()) out += "vertical-align:" + std::string(vertical) + ";";
        if (s.alignment.wrapText) out += "white-space:pre-wrap;overflow-wrap:anywhere;";
        if (s.alignment.indent > 0)
            out +=
                std::string(s.alignment.horizontal == HorizontalAlignment::Right ? "padding-right:" : "padding-left:") +
                std::to_string(3 + 9 * s.alignment.indent) + "px;";
        if (s.alignment.textRotation == 90 || s.alignment.textRotation == 255)
            out += "writing-mode:vertical-rl;transform:rotate(180deg);";
        else if (s.alignment.textRotation == -90) out += "writing-mode:vertical-rl;";
        return out;
    }

    std::string content(const Cell& cell, const CellValue& value, std::string& extra) const {
        if (value.isRichText()) {
            std::string out;
            for (const RichText::Run& run : value.richText().runs())
                out += run.font ? "<span style=\"" + escapeAttribute(fontCss(*run.font, true)) + "\">" +
                        escape(run.text) + "</span>"
                                : escape(run.text);
            return out;
        }
        const NumberFormat::Result shown =
            NumberFormat::format(value, cell.getStyle().numberFormat, workbook_.getFormatOptions());
        if (shown.color) extra += "color:" + color(*shown.color) + ";";
        return escape(shown.text);
    }

    struct Merge {
        CellAddress anchor;                    ///< the cell that holds the value (may be in a hidden row/column)
        std::ptrdiff_t columns = 1, rows = 1;  ///< number of visible columns and rows
    };

    void table(std::string& out, Worksheet& sheet) {
        sheet.calculateColumnWidths();
        CellRange area = sheet.calculateWorksheetDimension();
        area.first = {1, 1};
        std::vector<CellRange> merged;
        for (const CellRange& range : sheet.getMergedCells()) {
            if (range.cellCount() > 200000) continue;
            merged.push_back(range);
            area.last.column = std::max(area.last.column, range.last.column);
            area.last.row = std::max(area.last.row, range.last.row);
        }
        detail::RangeSet covered;
        covered.assign(std::move(merged));
        const io::Grid grid(sheet);
        std::multimap<CellAddress, const Drawing*> images;
        for (const Drawing& d : sheet.getDrawings()) {
            images.emplace(d.anchor, &d);
            // The table extends to where the picture ends; otherwise the picture would cover the content after
            // it.
            const io::GridPoint end =
                grid.advance({d.anchor.column, d.anchor.row, d.offsetX, d.offsetY}, d.width, d.height);
            area.last.column = std::max(area.last.column, std::min(end.column, d.anchor.column + 100));
            area.last.row = std::max(area.last.row, std::min(end.row, d.anchor.row + 500));
        }
        io::requireDenseArea(sheet, area.last.row, area.last.column, 20000000);

        // Hidden rows and columns are not written at all; merges shrink to the visible part.
        std::vector<std::uint32_t> visibleColumns, visibleRows;
        int total = 0;
        std::string columns;
        for (std::uint32_t c = 1; c <= area.last.column; ++c) {
            const int width = grid.columnWidth(c);
            if (width == 0) continue;
            visibleColumns.push_back(c);
            total += width;
            columns += "<col style=\"width:" + std::to_string(width) + "px\">";
        }
        for (std::uint32_t r = 1; r <= area.last.row; ++r) {
            const auto dimension = sheet.getRowDimensions().find(r);
            if (dimension == sheet.getRowDimensions().end() || dimension->second.visible) visibleRows.push_back(r);
        }
        const auto countIn = [](const std::vector<std::uint32_t>& visible, std::uint32_t from, std::uint32_t to) {
            return std::upper_bound(visible.begin(), visible.end(), to) -
                std::lower_bound(visible.begin(), visible.end(), from);
        };
        std::map<CellAddress, Merge> merges;
        for (const CellRange& range : covered.items()) {
            const auto c = std::lower_bound(visibleColumns.begin(), visibleColumns.end(), range.first.column);
            const auto r = std::lower_bound(visibleRows.begin(), visibleRows.end(), range.first.row);
            if (c == visibleColumns.end() || *c > range.last.column || r == visibleRows.end() || *r > range.last.row)
                continue;
            merges[{*c, *r}] = {range.first, countIn(visibleColumns, range.first.column, range.last.column),
                countIn(visibleRows, range.first.row, range.last.row)};
        }
        detail::Poll poll;
        out += std::string("<table") + (sheet.showGridlines && !fragment_ ? " class=\"g\"" : "") +
            (sheet.rightToLeft ? " dir=\"rtl\"" : "") + " style=\"width:" + std::to_string(total) +
            "px\">\n<colgroup>" + columns + "</colgroup>\n";
        for (const std::uint32_t r : visibleRows) {
            out += "<tr style=\"height:" + std::to_string(grid.rowHeight(r)) + "px\">";
            for (const std::uint32_t c : visibleColumns) {
                poll();
                const CellAddress at{c, r};
                if (!covered.find(at) || merges.count(at)) cell(out, sheet, at, merges, images);
            }
            out += "</tr>\n";
        }
        out += "</table>\n";
    }

    void cell(std::string& out, const Worksheet& sheet, CellAddress at, const std::map<CellAddress, Merge>& merges,
        const std::multimap<CellAddress, const Drawing*>& images) {
        std::string attributes, extra, html, names;
        if (const auto merge = merges.find(at); merge != merges.end()) {
            if (merge->second.columns > 1) attributes += " colspan=\"" + std::to_string(merge->second.columns) + "\"";
            if (merge->second.rows > 1) attributes += " rowspan=\"" + std::to_string(merge->second.rows) + "\"";
            at = merge->second.anchor;
        }
        const Cell* cell = sheet.findCell(at);
        const std::uint32_t styleIndex = sheet.getEffectiveStyleIndex(at);
        if (cell) {
            const CellValue value = result_(*cell);
            html = content(*cell, value, extra);
            if (cell->getStyle().alignment.horizontal == HorizontalAlignment::General) {
                if (value.isNumber()) names = "n";
                else if (value.isBoolean() || value.isError()) names = "b";
                if (fragment_ && !names.empty()) extra += names == "n" ? "text-align:right;" : "text-align:center;";
            }
        }
        if (const auto link = sheet.getHyperlinks().find(at); link != sheet.getHyperlinks().end() && !html.empty()) {
            const std::string url = link->second.url;
            if (!link->second.isInternal() && isSafeUrl(url))
                html = "<a href=\"" + escapeAttribute(url) + "\">" + html + "</a>";
        }
        if (const auto comment = sheet.getComments().find(at); comment != sheet.getComments().end())
            attributes += " title=\"" + escapeAttribute(comment->second.text.plainText()) + "\"";
        const auto [first, last] = images.equal_range(at);
        for (auto it = first; it != last; ++it) {
            const Drawing& d = *it->second;
            const std::string_view type = imageType(d);
            if (type.empty()) continue;
            html += "<div style=\"position:relative;height:0\"><img alt=\"" +
                escapeAttribute(d.description.empty() ? d.name : d.description) +
                "\" style=\"position:absolute;left:" + std::to_string(d.offsetX) +
                "px;top:" + std::to_string(d.offsetY) + "px;width:" + std::to_string(d.width) +
                "px;height:" + std::to_string(d.height) + "px\" src=\"data:image/" + std::string(type) + ";base64," +
                text::base64(d.data) + "\"></div>";
            extra += "overflow:visible;";
        }
        if (styleIndex != 0) {
            if (fragment_) {
                extra = css(workbook_.getStyleByIndex(styleIndex)) + extra;
            } else {
                const auto [it, added] = classes_.try_emplace(styleIndex);
                if (added) it->second = "s" + std::to_string(classes_.size());
                names += (names.empty() ? "" : " ") + it->second;
            }
        }
        if (!names.empty() && !fragment_) attributes += " class=\"" + names + "\"";
        if (!extra.empty()) attributes += " style=\"" + escapeAttribute(extra) + "\"";
        out += "<td" + attributes + ">" + html + "</td>";
    }

    Workbook& workbook_;
    bool fragment_;
    const std::function<CellValue(const Cell&)>& result_;
    std::map<std::uint32_t, std::string> classes_;
};

}  // namespace

std::string HtmlWriter::saveToMemory() {
    if (sheetIndex_ >= 0) workbook_.getSheet(static_cast<std::size_t>(sheetIndex_));
    const std::function<CellValue(const Cell&)> result = [this](const Cell& cell) { return resultOf(cell); };
    return Page(workbook_, fragment_, result).build(sheetIndex_);
}

}  // namespace sharpexcel
