// Writer for OpenDocument spreadsheets (.ods).
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "core/format_code.hpp"
#include "core/text_width.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "io/ods_formula.hpp"
#include "locale/locale.hpp"
#include "sharpexcel/datetime.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"
#include "util/zip.hpp"

namespace sharpexcel {

namespace {

constexpr std::pair<std::string_view, std::string_view> kNamespaces[] = {
    {"xmlns:office", "urn:oasis:names:tc:opendocument:xmlns:office:1.0"},
    {"xmlns:style", "urn:oasis:names:tc:opendocument:xmlns:style:1.0"},
    {"xmlns:text", "urn:oasis:names:tc:opendocument:xmlns:text:1.0"},
    {"xmlns:table", "urn:oasis:names:tc:opendocument:xmlns:table:1.0"},
    {"xmlns:draw", "urn:oasis:names:tc:opendocument:xmlns:drawing:1.0"},
    {"xmlns:fo", "urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0"},
    {"xmlns:xlink", "http://www.w3.org/1999/xlink"}, {"xmlns:dc", "http://purl.org/dc/elements/1.1/"},
    {"xmlns:meta", "urn:oasis:names:tc:opendocument:xmlns:meta:1.0"},
    {"xmlns:number", "urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0"},
    {"xmlns:svg", "urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0"},
    {"xmlns:config", "urn:oasis:names:tc:opendocument:xmlns:config:1.0"},
    {"xmlns:of", "urn:oasis:names:tc:opendocument:xmlns:of:1.2"}, {"xmlns:ooo", "http://openoffice.org/2004/office"},
    // Attributes that OpenDocument has only had since version 1.3. Older versions of Excel do not open files of that
    // version, so they are written the way LibreOffice extends version 1.2.
    {"xmlns:loext", "urn:org:documentfoundation:names:experimental:office:xmlns:loext:1.0"}};

xml::Writer& openRoot(xml::Writer& w, std::string_view name) {
    w.declaration();
    w.open(name);
    for (const auto& [prefix, uri] : kNamespaces) w.attr(prefix, uri);
    return w.attr("office:version", "1.2");
}

std::string inches(double pixels) { return text::numberToText(text::roundDecimal(pixels / 96, 4)) + "in"; }

/// The parts of a number format. Texts that follow each other have to be a single element.
class FormatParts {
public:
    explicit FormatParts(xml::Writer& w) : w_(w) {}
    void text(const std::string& s) { pending_ += s; }
    xml::Writer& open(std::string_view element) {
        flush();
        return w_.open(element);
    }
    void flush() {
        if (!pending_.empty()) w_.element("number:text", pending_);
        pending_.clear();
    }

private:
    xml::Writer& w_;
    std::string pending_;
};

class OdsPackage {
public:
    OdsPackage(Workbook& workbook, const std::function<CellValue(const Cell&)>& result)
        : workbook_(workbook), result_(result), display_(workbook.getFormatOptions()) {
        display_.phpStyle = false;
    }

    std::string build() {
        zip::ZipWriter zip;
        // The first entry must be "mimetype", uncompressed, so that the file type can be recognized from the
        // start.
        zip.add("mimetype", "application/vnd.oasis.opendocument.spreadsheet", false);

        xml::Writer body;
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) table(body, workbook_.getSheet(i));
        names(body);

        // Styles have to come before the body but only emerge while the body is being written; so the body is
        // collected in memory and then streamed to the archive.
        zip.begin("content.xml");
        {
            const std::string tables = body.take();
            xml::Writer content([&](std::string_view part) { zip.write(part); });
            openRoot(content, "office:document-content");
            content.open("office:automatic-styles").raw(styles_.take()).close();
            content.open("office:body").open("office:spreadsheet").raw("").flush();
            zip.write(tables);
            content.close().close().close().flush();
        }
        zip.end();
        zip.add("styles.xml", stylesXml());
        zip.add("meta.xml", metaXml());
        zip.add("settings.xml", settingsXml());
        for (std::size_t i = 0; i < pictures_.size(); ++i)
            zip.add(pictures_[i].first, pictures_[i].second->data, false);
        zip.add("META-INF/manifest.xml", manifestXml());
        return zip.finish();
    }

private:
    std::string color(const Color& c, std::uint32_t automatic = 0xFF000000) const {
        return "#" + text::lower(text::hex(c.resolve(workbook_.theme.colors.data(), automatic) & 0xFFFFFF, 6));
    }

    // --- Number formats ---

