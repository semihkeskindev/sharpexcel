// Reader for OpenDocument spreadsheets (.ods).
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>

#include "core/palette.hpp"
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

using Event = xml::Reader::Event;

/// "2.5cm", "0.75pt", "1in" → points
std::optional<double> points(std::string_view s) {
    std::size_t n = 0;
    while (n < s.size() && (text::isDigit(s[n]) || s[n] == '.' || s[n] == '-')) ++n;
    const auto v = text::parseNumber(s.substr(0, n));
    if (!v) return std::nullopt;
    const std::string_view unit = s.substr(n);
    if (unit == "cm") return *v * 72 / 2.54;
    if (unit == "mm") return *v * 72 / 25.4;
    if (unit == "in") return *v * 72;
    if (unit == "px") return *v * 0.75;
    if (unit == "pc") return *v * 12;
    return *v;
}

std::optional<Color> colorOf(const std::string& s) {
    if (s.size() != 7 || s[0] != '#') return std::nullopt;
    try {
        return Color(s);
    } catch (const Exception&) {
        return std::nullopt;
    }
}

/// A style in the document: only the properties written in it; the rest come from the parent style.
struct RawStyle {
    std::string family, parent, dataStyle;
    std::map<std::string, std::string> properties;
};

struct NumberStyle {
    std::string code;
    std::vector<std::pair<std::string, std::string>> maps;  ///< condition, style name
    bool nothing = false;                                   ///< displays nothing at all: "" and not General
};

/// "[Red]" for a color with a name, "[Color10]" for the others that a number format can have
std::string colorTag(const Color& color) {
    static constexpr std::string_view kNames[] = {
        "Black", "White", "Red", "Green", "Blue", "Yellow", "Magenta", "Cyan"};
    for (std::size_t i = 0; i < 56; ++i) {
        if (detail::kIndexedColors[i + 8] != color.value) continue;
        return "[" + (i < std::size(kNames) ? std::string(kNames[i]) : "Color" + std::to_string(i + 1)) + "]";
    }
    return "";
}

/// Text in a number format; in quotes unless it consists of characters without a meaning of their own.
std::string quoteLiteral(const std::string& s, std::string_view plain = " -+():") {
    if (s.find_first_not_of(plain) == std::string::npos) return s;
    if (s == "." || s == ",") return "\\" + s;
    return "\"" + text::replaceAll(s, "\"", "\"\\\"\"") + "\"";
}

class OdsParser {
public:
    using WantsSheet = std::function<bool(const std::string&)>;
    using WantsCell = std::function<bool(std::uint32_t, std::uint32_t, const std::string&)>;

    OdsParser(const zip::ZipReader& archive, detail::Budget& budget, bool dataOnly)
        : archive_(archive), budget_(budget), dataOnly_(dataOnly) {}

    std::unique_ptr<Workbook> load(const WantsSheet& wantsSheet, const WantsCell& wantsCell) {
        auto workbook = std::make_unique<Workbook>();
        workbook_ = workbook.get();
        if (archive_.contains("styles.xml") && !dataOnly_) {
            const std::string xml = archive_.read("styles.xml");
            readStyles(xml);
        }
        const std::string content = archive_.read("content.xml");
        if (!dataOnly_) {
            readStyles(content);
            workbook->getDefaultStyle().apply(resolve("Default"));
        }
        io::SheetSet sheets(*workbook, budget_);
        xml::Reader r(content);
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            if (r.qualifiedName() == "office:automatic-styles") {
                r.skip();
            } else if (r.qualifiedName() == "table:table") {
                const std::string name = r.attr("table:name", "Sheet");
                if (wantsSheet(name)) table(r, sheets.add(name), name, wantsCell);
                else r.skip();
            } else if (r.qualifiedName() == "table:named-expression" || r.qualifiedName() == "table:named-range") {
                names_.emplace_back(
                    r.attr("table:name", ""), r.attr("table:expression", ""), r.attr("table:cell-range-address", ""));
            } else if (r.qualifiedName() == "table:database-range" && !dataOnly_) {
                databaseRange(r);
            }
        }
        if (sheets.empty()) throw ReaderException("Workbook contains no matching worksheets");
        for (const auto& [name, expression, range] : names_) {
            try {
                std::string formula =
                    expression.empty() ? ods::fromOpenFormula("of:=[" + range + "]") : ods::fromOpenFormula(expression);
                workbook->addDefinedName({name, formula});
            } catch (const Exception&) {
                // Invalid names are skipped.
            }
        }
        if (!dataOnly_) {
            settings();
            meta();
        }
        for (Worksheet* hidden : hidden_) io::setState(*hidden, SheetState::Hidden);
        workbook->touch();
        return workbook;
    }