    /// Creates a data style for an Excel code and returns its name; empty for "General".
    std::string dataStyle(const std::string& code) {
        if (code.empty() || text::iequals(code, "General")) return "";
        const auto known = dataStyles_.find(code);
        if (known != dataStyles_.end()) return known->second;
        const std::string name = "N" + std::to_string(dataStyles_.size() + 100);
        const auto format = format::parseFormat(code);
        std::vector<const format::Section*> numeric;
        const format::Section* textual = nullptr;
        for (const format::Section& s : format->sections) {
            if (s.kind == format::Kind::Text || numeric.size() == 3) textual = &s;
            else numeric.push_back(&s);
        }
        // The section for text is the main style, or else the last one for numbers; the others are attached to it
        // with a condition (style:map).
        const std::size_t mapped = textual ? numeric.size() : numeric.size() - 1;
        std::vector<std::pair<std::string, std::string>> maps;
        for (std::size_t i = 0; i < mapped; ++i) {
            const std::string part = name + "P" + std::to_string(i);
            section(part, *numeric[i], {}, false);
            std::string condition;
            if (!numeric[i]->condition.empty())
                condition = "value()" + text::replaceAll(numeric[i]->condition, "<>", "!=") +
                    text::numberToString(numeric[i]->limit);
            else if (numeric.size() == 1) condition = ods::kEveryNumber;
            else if (i == 0) condition = numeric.size() == 2 ? "value()>=0" : "value()>0";
            else condition = i == 1 ? "value()<0" : "value()=0";
            maps.emplace_back(condition, part);
        }
        section(name, textual ? *textual : *numeric.back(), maps, textual != nullptr);
        dataStyles_.emplace(code, name);
        return name;
    }

    void section(const std::string& name, const format::Section& s,
        const std::vector<std::pair<std::string, std::string>>& maps, bool forText) {
        using format::Kind;
        using format::T;
        xml::Writer& w = styles_;
        const std::string_view element = s.kind == Kind::Date ? (hasDate(s) ? "number:date-style" : "number:time-style")
            : forText                                         ? "number:text-style"
            : s.percent > 0                                   ? "number:percentage-style"
                                                              : "number:number-style";
        w.open(element).attr("style:name", name);
        // The language is that of the names of months and days; in "[$€-407]" it does not change the numbers.
        const detail::Locale* locale = s.kind == Kind::Date ? detail::findLocale(s.language) : nullptr;
        if (locale) {
            // LibreOffice ignores a language without a country.
            w.attr("number:language", locale->code.substr(0, locale->code.find('-')))
                .attr("number:country", locale->country);
        }
        bool elapsed = false;
        for (const format::Token& t : s.tokens) elapsed |= t.type >= T::ElapsedHour;
        if (elapsed) w.attr("number:truncate-on-overflow", "false");
        if (s.color) w.open("style:text-properties").attr("fo:color", color(*s.color)).close();
        FormatParts parts(w);
        if (std::all_of(s.tokens.begin(), s.tokens.end(),
                [](const format::Token& t) { return t.type == T::Literal && t.text.empty(); }))
            w.open("number:text").close();  // nothing is displayed

        if (s.kind == Kind::Date) {
            for (std::size_t i = 0; i < s.tokens.size(); ++i) {
                const format::Token& t = s.tokens[i];
                const auto part = [&](std::string_view tag, bool isLong, bool textual = false) {
                    parts.open(tag);
                    if (isLong) w.attr("number:style", "long");
                    if (textual) w.attr("number:textual", "true");
                    w.close();
                };
                switch (t.type) {
                    case T::Literal: parts.text(t.text); break;
                    case T::Year: part("number:year", t.count > 2); break;
                    case T::Month: part("number:month", t.count == 2 || t.count == 4, t.count > 2); break;
                    case T::Day:
                        if (t.count > 2) part("number:day-of-week", t.count > 3);
                        else part("number:day", t.count == 2);
                        break;
                    case T::Hour:
                    case T::ElapsedHour: part("number:hours", t.count > 1); break;
                    case T::Minute:
                    case T::ElapsedMinute: part("number:minutes", t.count > 1); break;
                    case T::Second:
                    case T::ElapsedSecond:
                        parts.open("number:seconds");
                        if (t.count > 1) w.attr("number:style", "long");
                        if (i + 1 < s.tokens.size() && s.tokens[i + 1].type == T::Fraction)
                            w.attr("number:decimal-places", s.tokens[i + 1].count);
                        w.close();
                        break;
                    case T::AmPm: parts.open("number:am-pm").close(); break;
                    default: break;
                }
            }
        } else if (s.kind == Kind::Text) {
            for (const format::Token& t : s.tokens) {
                if (t.type == T::TextPlaceholder) parts.open("number:text-content").close();
                else parts.text(t.text);
            }
        } else if (s.kind == Kind::Literal || s.kind == Kind::General) {
            for (const format::Token& t : s.tokens) {
                if (t.type == T::General) parts.open("number:number").attr("number:min-integer-digits", 1).close();
                else parts.text(t.text);
            }
        } else {
            digits(s, parts);
        }
        parts.flush();
        for (const auto& [condition, target] : maps)
            w.open("style:map").attr("style:condition", condition).attr("style:apply-style-name", target).close();
        w.close();
    }

    static bool hasDate(const format::Section& s) {
        return std::any_of(s.tokens.begin(), s.tokens.end(), [](const format::Token& t) {
            return t.type == format::T::Year || t.type == format::T::Month || t.type == format::T::Day;
        });
    }

    void digits(const format::Section& s, FormatParts& out) {
        using format::T;
        xml::Writer& w = styles_;
        const std::vector<format::Token>& tokens = s.tokens;
        const auto isDigit = [&](std::size_t i) { return format::isDigitToken(tokens[i].type); };
        std::size_t first = 0;
        while (!isDigit(first) && tokens[first].type != T::Point) ++first;
        for (std::size_t i = 0; i < first; ++i) out.text(tokens[i].text);
        std::size_t end = first;  // the token after the number
        if (s.kind == format::Kind::Fraction) {
            const format::FractionParts parts = format::fractionParts(s);
            out.open("number:fraction");
            if (parts.hasInteger) {
                int whole = 0;
                for (std::size_t i = first; i < parts.numerator; ++i) whole += tokens[i].type == T::Zero;
                w.attr("number:min-integer-digits", whole);
            }
            w.attr("number:min-numerator-digits", parts.slash - parts.numerator);
            if (parts.fixed.empty()) w.attr("number:min-denominator-digits", std::max(parts.slots, 1));
            else w.attr("number:denominator-value", parts.fixed);
            w.close();
            out.text(parts.rest);
            end = parts.end;
        } else {
            // Digits before the point and after it; zeros are always displayed.
            int integer = 0, whole = 0, places = 0, required = 0, exponent = 0;
            bool blank = false;  // "0.??": spaces instead of the digits that are not displayed
            std::size_t point = tokens.size(), exponentAt = tokens.size();
            for (std::size_t i = first; i < tokens.size(); ++i) {
                if (tokens[i].type == T::Point) point = i;
                if (tokens[i].type == T::Exponent) exponentAt = i;
                if (isDigit(i) || i == point || i == exponentAt) end = i + 1;
                if (!isDigit(i)) continue;
                const bool zero = tokens[i].type == T::Zero;
                if (i > exponentAt) {
                    ++exponent;
                } else if (i > point) {
                    ++places;
                    if (zero) required = places;
                    blank |= tokens[i].type == T::Question;
                } else {
                    ++integer;
                    whole += zero;
                }
            }
            const bool scientific = s.kind == format::Kind::Scientific;
            out.open(scientific ? "number:scientific-number" : "number:number")
                .attr("number:decimal-places", places)
                .attr("number:min-integer-digits", whole);
            if (required < places)
                w.attr("loext:min-decimal-places", required).attr("number:decimal-replacement", blank ? " " : "");
            if (scientific) {
                w.attr("number:min-exponent-digits", exponent);
                if (integer > std::max(whole, 1)) w.attr("loext:exponent-interval", integer);
                if (tokens[exponentAt].text.back() == '-') w.attr("loext:forced-exponent-sign", "false");
            } else {
                if (s.grouping) w.attr("number:grouping", "true");
                if (s.thousandScale > 0) w.attr("number:display-factor", std::pow(1000.0, s.thousandScale));
                // Text between the digits, as in "000-00-0000"
                for (std::size_t i = first; i < std::min(point, end); ++i) {
                    if (isDigit(i)) --integer;
                    else if (!tokens[i].text.empty())
                        w.open("number:embedded-text").attr("number:position", integer).text(tokens[i].text).close();
                }
            }
            w.close();
        }
        for (std::size_t i = end; i < tokens.size(); ++i) out.text(tokens[i].text);
    }

    // --- Cell, row and column styles ------

    std::string cellStyle(std::uint32_t index) {
        if (index == 0) return "Default";
        const auto known = cellStyles_.find(index);
        if (known != cellStyles_.end()) return known->second;
        const Style& s = workbook_.getStyleByIndex(index);
        const std::string format = dataStyle(s.numberFormat);
        const std::string name = "ce" + std::to_string(cellStyles_.size() + 1);
        cellStyles_.emplace(index, name);
        styles_.open("style:style")
            .attr("style:name", name)
            .attr("style:family", "table-cell")
            .attr("style:parent-style-name", "Default");
        if (!format.empty()) styles_.attr("style:data-style-name", format);
        cellProperties(styles_, s, false);
        styles_.close();
        return name;
    }

    void cellProperties(xml::Writer& w, const Style& s, bool isDefault) const {
        w.open("style:table-cell-properties");
        if (s.fill.type != FillType::None) {
            const Color& c =
                s.fill.type == FillType::Solid || s.fill.endColor.isAuto() ? s.fill.startColor : s.fill.endColor;
            w.attr("fo:background-color", color(c, 0xFFFFFFFF));
        }
        const auto border = [&](std::string_view attribute, const Border& b) {
            static constexpr std::string_view kStyles[] = {"", "0.75pt solid", "1.5pt solid", "0.75pt dashed",
                "0.75pt dotted", "2.5pt solid", "2.5pt double", "0.05pt solid", "1.5pt dashed", "0.75pt dash-dot",
                "1.5pt dash-dot", "0.75pt dash-dot-dot", "1.5pt dash-dot-dot", "1.5pt dash-dot"};
            if (b.style != BorderStyle::None)
                w.attr(attribute, std::string(kStyles[static_cast<std::size_t>(b.style)]) + " " + color(b.color));
        };
        border("fo:border-left", s.borders.left);
        border("fo:border-right", s.borders.right);
        border("fo:border-top", s.borders.top);
        border("fo:border-bottom", s.borders.bottom);
        if (s.borders.diagonalUp) border("style:diagonal-bl-tr", s.borders.diagonal);
        if (s.borders.diagonalDown) border("style:diagonal-tl-br", s.borders.diagonal);
        const Alignment& a = s.alignment;
        static constexpr std::string_view kVertical[] = {"top", "middle", "bottom", "middle", "middle"};
        if (a.vertical != VerticalAlignment::Bottom || isDefault)
            w.attr("style:vertical-align", kVertical[static_cast<std::size_t>(a.vertical)]);
        if (a.wrapText) w.attr("fo:wrap-option", "wrap");
        if (a.shrinkToFit) w.attr("style:shrink-to-fit", "true");
        if (a.textRotation == 255) w.attr("style:direction", "ttb");
        else if (a.textRotation != 0) w.attr("style:rotation-angle", (a.textRotation + 360) % 360);
        if (a.horizontal != HorizontalAlignment::General)
            w.attr("style:text-align-source", "fix")
                .attr("style:repeat-content", a.horizontal == HorizontalAlignment::Fill ? "true" : "false");
        if (!s.protection.locked || s.protection.hidden)
            w.attr("style:cell-protect",
                !s.protection.locked ? (s.protection.hidden ? "formula-hidden" : "none") : "protected formula-hidden");
        w.close();
        static constexpr std::string_view kHorizontal[] = {
            "", "start", "center", "end", "start", "justify", "center", "justify"};
        if (a.horizontal != HorizontalAlignment::General) {
            w.open("style:paragraph-properties")
                .attr("fo:text-align", kHorizontal[static_cast<std::size_t>(a.horizontal)]);
            if (a.indent > 0) w.attr("fo:margin-left", inches(a.indent * 9));
            w.close();
        }
        textProperties(w, s.font, isDefault);
    }