private:
    // --- Styles -----------------------------------------------------------------------

    void readStyles(const std::string& xml) {
        xml::Reader r(xml);
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            const std::string_view tag = r.qualifiedName();
            if (tag == "office:body") return;
            if (tag == "style:style" || tag == "style:default-style") {
                RawStyle s;
                s.family = r.attr("style:family", "");
                const std::string name = r.attr("style:name", "");
                s.parent = r.attr("style:parent-style-name", "");
                s.dataStyle = r.attr("style:data-style-name", "");
                const int depth = r.depth();
                while (r.nextChild(depth)) {
                    // Property names do not clash between families; all of them can go into one table.
                    static constexpr std::string_view kAttributes[] = {"fo:background-color", "fo:border",
                        "fo:border-left", "fo:border-right", "fo:border-top", "fo:border-bottom",
                        "style:diagonal-bl-tr", "style:diagonal-tl-br", "style:vertical-align", "fo:wrap-option",
                        "style:shrink-to-fit", "style:rotation-angle", "style:direction", "style:cell-protect",
                        "style:text-align-source", "fo:text-align", "fo:margin-left", "fo:font-family",
                        "style:font-name", "fo:font-size", "fo:font-weight", "fo:font-style",
                        "style:text-underline-style", "style:text-underline-type", "style:text-line-through-style",
                        "fo:color", "style:text-position", "style:column-width", "style:row-height",
                        "style:use-optimal-row-height", "table:display", "style:writing-mode"};
                    if (r.name() == "table-cell-properties" || r.name() == "text-properties" ||
                        r.name() == "paragraph-properties" || r.name() == "table-column-properties" ||
                        r.name() == "table-row-properties" || r.name() == "table-properties") {
                        for (std::string_view a : kAttributes) {
                            // Style properties are short; a long value would be copied again at every use.
                            if (auto value = r.attr(a); value && value->size() <= 256)
                                s.properties[std::string(a)] = *value;
                        }
                    }
                    r.skip();
                }
                if (tag == "style:default-style") defaults_[s.family] = std::move(s);
                else raw_[s.family + "/" + name] = std::move(s);
            } else if (tag == "style:font-face") {
                std::string family = r.attr("svg:font-family", "");
                family.erase(std::remove(family.begin(), family.end(), '\''), family.end());
                fonts_[r.attr("style:name", "")] = family;
            } else if (text::startsWith(tag, "number:") && text::endsWith(tag, "-style")) {
                numberStyle(r);
            }
        }
    }

    void numberStyle(xml::Reader& r) {
        const std::string kind(r.name());
        const std::string name = r.attr("style:name", "");
        const bool overflow = r.attr("number:truncate-on-overflow", "true") == "false";
        const detail::Locale* locale =
            detail::findLocale(r.attr("number:language", "") + "-" + r.attr("number:country", ""));
        NumberStyle out;
        std::string color;
        bool elapsedUsed = false, nothing = false;
        const bool isDate = kind == "date-style" || kind == "time-style", isPercentage = kind == "percentage-style";
        bool percentSign = false;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string tag(r.name());
            const bool isLong = r.attr("number:style", "short") == "long";
            const auto elapsed = [&](std::string s) {
                if (!overflow || elapsedUsed) return s;
                elapsedUsed = true;
                return "[" + s + "]";
            };
            // Older versions of LibreOffice wrote newer attributes with a prefix of their own.
            const auto optional = [&](const std::string& attribute, int fallback) {
                return r.intAttr("number:" + attribute, r.intAttr("loext:" + attribute, fallback));
            };
            const auto digits = [&](std::string base) {
                const int places = std::clamp(r.intAttr("number:decimal-places", 0), 0, 30);
                const int fallback = r.hasAttr("number:decimal-replacement") ? 0 : places;
                const int required = std::clamp(optional("min-decimal-places", fallback), 0, places);
                if (places > 0) base += '.';
                base.append(static_cast<std::size_t>(required), '0');
                const char placeholder = r.attr("number:decimal-replacement", "") == " " ? '?' : '#';
                return base.append(static_cast<std::size_t>(places - required), placeholder);
            };
            const auto zeros = [&](std::string_view attribute, int fallback) {
                return std::string(static_cast<std::size_t>(std::clamp(r.intAttr(attribute, fallback), 0, 30)), '0');
            };
            if (tag == "text" || tag == "currency-symbol") {
                const std::string literal = r.readText();
                const std::size_t sign = isPercentage && !percentSign ? literal.find('%') : std::string::npos;
                if (sign != std::string::npos) {  // often " %"; only this one multiplies by 100
                    percentSign = true;
                    out.code += quoteLiteral(literal.substr(0, sign)) + "%" + quoteLiteral(literal.substr(sign + 1));
                } else {
                    out.code += isDate ? quoteLiteral(literal, " -+():/.,") : quoteLiteral(literal);
                }
                nothing |= literal.empty();
                continue;
            }
            if (tag == "text-properties") {
                if (const auto c = colorOf(r.attr("fo:color", ""))) color = colorTag(*c);
            } else if (tag == "number") {
                if (!r.hasAttr("number:decimal-places") && !r.hasAttr("number:grouping") &&
                    r.intAttr("number:min-integer-digits", 1) <= 1) {
                    out.code += isPercentage ? "0" : "General";
                } else {
                    const std::string decimals = digits("");
                    std::string scale;
                    for (double f = std::min(r.numberAttr("number:display-factor", 1), 1e30); f >= 1000; f /= 1000)
                        scale += ',';
                    const std::string whole = zeros("number:min-integer-digits", 1);
                    const bool grouping = r.boolAttr("number:grouping", false);
                    std::map<std::size_t, std::string> texts;  // by the number of digits to the right of them
                    const int inner = r.depth();
                    while (r.nextChild(inner)) {
                        const auto position =
                            static_cast<std::size_t>(std::clamp(r.intAttr("number:position", 0), 0, 30));
                        if (r.name() == "embedded-text") texts[position] += quoteLiteral(r.readText());
                        else r.skip();
                    }
                    const std::size_t shown = std::max<std::size_t>(
                        {whole.size(), grouping ? 4u : 1u, texts.empty() ? 0 : texts.rbegin()->first + 1});
                    for (std::size_t right = shown; right > 0; --right) {
                        out.code += right <= whole.size() ? '0' : '#';
                        if (grouping && right == 4) out.code += ',';
                        if (const auto text = texts.find(right - 1); text != texts.end()) out.code += text->second;
                    }
                    out.code += decimals + scale;
                    continue;
                }
            } else if (tag == "scientific-number") {
                std::string whole = zeros("number:min-integer-digits", 1);
                const auto interval = static_cast<std::size_t>(std::clamp(optional("exponent-interval", 1), 1, 30));
                if (whole.size() < interval) whole.insert(0, interval - whole.size(), '#');
                const std::string sign =
                    r.attr("number:forced-exponent-sign", r.attr("loext:forced-exponent-sign", "true"));
                out.code += digits(whole) + (sign == "false" ? "E-" : "E+") + zeros("number:min-exponent-digits", 2);
            } else if (tag == "fraction") {
                const auto marks = [&](std::string_view a) {
                    return std::string(static_cast<std::size_t>(std::clamp(r.intAttr(a, 1), 1, 6)), '?');
                };
                if (r.hasAttr("number:min-integer-digits")) {
                    const std::string whole = zeros("number:min-integer-digits", 0);
                    out.code += (whole.empty() ? "#" : whole) + " ";
                }
                const int denominator = r.intAttr("number:denominator-value", 0);
                out.code += marks("number:min-numerator-digits") + "/" +
                    (denominator > 0 ? std::to_string(denominator) : marks("number:min-denominator-digits"));
            } else if (tag == "year") {
                out.code += isLong ? "yyyy" : "yy";
            } else if (tag == "month") {
                out.code += r.boolAttr("number:textual", false) ? (isLong ? "mmmm" : "mmm") : (isLong ? "mm" : "m");
            } else if (tag == "day") {
                out.code += isLong ? "dd" : "d";
            } else if (tag == "day-of-week") {
                out.code += isLong ? "dddd" : "ddd";
            } else if (tag == "hours") {
                out.code += elapsed(isLong ? "hh" : "h");
            } else if (tag == "minutes") {
                out.code += elapsed(isLong ? "mm" : "m");
            } else if (tag == "seconds") {
                out.code += elapsed(digits(isLong ? "ss" : "s"));
            } else if (tag == "am-pm") {
                out.code += "AM/PM";
            } else if (tag == "text-content") {
                out.code += "@";
            } else if (tag == "boolean") {
                out.code += "General";
            } else if (tag == "map") {
                out.maps.emplace_back(r.attr("style:condition", ""), r.attr("style:apply-style-name", ""));
            }
            r.skip();
        }
        if (isPercentage && !percentSign) out.code += "%";
        if (locale && !text::startsWith(locale->code, "en") && kind == "date-style")
            out.code.insert(0, "[$-" + text::hex(locale->lcid, locale->lcid < 0x1000 ? 3 : 4) + "]");
        out.nothing = out.code.empty() && nothing;
        out.code.insert(0, color);
        numbers_[name] = std::move(out);
    }

    /// Merges conditional parts into Excel's "positive;negative;zero" sections.
    std::string formatCode(const std::string& name) const {
        const auto it = numbers_.find(name);
        if (it == numbers_.end()) return "General";
        const std::vector<std::pair<std::string, std::string>>& maps = it->second.maps;
        // In "positive;negative;zero;text" the conditions are understood.
        static constexpr std::string_view kUsual[][3] = {{"value()>=0"}, {"value()>0", "value()<0"},
            {"value()>=0", "value()<0"}, {ods::kEveryNumber}, {"value()>0", "value()<0", "value()=0"}};
        const bool usual = std::any_of(std::begin(kUsual), std::end(kUsual), [&](const auto& conditions) {
            for (std::size_t i = 0; i < std::size(conditions); ++i) {
                if (conditions[i] != (i < maps.size() ? std::string_view(maps[i].first) : "")) return false;
            }
            return maps.size() <= std::size(conditions);
        });
        std::string code;
        std::size_t used = 0;
        for (const auto& [condition, target] : maps) {
            if (++used > 3) break;  // an Excel format has at most three conditional sections
            const auto part = numbers_.find(target);
            if (part == numbers_.end()) continue;
            if (!usual && text::startsWith(condition, "value()"))
                code += "[" + text::replaceAll(condition.substr(7), "!=", "<>") + "]";
            code += part->second.code + ";";
        }
        code += it->second.code;
        if (code.empty() && it->second.nothing) return "\"\"";
        return io::usableFormat(std::move(code));
    }

    std::map<std::string, std::string> inherited(
        const std::string& family, const std::string& name, std::string& dataStyle) const {
        std::vector<const RawStyle*> chain;
        std::string current = name;
        for (int guard = 0; guard < 16 && !current.empty(); ++guard) {
            const auto it = raw_.find(family + "/" + current);
            if (it == raw_.end()) break;
            chain.push_back(&it->second);
            current = it->second.parent;
        }
        std::map<std::string, std::string> out;
        if (const auto base = defaults_.find(family); base != defaults_.end()) out = base->second.properties;
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            for (const auto& [key, value] : (*it)->properties) {
                if (key == "fo:border") {
                    for (const char* side : {"fo:border-left", "fo:border-right", "fo:border-top", "fo:border-bottom"})
                        out[side] = value;
                }
                out[key] = value;
            }
            if (!(*it)->dataStyle.empty()) dataStyle = (*it)->dataStyle;
        }
        return out;
    }

    static Border borderOf(const std::string& s) {
        Border b;
        const auto parts = text::split(s, ' ');
        if (parts.size() < 3) return b;
        const double width = points(parts[0]).value_or(0.75);
        const std::string_view style = parts[1];
        const bool heavy = width >= 1.3;
        if (style == "solid")
            b.style = width >= 2.2 ? BorderStyle::Thick
                : heavy            ? BorderStyle::Medium
                : width < 0.3      ? BorderStyle::Hair
                                   : BorderStyle::Thin;
        else if (style == "double" || style == "double-thin") b.style = BorderStyle::Double;
        else if (style == "dashed" || style == "fine-dashed")
            b.style = heavy ? BorderStyle::MediumDashed : BorderStyle::Dashed;
        else if (style == "dotted") b.style = BorderStyle::Dotted;
        else if (style == "dash-dot") b.style = heavy ? BorderStyle::MediumDashDot : BorderStyle::DashDot;
        else if (style == "dash-dot-dot") b.style = heavy ? BorderStyle::MediumDashDotDot : BorderStyle::DashDotDot;
        else if (style != "none") b.style = BorderStyle::Thin;
        if (b.style != BorderStyle::None) b.color = colorOf(std::string(parts[2])).value_or(Color());
        return b;
    }

    Font fontOf(const std::map<std::string, std::string>& p, Font f) const {
        const auto get = [&](const char* key) -> const std::string* {
            const auto it = p.find(key);
            return it == p.end() ? nullptr : &it->second;
        };
        if (const auto* v = get("style:font-name")) {
            const auto face = fonts_.find(*v);
            f.name = face != fonts_.end() && !face->second.empty() ? face->second : *v;
        }
        if (const auto* v = get("fo:font-family")) f.name = text::replaceAll(*v, "'", "");
        f.name = io::usableFontName(std::move(f.name));
        if (const auto* v = get("fo:font-size"); v && !text::endsWith(*v, "%"))
            f.size = std::clamp(points(*v).value_or(f.size), 1.0, 409.0);
        if (const auto* v = get("fo:font-weight")) f.bold = *v == "bold" || text::parseNumber(*v).value_or(400) >= 600;
        if (const auto* v = get("fo:font-style")) f.italic = *v == "italic" || *v == "oblique";
        if (const auto* v = get("style:text-underline-style"); v && *v != "none") f.underline = Underline::Single;
        if (const auto* v = get("style:text-underline-type"); v && *v == "double") f.underline = Underline::Double;
        if (const auto* v = get("style:text-line-through-style")) f.strikethrough = *v != "none";
        if (const auto* v = get("fo:color")) f.color = colorOf(*v).value_or(f.color);
        if (const auto* v = get("style:text-position")) {
            f.superscript = text::startsWith(*v, "super");
            f.subscript = text::startsWith(*v, "sub");
        }
        return f;
    }

    Style resolve(const std::string& name) const {
        std::string dataStyle;
        const auto p = inherited("table-cell", name, dataStyle);
        const auto get = [&](const char* key) {
            const auto it = p.find(key);
            return it == p.end() ? std::string() : it->second;
        };
        Style s;
        s.font = fontOf(p, Font());
        if (const auto c = colorOf(get("fo:background-color"))) s.fill = Fill::solid(*c);
        s.borders.left = borderOf(get("fo:border-left"));
        s.borders.right = borderOf(get("fo:border-right"));
        s.borders.top = borderOf(get("fo:border-top"));
        s.borders.bottom = borderOf(get("fo:border-bottom"));
        if (const Border up = borderOf(get("style:diagonal-bl-tr")); up.style != BorderStyle::None)
            s.borders.diagonal = up, s.borders.diagonalUp = true;
        if (const Border down = borderOf(get("style:diagonal-tl-br")); down.style != BorderStyle::None)
            s.borders.diagonal = down, s.borders.diagonalDown = true;
        const std::string vertical = get("style:vertical-align"), horizontal = get("fo:text-align");
        if (vertical == "top") s.alignment.vertical = VerticalAlignment::Top;
        else if (vertical == "middle") s.alignment.vertical = VerticalAlignment::Center;
        if (get("style:text-align-source") != "value-type") {
            if (horizontal == "start" || horizontal == "left") s.alignment.horizontal = HorizontalAlignment::Left;
            else if (horizontal == "center") s.alignment.horizontal = HorizontalAlignment::Center;
            else if (horizontal == "end" || horizontal == "right") s.alignment.horizontal = HorizontalAlignment::Right;
            else if (horizontal == "justify") s.alignment.horizontal = HorizontalAlignment::Justify;
        }
        if (s.alignment.horizontal == HorizontalAlignment::Left)
            s.alignment.indent =
                std::clamp(static_cast<int>(std::lround(points(get("fo:margin-left")).value_or(0) / 6.75)), 0, 250);
        s.alignment.wrapText = get("fo:wrap-option") == "wrap";
        s.alignment.shrinkToFit = get("style:shrink-to-fit") == "true";
        if (get("style:direction") == "ttb") s.alignment.textRotation = 255;
        else if (const auto angle = text::parseNumber(get("style:rotation-angle"))) {
            int degrees = static_cast<int>(std::lround(std::fmod(*angle, 360)));
            if (degrees > 180) degrees -= 360;
            s.alignment.textRotation = std::clamp(degrees, -90, 90);
        }
        const std::string protect = get("style:cell-protect");
        if (!protect.empty()) {
            s.protection.locked = protect.find("protected") != std::string::npos;
            s.protection.hidden = protect.find("hidden") != std::string::npos;
        }
        if (!dataStyle.empty()) s.numberFormat = formatCode(dataStyle);
        return s;
    }

    std::uint32_t styleIndex(const std::string& name) {
        if (dataOnly_ || name.empty() || name == "Default") return 0;
        const auto known = resolved_.find(name);
        if (known != resolved_.end()) return known->second;
        return resolved_[name] = workbook_->addStyle(resolve(name));
    }

    std::string property(const std::string& family, const std::string& style, const char* key) const {
        std::string unused;
        const auto p = inherited(family, style, unused);
        const auto it = p.find(key);
        return it == p.end() ? "" : it->second;
    }

    // --- Table ----------------------------------------------------------------------------

    void table(xml::Reader& r, Worksheet& sheet, const std::string& name, const WantsCell& wantsCell) {
        const std::string style = r.attr("table:style-name", "");
        if (property("table", style, "table:display") == "false") hidden_.push_back(&sheet);
        if (property("table", style, "style:writing-mode") == "rl-tb") sheet.rightToLeft = true;
        if (const std::string print = r.attr("table:print-ranges", ""); !print.empty() && !dataOnly_) {
            // Ranges are separated by spaces; a space inside quotes belongs to the sheet name.
            std::vector<std::string> ranges(1);
            bool quoted = false;
            for (char c : print) {
                if (c == '\'') quoted = !quoted;
                if (c == ' ' && !quoted) ranges.emplace_back();
                else ranges.back() += c;
            }
            for (const std::string& range : ranges) {
                const auto [unused, body] = splitSheetReference(ods::fromOpenFormula("of:=[" + range + "]"));
                if (const auto parsed = CellRange::tryParse(body)) sheet.getPageSetup().printArea.push_back(*parsed);
            }
        }
        std::uint32_t column = 1, row = 1;
        std::vector<std::string> columnStyles;
        arrays_.clear();
        merges_.clear();
        const int depth = r.depth();
        while (true) {
            const Event event = r.next();
            if (event == Event::Eof || (event == Event::End && r.depth() < depth)) break;
            if (event != Event::Start) continue;
            const std::string_view tag = r.qualifiedName();
            // Header and group containers (table-header-rows, table-row-group...) are transparent.
            if (tag == "table:table-column") {
                const auto repeat = static_cast<std::uint32_t>(
                    std::clamp(r.intAttr("table:number-columns-repeated", 1), 1, static_cast<int>(kMaxColumn)));
                const std::string columnStyle = r.attr("table:style-name", ""),
                                  cellStyle = r.attr("table:default-cell-style-name", "");
                const bool visible = r.attr("table:visibility", "visible") == "visible";
                const auto width = points(property("table-column", columnStyle, "style:column-width"));
                budget_.spend(repeat * std::uint64_t{32});
                for (std::uint32_t i = 0; i < repeat && column <= kMaxColumn; ++i, ++column) {
                    if (columnStyles.size() < 1024) columnStyles.push_back(cellStyle);
                    // Do not record the default columns up to the end of the sheet one by one.
                    if (dataOnly_ || (repeat > 256 && visible)) continue;
                    ColumnDimension& d = sheet.getColumnDimension(column);
                    if (width)
                        d.width = std::round(*width * 4 / 3 /
                                      detail::maxDigitWidth(workbook_->getStyleByIndex(0).font) * 256) /
                            256;
                    d.visible = visible;
                    d.styleIndex = styleIndex(cellStyle);
                }
            } else if (tag == "table:table-row") {
                this->row(r, sheet, name, row, columnStyles, wantsCell);
            } else if (tag == "table:shapes" || tag == "office:forms" || tag == "table:table") {
                r.skip();
            }
        }
        io::setArrays(sheet, std::move(arrays_));
        io::setMerges(sheet, std::move(merges_));
    }

    struct CellContent {
        CellValue value;
        std::string style, formula, link;
        bool covered = false;
        std::uint32_t columnsSpanned = 1, rowsSpanned = 1, matrixColumns = 0, matrixRows = 0;
        std::optional<Comment> comment;
        std::vector<Drawing> drawings;
    };

    void row(xml::Reader& r, Worksheet& sheet, const std::string& name, std::uint32_t& row,
        const std::vector<std::string>& columnStyles, const WantsCell& wantsCell) {
        const auto repeat = static_cast<std::uint32_t>(
            std::clamp(r.intAttr("table:number-rows-repeated", 1), 1, static_cast<int>(kMaxRow)));
        const std::string style = r.attr("table:style-name", "");
        const bool visible = r.attr("table:visibility", "visible") == "visible";
        struct Placed {
            std::uint32_t column;
            std::size_t content;  ///< position in contents; repeated cells show the same content
        };
        std::vector<CellContent> contents;
        std::vector<Placed> cells;
        bool hasContent = false;
        std::uint32_t column = 1;
        std::uint64_t written = 0;  // cells really written in the file; the rest is repetition
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (r.name() != "table-cell" && r.name() != "covered-table-cell") {
                r.skip();
                continue;
            }
            const auto times = static_cast<std::uint32_t>(
                std::clamp(r.intAttr("table:number-columns-repeated", 1), 1, static_cast<int>(kMaxColumn)));
            CellContent content = cell(r, sheet);
            if (content.style.empty() && column <= columnStyles.size()) content.style = columnStyles[column - 1];
            const bool filled = !content.value.isNull() || !content.formula.empty() || content.columnsSpanned > 1 ||
                content.rowsSpanned > 1 || content.comment || !content.drawings.empty();
            hasContent = hasContent || filled;
            ++written;
            if (filled || (times <= 1024 && styleIndex(content.style) != 0)) {
                for (std::uint32_t i = 0; i < times && column + i <= kMaxColumn; ++i)
                    cells.push_back({column + i, contents.size()});
                contents.push_back(std::move(content));
            }
            column = std::min(kMaxColumn + 1, column + times);
        }
        if (row > kMaxRow) return;
        // An empty row repeated millions of times is only there to fill the sheet.
        bool padding = !hasContent && repeat > 1024;
        // A file of a few bytes must not expand to billions of cells through repeat counts.
        const std::uint64_t copies = static_cast<std::uint64_t>(cells.size()) * repeat;
        if (!padding && copies > written) repeated_ += copies - written;
        if (repeated_ > kMaxRepeatedCells) {
            if (hasContent)
                throw ReaderException("Refusing to expand more than 4 million repeated cells in sheet '" + name + "'");
            padding = true;
        }
        const std::uint32_t last = std::min(kMaxRow, row + repeat - 1);
        const auto height = points(property("table-row", style, "style:row-height"));
        const bool optimal = property("table-row", style, "style:use-optimal-row-height") != "false";
        if (!padding) {
            for (std::uint32_t at = row; at <= last; ++at) {
                if (!dataOnly_ && (!visible || (height && !optimal))) {
                    budget_.spend(kRowCost);
                    RowDimension& d = sheet.getRowDimension(at);
                    if (height && !optimal) d.height = text::roundDecimal(*height, 2);
                    d.visible = visible;
                }
                for (const Placed& p : cells) {
                    if (wantsCell(p.column, at, name)) place(sheet, {p.column, at}, contents[p.content]);
                }
            }
        }
        row += repeat;
    }

    void place(Worksheet& sheet, CellAddress at, CellContent& c) {
        if (c.value.isNull() && c.formula.empty() && dataOnly_) return;
        Cell& cell = sheet.getCell(at);
        cell.setStyleIndex(styleIndex(c.style));
        if (!c.formula.empty()) {
            budget_.spend(c.formula.size());
            Formula f(ods::fromOpenFormula(c.formula));
            if (const auto constant = parseErrorText(f.text)) {
                cell.setValueExplicit(*constant, DataType::Error);
            } else {
                switch (c.value.type()) {
                    case DataType::Number: f.cached = c.value.number(); break;
                    case DataType::Boolean: f.cached = c.value.boolean(); break;
                    case DataType::Error: f.cached = c.value.error(); break;
                    case DataType::String:
                        if (const auto code = parseErrorText(c.value.string())) f.cached = *code;
                        else f.cached = c.value.string();
                        break;
                    default: break;
                }
                if (c.matrixColumns > 0 && c.matrixRows > 0) {
                    f.arrayRange = CellRange(at.column, at.row, std::min(kMaxColumn, at.column + c.matrixColumns - 1),
                        std::min(kMaxRow, at.row + c.matrixRows - 1));
                    arrays_.push_back(*f.arrayRange);
                }
                cell.setValueExplicit(CellValue(std::move(f)), DataType::Formula);
            }
        } else if (!c.covered) {
            cell.setValueExplicit(c.value, c.value.type());
        }
        if (c.columnsSpanned > 1 || c.rowsSpanned > 1)
            merges_.push_back(CellRange(at.column, at.row, std::min(kMaxColumn, at.column + c.columnsSpanned - 1),
                std::min(kMaxRow, at.row + c.rowsSpanned - 1)));
        if (dataOnly_) return;
        if (!c.link.empty()) {
            budget_.spend(c.link.size());
            sheet.setHyperlink(at.toString(), {c.link});
        }
        // A note or picture exists once even if its cell is repeated.
        if (c.comment) sheet.getComments()[at] = std::move(*c.comment);
        c.comment.reset();
        for (Drawing& d : c.drawings) {
            d.anchor = at;
            sheet.getDrawings().push_back(std::move(d));
        }
        c.drawings.clear();
    }

    CellContent cell(xml::Reader& r, const Worksheet& sheet) {
        CellContent out;
        out.covered = r.name() == "covered-table-cell";
        out.style = r.attr("table:style-name", "");
        out.formula = r.attr("table:formula", "");
        out.columnsSpanned = static_cast<std::uint32_t>(
            std::clamp(r.intAttr("table:number-columns-spanned", 1), 1, static_cast<int>(kMaxColumn)));
        out.rowsSpanned = static_cast<std::uint32_t>(
            std::clamp(r.intAttr("table:number-rows-spanned", 1), 1, static_cast<int>(kMaxRow)));
        out.matrixColumns =
            static_cast<std::uint32_t>(std::max(0, r.intAttr("table:number-matrix-columns-spanned", 0)));
        out.matrixRows = static_cast<std::uint32_t>(std::max(0, r.intAttr("table:number-matrix-rows-spanned", 0)));
        const std::string type = r.attr("office:value-type", "");
        const std::string calculated = r.attr("calcext:value-type", "");
        if (type == "float" || type == "percentage" || type == "currency") {
            if (const auto v = text::parseNumber(r.attr("office:value", ""))) out.value = *v;
        } else if (type == "boolean") {
            out.value = r.attr("office:boolean-value", "") == "true";
        } else if (type == "date") {
            const std::string value = r.attr("office:date-value", "");
            if (const auto serial = Date::parse(value)) out.value = *serial;
            else out.value = value;
        } else if (type == "time") {
            if (const auto v = duration(r.attr("office:time-value", ""))) out.value = *v;
        }
        const bool isText = type == "string" || (type.empty() && calculated.empty());
        const auto direct = r.attr("office:string-value");

        RichText rich;
        std::string plain;
        bool formatted = false, first = true;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            const std::string_view tag = r.qualifiedName();
            if (tag == "text:p") {
                if (!first) {
                    plain += '\n';
                    rich.addText("\n");
                }
                first = false;
                paragraph(r, rich, plain, formatted, out.link);
            } else if (tag == "office:annotation" && !dataOnly_) {
                out.comment = annotation(r);
            } else if (tag == "draw:frame" && !dataOnly_) {
                if (auto d = frame(r, sheet)) out.drawings.push_back(std::move(*d));
            } else {
                r.skip();
            }
        }
        if (calculated == "error") {
            // LibreOffice shows its own errors with a number, such as "Err:502".
            const auto code = parseErrorText(plain);
            out.value = code ? *code : plain == "Err:503" ? ErrorCode::Num : ErrorCode::Value;
        } else if (isText && (type == "string" || !plain.empty())) {
            if (formatted && !dataOnly_ && out.formula.empty()) out.value = rich;
            else out.value = direct && !direct->empty() ? *direct : plain;
        }
        return out;
    }

    void paragraph(xml::Reader& r, RichText& rich, std::string& plain, bool& formatted, std::string& link) {
        const int depth = r.depth();
        std::vector<std::string> spans;
        std::vector<bool> isSpan;
        std::string piece;  // consecutive text, spaces and tabs with the same formatting
        const auto flush = [&] {
            if (piece.empty()) return;
            plain += piece;
            if (!spans.empty()) {
                std::string unused;
                rich.addRun(piece, fontOf(inherited("text", spans.back(), unused), workbook_->getStyleByIndex(0).font));
                formatted = true;
            } else {
                rich.addText(piece);
            }
            piece.clear();
        };
        while (true) {
            const Event event = r.next();
            if (event == Event::Eof || (event == Event::End && r.depth() < depth)) return flush();
            if (event == Event::Text) {
                // Line breaks and indentation in the XML collapse into a single space.
                std::string s;
                for (char c : r.text()) {
                    if (c == '\n' || c == '\t' || c == '\r') c = ' ';
                    if (c != ' ' || s.empty() || s.back() != ' ') s += c;
                }
                piece += s;
            } else if (event == Event::End) {
                if (!isSpan.empty()) {
                    if (isSpan.back()) {
                        flush();
                        spans.pop_back();
                    }
                    isSpan.pop_back();
                }
            } else if (event == Event::Start) {
                const std::string_view tag = r.qualifiedName();
                const std::string style = r.attr("text:style-name", "");
                const bool span = tag == "text:span" && !style.empty() && !dataOnly_;
                isSpan.push_back(span);
                if (span) {
                    flush();
                    spans.push_back(style);
                } else if (tag == "text:s")
                    piece.append(static_cast<std::size_t>(std::clamp(r.intAttr("text:c", 1), 1, 32767)), ' ');
                else if (tag == "text:tab") piece += '\t';
                else if (tag == "text:line-break") piece += '\n';
                else if (tag == "text:a") {
                    link = r.attr("xlink:href", "");
                    if (text::startsWith(link, "#")) {
                        // "#'Sheet 1'.A1" → sheet://'Sheet 1'!A1
                        const std::size_t dot = link.rfind('.');
                        link = "sheet://" +
                            (dot == std::string::npos ? link.substr(1)
                                                      : link.substr(1, dot - 1) + "!" + link.substr(dot + 1));
                    }
                }
            }
        }
    }

    /// "PT14H30M05.5S" → fraction of a day
    static std::optional<double> duration(std::string_view s) {
        bool negative = false;
        if (text::startsWith(s, "-")) negative = true, s.remove_prefix(1);
        if (!text::startsWith(s, "P")) return std::nullopt;
        s.remove_prefix(1);
        double total = 0;
        bool time = false;
        while (!s.empty()) {
            if (s.front() == 'T') {
                time = true;
                s.remove_prefix(1);
                continue;
            }
            std::size_t n = 0;
            while (n < s.size() && (text::isDigit(s[n]) || s[n] == '.')) ++n;
            const auto v = text::parseNumber(s.substr(0, n));
            if (!v || n >= s.size()) return std::nullopt;
            const char unit = s[n];
            total += *v * (unit == 'D' ? 86400 : unit == 'H' ? 3600 : unit == 'M' && time ? 60 : unit == 'S' ? 1 : 0);
            s.remove_prefix(n + 1);
        }
        return (negative ? -total : total) / 86400;
    }

    Comment annotation(xml::Reader& r) {
        Comment c;
        c.visible = r.attr("office:display", "false") == "true";
        if (const auto w = points(r.attr("svg:width", "")))
            c.width = static_cast<int>(std::lround(std::clamp(*w * 4 / 3, 10.0, 5000.0)));
        if (const auto h = points(r.attr("svg:height", "")))
            c.height = static_cast<int>(std::lround(std::clamp(*h * 4 / 3, 10.0, 5000.0)));
        std::string plain, link;
        bool formatted = false, first = true;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (r.qualifiedName() == "dc:creator") {
                c.author = r.readText();
            } else if (r.qualifiedName() == "text:p") {
                if (!first) c.text.addText("\n");
                first = false;
                paragraph(r, c.text, plain, formatted, link);
            } else {
                r.skip();
            }
        }
        return c;
    }

    std::optional<Drawing> frame(xml::Reader& r, const Worksheet&) const {
        const auto pixels = [&](std::string_view attribute) {
            return static_cast<int>(
                std::lround(std::clamp(points(r.attr(attribute, "")).value_or(0) * 4 / 3, 0.0, 30000.0)));
        };
        Drawing d;
        d.name = r.attr("draw:name", "");
        d.width = pixels("svg:width");
        d.height = pixels("svg:height");
        d.offsetX = pixels("svg:x");
        d.offsetY = pixels("svg:y");
        std::string href;
        bool isObject = false;
        const int depth = r.depth();
        while (r.nextChild(depth)) {
            if (r.name() == "image" && href.empty()) href = r.attr("xlink:href", "");
            if (r.name() == "object" || r.name() == "object-ole") isObject = true;
            r.skip();
        }
        if (isObject) return std::nullopt;  // chart: the picture is only its preview
        if (text::startsWith(href, "./")) href.erase(0, 2);
        if (href.empty() || !archive_.contains(href)) return std::nullopt;
        d.data = archive_.read(href);
        d.extension = io::imageExtension(d.data, href);
        if (d.extension == "jpg") d.extension = "jpeg";
        return d;
    }

    // --- Workbook level -----------------------------------------------------------------------

    void databaseRange(xml::Reader& r) {
        if (r.attr("table:display-filter-buttons", "false") != "true") return;
        const auto [name, body] =
            splitSheetReference(ods::fromOpenFormula("of:=[" + r.attr("table:target-range-address", "") + "]"));
        Worksheet* sheet = workbook_->getSheetByName(name);
        if (const auto range = CellRange::tryParse(body); sheet && range) sheet->setAutoFilter(range->toString());
    }

    void settings() {
        if (!archive_.contains("settings.xml")) return;
        const std::string xml = archive_.read("settings.xml");
        xml::Reader r(xml);
        Worksheet* sheet = nullptr;
        bool tables = false;
        int tablesDepth = 0;
        std::uint32_t x = 0, y = 0;
        bool splitX = false, splitY = false;
        const auto apply = [&] {
            if (sheet && ((splitX && x > 0) || (splitY && y > 0)) && x < kMaxColumn && y < kMaxRow)
                sheet->freezePane(CellAddress{(splitX ? x : 0) + 1, (splitY ? y : 0) + 1}.toString());
            sheet = nullptr;
            x = y = 0;
            splitX = splitY = false;
        };
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event == Event::End && tables && r.depth() < tablesDepth) {
                apply();
                tables = false;
            }
            if (event != Event::Start) continue;
            const std::string name = r.attr("config:name", "");
            if (r.name() == "config-item-map-named" && name == "Tables") {
                tables = true;
                tablesDepth = r.depth();
            } else if (tables && r.name() == "config-item-map-entry") {
                apply();
                sheet = workbook_->getSheetByName(name);
            } else if (r.name() == "config-item") {
                const std::string value = r.readText();
                const auto number = static_cast<std::uint32_t>(
                    std::max(0LL, std::min(2000000LL, text::parseInteger(value).value_or(0))));
                if (name == "ActiveTable") {
                    if (const Worksheet* active = workbook_->getSheetByName(value))
                        workbook_->setActiveSheetIndex(workbook_->getIndex(*active));
                } else if (!sheet) {
                    continue;
                } else if (name == "HorizontalSplitMode") splitX = number == 2;
                else if (name == "VerticalSplitMode") splitY = number == 2;
                else if (name == "HorizontalSplitPosition") x = number;
                else if (name == "VerticalSplitPosition") y = number;
                else if (name == "ShowGrid") sheet->showGridlines = value == "true";
                else if (name == "ZoomValue" && number >= 10 && number <= 400)
                    sheet->zoomScale = static_cast<int>(number);
            }
        }
    }

    void meta() {
        if (!archive_.contains("meta.xml")) return;
        const std::string xml = archive_.read("meta.xml");
        xml::Reader r(xml);
        DocumentProperties& p = workbook_->getProperties();
        const auto time = [](const std::string& s, std::time_t fallback) {
            return Date::fromIso8601(s).value_or(fallback);
        };
        for (Event event = r.next(); event != Event::Eof; event = r.next()) {
            if (event != Event::Start) continue;
            const std::string tag(r.qualifiedName());
            if (tag == "dc:title") p.title = r.readText();
            else if (tag == "dc:subject") p.subject = r.readText();
            else if (tag == "dc:description") p.description = r.readText();
            else if (tag == "meta:initial-creator") p.creator = r.readText();
            else if (tag == "dc:creator") p.lastModifiedBy = r.readText();
            else if (tag == "meta:keyword") p.keywords = r.readText();
            else if (tag == "meta:creation-date") p.created = time(r.readText(), p.created);
            else if (tag == "dc:date") p.modified = time(r.readText(), p.modified);
        }
    }

    static constexpr std::uint64_t kMaxRepeatedCells = 4000000;
    static constexpr std::uint64_t kRowCost = 96;  ///< approximate size of a row record in memory

    const zip::ZipReader& archive_;
    detail::Budget& budget_;
    bool dataOnly_;
    std::uint64_t repeated_ = 0;
    Workbook* workbook_ = nullptr;
    std::map<std::string, RawStyle> raw_;
    std::map<std::string, RawStyle> defaults_;
    std::map<std::string, std::string> fonts_;
    std::map<std::string, NumberStyle> numbers_;
    std::map<std::string, std::uint32_t> resolved_;
    std::vector<std::tuple<std::string, std::string, std::string>> names_;
    std::vector<Worksheet*> hidden_;
    std::vector<CellRange> arrays_;
    std::vector<CellRange> merges_;
};

}  // namespace

std::vector<std::string> OdsReader::listWorksheetNamesFromMemory(std::string_view data) {
    detail::Budget budget(maxExpandedSize_);
    const zip::ZipReader archive(data, &budget);
    const std::string content = archive.read("content.xml");
    std::vector<std::string> names;
    xml::Reader r(content);
    for (Event event = r.next(); event != Event::Eof; event = r.next()) {
        if (event != Event::Start || r.qualifiedName() != "table:table") continue;
        names.push_back(r.attr("table:name", ""));
        r.skip();
    }
    return names;
}

std::unique_ptr<Workbook> OdsReader::loadFromMemory(std::string_view data) {
    detail::Budget budget(maxExpandedSize_);
    const zip::ZipReader archive(data, &budget);
    if (!archive.contains("content.xml")) throw ReaderException("Not an ODS file: content.xml is missing");
    return OdsParser(archive, budget, readDataOnly_)
        .load([this](const std::string& name) { return wantsSheet(name); },
            [this](std::uint32_t c, std::uint32_t r, const std::string& name) { return wantsCell(c, r, name); });
}

}  // namespace sharpexcel