    void textProperties(xml::Writer& w, const Font& f, bool isDefault) const {
        const Font& base = workbook_.getStyleByIndex(0).font;
        w.open("style:text-properties");
        if (isDefault || f.name != base.name)
            w.attr("fo:font-family", f.name)
                .attr("style:font-family-asian", f.name)
                .attr("style:font-family-complex", f.name);
        if (isDefault || f.size != base.size) {
            const std::string size = text::numberToText(f.size) + "pt";
            w.attr("fo:font-size", size).attr("style:font-size-asian", size).attr("style:font-size-complex", size);
        }
        if (f.bold != base.bold || (isDefault && f.bold))
            w.attr("fo:font-weight", f.bold ? "bold" : "normal")
                .attr("style:font-weight-asian", f.bold ? "bold" : "normal");
        if (f.italic != base.italic || (isDefault && f.italic))
            w.attr("fo:font-style", f.italic ? "italic" : "normal")
                .attr("style:font-style-asian", f.italic ? "italic" : "normal");
        if (f.underline != Underline::None) {
            w.attr("style:text-underline-style", "solid")
                .attr("style:text-underline-width", "auto")
                .attr("style:text-underline-color", "font-color");
            if (f.underline == Underline::Double || f.underline == Underline::DoubleAccounting)
                w.attr("style:text-underline-type", "double");
        }
        if (f.strikethrough) w.attr("style:text-line-through-style", "solid");
        if (!f.color.isAuto()) w.attr("fo:color", color(f.color));
        if (f.superscript) w.attr("style:text-position", "super 58%");
        else if (f.subscript) w.attr("style:text-position", "sub 58%");
        w.close();
    }

    /// Column/row/text styles with the same properties are merged under one name.
    template <class F>
    std::string shared(std::string_view prefix, std::string_view family, const F& write) {
        xml::Writer w;
        write(w);
        const std::string properties = w.take();
        const auto [it, added] = sharedStyles_.try_emplace(std::string(family) + properties);
        if (added) {
            it->second = std::string(prefix) + std::to_string(sharedStyles_.size());
            styles_.open("style:style")
                .attr("style:name", it->second)
                .attr("style:family", family)
                .raw(properties)
                .close();
        }
        return it->second;
    }

    // --- Sheet ---

    void table(xml::Writer& w, Worksheet& sheet) {
        sheet.calculateColumnWidths();
        const bool visible = sheet.getSheetState() == SheetState::Visible;
        const std::string style = shared("ta", "table", [&](xml::Writer& p) {
            p.open("style:table-properties")
                .attr("table:display", visible ? "true" : "false")
                .attr("style:writing-mode", sheet.rightToLeft ? "rl-tb" : "lr-tb")
                .close();
        });
        w.open("table:table").attr("table:name", sheet.getTitle()).attr("table:style-name", style);
        if (!sheet.getPageSetup().printArea.empty()) {
            std::string ranges;
            for (const CellRange& r : sheet.getPageSetup().printArea)
                ranges += (ranges.empty() ? "" : " ") + address(sheet, r);
            w.attr("table:print-ranges", ranges);
        }

        CellRange used = sheet.calculateWorksheetDimension();
        const auto extend = [&](CellAddress to) {
            used.last = {std::max(used.last.column, to.column), std::max(used.last.row, to.row)};
        };
        std::vector<CellRange> merges;
        for (const CellRange& r : sheet.getMergedCells()) {
            if (r.cellCount() > 200000) continue;
            merges.push_back(r);
            extend(r.last);
        }
        std::sort(
            merges.begin(), merges.end(), [](const CellRange& x, const CellRange& y) { return x.first < y.first; });
        for (const auto& [cell, comment] : sheet.getComments()) extend(cell);
        std::multimap<CellAddress, const Drawing*> drawings;
        for (const Drawing& d : sheet.getDrawings()) {
            drawings.emplace(d.anchor, &d);
            extend(d.anchor);
        }
        columns(w, sheet, used.last.column);

        // Rows that have to be written; the gaps between them take a single element with a repeat count.
        std::uint32_t lastRow = used.last.row;
        if (!sheet.getRowDimensions().empty()) lastRow = std::max(lastRow, sheet.getRowDimensions().rbegin()->first);
        std::vector<bool> needed(static_cast<std::size_t>(lastRow) + 1);
        std::vector<std::int32_t> change(static_cast<std::size_t>(lastRow) + 2);
        for (const CellRange& r : merges) {
            ++change[r.first.row];
            --change[r.last.row + 1];
        }
        std::int32_t open = 0;
        for (std::uint32_t row = 1; row <= lastRow; ++row) {
            open += change[row];
            needed[row] = open > 0;
        }
        for (const auto& [cell, d] : drawings) needed[cell.row] = true;
        for (const auto& [cell, c] : sheet.getComments()) needed[cell.row] = true;
        for (const auto& [row, d] : sheet.getRowDimensions()) needed[row] = true;
        for (const auto& row : sheet.rows()) needed[row.getRowIndex()] = true;

        const io::Grid grid(sheet);
        std::map<std::uint32_t, CellRange> active;  // merges that pass through that row, by their first column
        auto merge = merges.begin();
        std::uint32_t emptyFrom = 1;
        for (std::uint32_t row = 1; row <= lastRow; ++row) {
            if (!needed[row]) continue;
            if (emptyFrom < row)
                w.open("table:table-row")
                    .attr("table:number-rows-repeated", row - emptyFrom)
                    .open("table:table-cell")
                    .close()
                    .close();
            for (auto it = active.begin(); it != active.end();)
                it = it->second.last.row < row ? active.erase(it) : std::next(it);
            for (; merge != merges.end() && merge->first.row <= row; ++merge) active[merge->first.column] = *merge;
            this->row(w, sheet, grid, row, used.last.column, active, drawings);
            emptyFrom = row + 1;
        }
        if (emptyFrom == 1) w.open("table:table-row").open("table:table-cell").close().close();
        w.close();
    }

    void columns(xml::Writer& w, const Worksheet& sheet, std::uint32_t last) {
        const auto describe = [&](std::uint32_t c) {
            const auto it = sheet.getColumnDimensions().find(c);
            const bool visible = it == sheet.getColumnDimensions().end() || it->second.visible;
            double width = sheet.defaultColumnWidth > 0 ? sheet.defaultColumnWidth : 9.140625;
            if (it != sheet.getColumnDimensions().end() && it->second.width >= 0) width = it->second.width;
            const double pixels = width * detail::maxDigitWidth(workbook_.getStyleByIndex(0).font);
            const std::uint32_t style = it == sheet.getColumnDimensions().end() ? 0 : it->second.styleIndex;
            return std::tuple(pixels, visible, style);
        };
        if (!sheet.getColumnDimensions().empty()) last = std::max(last, sheet.getColumnDimensions().rbegin()->first);
        for (std::uint32_t c = 1; c <= last;) {
            const auto description = describe(c);
            std::uint32_t end = c + 1;
            while (end <= last && describe(end) == description) ++end;
            const auto& [pixels, visible, style] = description;
            const double width = pixels;
            const std::string name = shared("co", "table-column", [&](xml::Writer& p) {
                p.open("style:table-column-properties");
                if (width > 0) p.attr("style:column-width", inches(width));
                p.close();
            });
            w.open("table:table-column").attr("table:style-name", name);
            if (end - c > 1) w.attr("table:number-columns-repeated", end - c);
            if (!visible || width <= 0) w.attr("table:visibility", "collapse");  // a width of 0 is not allowed
            w.attr("table:default-cell-style-name", cellStyle(style)).close();
            c = end;
        }
    }

    void row(xml::Writer& w, const Worksheet& sheet, const io::Grid& grid, std::uint32_t row, std::uint32_t last,
        const std::map<std::uint32_t, CellRange>& merges, const std::multimap<CellAddress, const Drawing*>& drawings) {
        const auto it = sheet.getRowDimensions().find(row);
        const RowDimension* d = it == sheet.getRowDimensions().end() ? nullptr : &it->second;
        const bool custom = d && d->height >= 0;
        const double points = custom ? d->height : io::defaultRowPoints(sheet);
        const std::string name = shared("ro", "table-row", [&](xml::Writer& p) {
            p.open("style:table-row-properties");
            if (points > 0) p.attr("style:row-height", text::numberToText(points) + "pt");
            p.attr("style:use-optimal-row-height", custom ? "false" : "true").close();
        });
        w.open("table:table-row").attr("table:style-name", name);
        if ((d && !d->visible) || points <= 0) w.attr("table:visibility", "collapse");

        // Columns that need an element of their own, and the edges of merges. All cells between two edges are
        // the same, so the 16,384 columns are not visited one by one.
        const CellAddress begin{1, row}, end{1, row + 1};
        std::map<std::uint32_t, bool> stops;  // true: there is a cell to write in this column
        for (const auto& line : sheet.rows(row, row)) {
            for (const Cell& cell : line) stops[cell.getColumn()] = true;
        }
        for (auto c = sheet.getComments().lower_bound(begin); c != sheet.getComments().end() && c->first < end; ++c)
            stops[c->first.column] = true;
        for (auto p = drawings.lower_bound(begin); p != drawings.end() && p->first < end; ++p)
            stops[p->first.column] = true;
        for (const auto& [column, range] : merges) {
            if (range.first.row == row) stops[column] = true;
            else stops.try_emplace(column, false);
            stops.try_emplace(range.last.column + 1, false);
        }
        const auto covering = [&](std::uint32_t column) -> const CellRange* {
            const auto next = merges.upper_bound(column);
            if (next == merges.begin()) return nullptr;
            const CellRange& range = std::prev(next)->second;
            return range.last.column >= column && range.first != CellAddress{column, row} ? &range : nullptr;
        };
        const std::uint32_t rowStyle = d ? d->styleIndex : 0;
        const auto fill = [&](std::uint32_t from, std::uint32_t to) {
            if (from > to) return;
            // If no style is written, the default cell style of the column applies.
            w.open(covering(from) ? "table:covered-table-cell" : "table:table-cell");
            if (rowStyle != 0) w.attr("table:style-name", cellStyle(rowStyle));
            if (to > from) w.attr("table:number-columns-repeated", to - from + 1);
            w.close();
        };
        std::uint32_t at = 1;
        for (const auto& [column, own] : stops) {
            if (column > last) break;
            fill(at, column - 1);
            at = column;
            if (!own) continue;
            poll_();
            const CellAddress address{column, row};
            const auto merge = merges.find(column);
            const bool anchor = merge != merges.end() && merge->second.first == address;
            cell(w, sheet, grid, address, sheet.findCell(address), covering(column) != nullptr,
                anchor ? &merge->second : nullptr, drawings);
            at = column + 1;
        }
        fill(at, last);
        w.close();
    }

    void cell(xml::Writer& w, const Worksheet& sheet, const io::Grid& grid, CellAddress at, const Cell* cell,
        bool isCovered, const CellRange* merge, const std::multimap<CellAddress, const Drawing*>& drawings) {
        const std::uint32_t style = sheet.getEffectiveStyleIndex(at);
        w.open(isCovered ? "table:covered-table-cell" : "table:table-cell").attr("table:style-name", cellStyle(style));
        if (merge)
            w.attr("table:number-columns-spanned", merge->columnCount())
                .attr("table:number-rows-spanned", merge->rowCount());
        const CellValue value = cell ? result_(*cell) : CellValue();
        const std::string& code = workbook_.getStyleByIndex(style).numberFormat;
        if (cell && cell->isFormula()) {
            io::requireBalanced(*cell);
            const Formula& f = cell->getValue().formula();
            const std::string formula = ods::toOpenFormula(f.text);
            if (!formula.empty())
                w.attr("table:formula", formula);  // only the result is written if there is no counterpart
            if (f.arrayRange && !formula.empty())
                w.attr("table:number-matrix-columns-spanned", f.arrayRange->columnCount())
                    .attr("table:number-matrix-rows-spanned", f.arrayRange->rowCount());
        } else if (value.isError()) {
            w.attr("table:formula",
                "of:=" + std::string(errorText(value.error())));  // there is no separate type for a constant error
        }
        switch (value.type()) {
            case DataType::Number: numberValue(w, value.number(), code); break;
            case DataType::Boolean:
                w.attr("office:value-type", "boolean").attr("office:boolean-value", value.boolean() ? "true" : "false");
                break;
            case DataType::Error: w.attr("office:value-type", "string").attr("office:string-value", ""); break;
            case DataType::String:
            case DataType::RichText: w.attr("office:value-type", "string"); break;
            default: break;
        }
        if (const auto comment = sheet.getComments().find(at); comment != sheet.getComments().end()) {
            w.open("office:annotation")
                .attr("office:display", comment->second.visible ? "true" : "false")
                .attr("svg:width", inches(comment->second.width))
                .attr("svg:height", inches(comment->second.height));
            if (!comment->second.author.empty()) w.element("dc:creator", comment->second.author);
            paragraphs(w, comment->second.text, "");
            w.close();
        }
        if (!value.isNull()) {
            std::string link;
            if (const auto it = sheet.getHyperlinks().find(at); it != sheet.getHyperlinks().end()) {
                link = it->second.url;
                if (it->second.isInternal()) {
                    const auto [target, range] = splitSheetReference(link.substr(8));
                    link = "#" + (target.empty() ? "" : quoteSheetName(target) + ".") + range;
                }
            }
            if (value.isRichText()) paragraphs(w, value.richText(), link);
            else
                paragraphs(w,
                    RichText(value.isString() ? value.string() : NumberFormat::format(value, code, display_).text),
                    link);
        }
        const auto [first, end] = drawings.equal_range(at);
        for (auto it = first; it != end; ++it) picture(w, sheet, grid, *it->second);
        w.close();
    }

    void numberValue(xml::Writer& w, double v, const std::string& code) const {
        if (NumberFormat::isDate(code) && v >= 0 && v < 2958466) {
            const auto format = format::parseFormat(code);
            const bool date1904 = workbook_.isDate1904();
            char buffer[64];
            if (hasDate(format->sections.front()) && v >= (date1904 ? 0 : 61)) {
                const DateTime t = Date::fromSerial(v, date1904);
                const bool time = v != std::floor(v);
                std::snprintf(buffer, sizeof buffer, "%04d-%02d-%02d", t.year, t.month, t.day);
                std::string value = buffer;
                if (time) {
                    // Decimals are written as integers; %f would use the comma of the locale.
                    const auto thousandths = static_cast<int>(std::lround(t.second * 1000));
                    std::snprintf(buffer, sizeof buffer, "T%02d:%02d:%02d.%03d", t.hour, t.minute, thousandths / 1000,
                        thousandths % 1000);
                    value += buffer;
                }
                w.attr("office:value-type", "date").attr("office:date-value", value);
                return;
            }
            if (!hasDate(format->sections.front())) {
                const auto thousandths = static_cast<long long>(std::llround(v * 86400000));
                const long long seconds = thousandths / 1000;
                std::snprintf(buffer, sizeof buffer, "PT%02lldH%02lldM%02lld.%03lldS", seconds / 3600,
                    seconds / 60 % 60, seconds % 60, thousandths % 1000);
                w.attr("office:value-type", "time").attr("office:time-value", buffer);
                return;
            }
        }
        const bool percent = format::parseFormat(code)->sections.front().percent > 0;
        w.attr("office:value-type", percent ? "percentage" : "float").attr("office:value", v);
    }

    /// Each line is a separate paragraph; consecutive spaces are preserved with text:s.
    void paragraphs(xml::Writer& w, const RichText& rich, const std::string& link) {
        w.open("text:p");
        const auto content = [&](std::string_view s) {
            std::size_t i = 0;
            while (i < s.size()) {
                if (s[i] == ' ' && (i == 0 || i + 1 == s.size() || s[i + 1] == ' ')) {
                    std::size_t end = i;
                    while (end < s.size() && s[end] == ' ') ++end;
                    w.open("text:s").attr("text:c", end - i).close();
                    i = end;
                } else if (s[i] == '\t') {
                    w.open("text:tab").close();
                    ++i;
                } else {
                    std::size_t end = i + 1;
                    while (end < s.size() && s[end] != '\t' &&
                        !(s[end] == ' ' && (end + 1 == s.size() || s[end + 1] == ' ')))
                        ++end;
                    w.text(s.substr(i, end - i));
                    i = end;
                }
            }
        };
        for (const RichText::Run& run : rich.runs()) {
            const auto lines = text::split(run.text, '\n');
            const std::string style =
                run.font ? shared("T", "text", [&](xml::Writer& p) { textProperties(p, *run.font, false); }) : "";
            for (std::size_t i = 0; i < lines.size(); ++i) {
                if (i > 0) w.close().open("text:p");
                if (!link.empty()) w.open("text:a").attr("xlink:href", link).attr("xlink:type", "simple");
                if (!style.empty()) w.open("text:span").attr("text:style-name", style);
                content(lines[i]);
                if (!style.empty()) w.close();
                if (!link.empty()) w.close();
            }
        }
        w.close();
    }

    void picture(xml::Writer& w, const Worksheet& sheet, const io::Grid& grid, const Drawing& d) {
        const std::string path = "Pictures/image" + std::to_string(pictures_.size() + 1) + "." +
            io::imageExtension(d.data, "." + d.extension);
        pictures_.emplace_back(path, &d);
        const io::GridPoint to = grid.advance({d.anchor.column, d.anchor.row, d.offsetX, d.offsetY}, d.width, d.height);
        w.open("draw:frame")
            .attr("draw:z-index", pictures_.size() - 1)
            .attr("draw:name", d.name)
            .attr("svg:width", inches(d.width))
            .attr("svg:height", inches(d.height));
        w.attr("svg:x", inches(d.offsetX)).attr("svg:y", inches(d.offsetY));
        w.attr("table:end-cell-address",
             quoteSheetName(sheet.getTitle()) + "." + CellAddress{to.column, to.row}.toString())
            .attr("table:end-x", inches(to.x))
            .attr("table:end-y", inches(to.y));
        w.open("draw:image")
            .attr("xlink:href", path)
            .attr("xlink:type", "simple")
            .attr("xlink:show", "embed")
            .attr("xlink:actuate", "onLoad")
            .close()
            .close();
    }

    // --- Workbook level ---

    static std::string address(const Worksheet& sheet, const CellRange& r) {
        const std::string name = "$" + quoteSheetName(sheet.getTitle()) + ".";
        return name + r.first.toAbsolute() + ":" + name + r.last.toAbsolute();
    }

    void names(xml::Writer& w) const {
        if (!workbook_.getDefinedNames().empty()) {
            w.open("table:named-expressions");
            for (const DefinedName& n : workbook_.getDefinedNames()) {
                if (n.scope) continue;
                const std::string base = "$" + quoteSheetName(workbook_.getSheet(0).getTitle()) + ".$A$1";
                const std::string expression = ods::toOpenFormula(n.formula);
                if (!expression.empty())
                    w.open("table:named-expression")
                        .attr("table:name", n.name)
                        .attr("table:base-cell-address", base)
                        .attr("table:expression", expression)
                        .close();
            }
            w.close();
        }
        bool opened = false;
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const auto& filter = std::as_const(workbook_).getSheet(i).getAutoFilter();
            if (!filter) continue;
            if (!opened) w.open("table:database-ranges");
            opened = true;
            w.open("table:database-range")
                .attr("table:name", "__Anonymous_Sheet_DB__" + std::to_string(i))
                .attr("table:target-range-address", address(workbook_.getSheet(i), filter->range))
                .attr("table:display-filter-buttons", "true")
                .close();
        }
        if (opened) w.close();
    }

    std::string stylesXml() const {
        xml::Writer w;
        openRoot(w, "office:document-styles");
        w.open("office:styles").open("style:default-style").attr("style:family", "table-cell").close();
        w.open("style:style").attr("style:name", "Default").attr("style:family", "table-cell");
        cellProperties(w, workbook_.getStyleByIndex(0), true);
        w.close().close().close();
        return w.take();
    }

    std::string metaXml() const {
        const DocumentProperties& p = workbook_.getProperties();
        xml::Writer w;
        openRoot(w, "office:document-meta").open("office:meta");
        w.element("meta:generator", "SharpExcel");
        const auto write = [&](std::string_view name, const std::string& v) {
            if (!v.empty()) w.element(name, v);
        };
        write("dc:title", p.title);
        write("dc:subject", p.subject);
        write("dc:description", p.description);
        write("meta:initial-creator", p.creator);
        write("dc:creator", p.lastModifiedBy);
        write("meta:keyword", p.keywords);
        w.element("meta:creation-date", Date::toIso8601(p.created).substr(0, 19));
        w.element("dc:date", Date::toIso8601(p.modified).substr(0, 19));
        w.close().close();
        return w.take();
    }

    /// Active sheet, frozen panes and visibility of the gridlines.
    std::string settingsXml() const {
        xml::Writer w;
        openRoot(w, "office:document-settings").open("office:settings");
        w.open("config:config-item-set")
            .attr("config:name", "ooo:view-settings")
            .open("config:config-item-map-indexed")
            .attr("config:name", "Views")
            .open("config:config-item-map-entry");
        const auto item = [&](std::string_view name, std::string_view type, const std::string& value) {
            w.open("config:config-item").attr("config:name", name).attr("config:type", type).text(value).close();
        };
        item("ViewId", "string", "view1");
        w.open("config:config-item-map-named").attr("config:name", "Tables");
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_.getSheet(i);
            w.open("config:config-item-map-entry").attr("config:name", sheet.getTitle());
            if (const auto& f = sheet.getFreezePane()) {
                const std::uint32_t x = f->column - 1, y = f->row - 1;
                item("HorizontalSplitMode", "short", x > 0 ? "2" : "0");
                item("VerticalSplitMode", "short", y > 0 ? "2" : "0");
                item("HorizontalSplitPosition", "int", std::to_string(x));
                item("VerticalSplitPosition", "int", std::to_string(y));
                item("ActiveSplitRange", "short", x > 0 && y > 0 ? "3" : x > 0 ? "1" : "2");
                item("PositionRight", "int", std::to_string(x));
                item("PositionBottom", "int", std::to_string(y));
            }
            item("ZoomType", "short", "0");
            item("ZoomValue", "int", std::to_string(sheet.zoomScale));
            item("ShowGrid", "boolean", sheet.showGridlines ? "true" : "false");
            w.close();
        }
        w.close();
        item("ActiveTable", "string", workbook_.getSheet(workbook_.getActiveSheetIndex()).getTitle());
        w.close().close().close().close().close();
        return w.take();
    }

    std::string manifestXml() const {
        xml::Writer w;
        w.declaration();
        w.open("manifest:manifest")
            .attr("xmlns:manifest", "urn:oasis:names:tc:opendocument:xmlns:manifest:1.0")
            .attr("manifest:version", "1.2");
        const auto entry = [&](std::string_view path, std::string_view type) {
            w.open("manifest:file-entry").attr("manifest:full-path", path).attr("manifest:media-type", type).close();
        };
        entry("/", "application/vnd.oasis.opendocument.spreadsheet");
        for (std::string_view part : {"content.xml", "styles.xml", "meta.xml", "settings.xml"}) entry(part, "text/xml");
        for (const auto& [path, d] : pictures_) entry(path, "image/" + d->extension);
        w.close();
        return w.take();
    }

    Workbook& workbook_;
    const std::function<CellValue(const Cell&)>& result_;
    FormatOptions display_;
    xml::Writer styles_;
    std::map<std::string, std::string> dataStyles_;
    std::map<std::uint32_t, std::string> cellStyles_;
    std::map<std::string, std::string> sharedStyles_;
    std::vector<std::pair<std::string, const Drawing*>> pictures_;
    detail::Poll poll_;
};

}  // namespace

std::string OdsWriter::saveToMemory() {
    const std::function<CellValue(const Cell&)> result = [this](const Cell& cell) { return resultOf(cell); };
    return OdsPackage(workbook_, result).build();
}

}  // namespace sharpexcel
