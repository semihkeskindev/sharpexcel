#include "convert.hpp"

#include <algorithm>
#include <climits>
#include <cmath>

#include "io/ooxml.hpp"
#include "util/text.hpp"

namespace sharpexcel_php {

using namespace sharpexcel;

// --- Single values ------------------------------------------------------------------------------

namespace {

[[noreturn]] void wrongType(const zval* value) {
    throw Exception(std::string("Expected a scalar value, got ") + zend_zval_type_name(value));
}

const zval* plain(const zval* value) noexcept { return Z_TYPE_P(value) == IS_REFERENCE ? Z_REFVAL_P(value) : value; }

int clampInt(zend_long v) noexcept { return static_cast<int>(std::clamp<zend_long>(v, INT_MIN, INT_MAX)); }

}  // namespace

std::string textOf(const zval* value) {
    value = plain(value);
    switch (Z_TYPE_P(value)) {
        case IS_STRING: return std::string(Z_STRVAL_P(value), Z_STRLEN_P(value));
        case IS_LONG: return std::to_string(Z_LVAL_P(value));
        case IS_DOUBLE: return text::numberToText(Z_DVAL_P(value));  // not affected by the decimal comma of the locale
        case IS_TRUE: return "1";
        case IS_FALSE:
        case IS_NULL:
        case IS_UNDEF: return "";
        default: wrongType(value);
    }
}

double numberOf(const zval* value) {
    value = plain(value);
    switch (Z_TYPE_P(value)) {
        case IS_STRING: return zend_strtod(Z_STRVAL_P(value), nullptr);
        case IS_LONG: return static_cast<double>(Z_LVAL_P(value));
        case IS_DOUBLE: return Z_DVAL_P(value);
        case IS_TRUE: return 1;
        case IS_FALSE:
        case IS_NULL:
        case IS_UNDEF: return 0;
        default: wrongType(value);
    }
}

zend_long integerOf(const zval* value) {
    value = plain(value);
    if (Z_TYPE_P(value) == IS_LONG) return Z_LVAL_P(value);
    const double v = numberOf(value);
    if (std::isnan(v)) return 0;
    return static_cast<zend_long>(std::clamp(v, -9.0e15, 9.0e15));
}

bool truthOf(const zval* value) {
    value = plain(value);
    switch (Z_TYPE_P(value)) {
        case IS_TRUE: return true;
        case IS_FALSE:
        case IS_NULL:
        case IS_UNDEF: return false;
        case IS_LONG: return Z_LVAL_P(value) != 0;
        case IS_DOUBLE: return Z_DVAL_P(value) != 0;
        case IS_STRING: return Z_STRLEN_P(value) > 1 || (Z_STRLEN_P(value) == 1 && Z_STRVAL_P(value)[0] != '0');
        default: wrongType(value);
    }
}

void setText(zval* out, std::string_view s) {
    if (s.empty()) {
        ZVAL_EMPTY_STRING(out);
        return;
    }
    protect([&] { ZVAL_STRINGL(out, s.data(), s.size()); });
}

void setRichText(zval* out, const RichText& rich, const Workbook* book) {
    ListOut runs(out, rich.runs().size());
    for (const RichText::Run& run : rich.runs()) {
        ArrayOut entry = runs.array(2);
        entry.text("text", run.text);
        zval* const font = entry.slot("font");
        if (run.font && book) setFont(font, *run.font, *book);
    }
}

void setNumber(zval* out, double value) {
    // Like PHPExcel: a cell with 120 becomes int 120, not 120.0 (it matters for json_encode and ===).
    if (std::fabs(value) <= 9007199254740992.0 && value == std::floor(value) && sizeof(zend_long) == 8) {
        ZVAL_LONG(out, static_cast<zend_long>(value));
    } else {
        ZVAL_DOUBLE(out, value);
    }
}

void setValue(zval* out, const CellValue& value, const Workbook* book) {
    switch (value.type()) {
        case DataType::Null: ZVAL_NULL(out); break;
        case DataType::Number: setNumber(out, value.number()); break;
        case DataType::Boolean: ZVAL_BOOL(out, value.boolean()); break;
        case DataType::String: setText(out, value.string()); break;
        case DataType::Error: setText(out, errorText(value.error())); break;
        case DataType::RichText: setRichText(out, value.richText(), book); break;
        case DataType::Formula: setText(out, "=" + value.formula().text); break;
    }
}

bool isAutomatic(std::string_view type) noexcept { return type == "auto"; }

/// PHPExcel's default rule: "12.5" and "1e5" are numbers; "007" and integers longer than 19 digits (card
/// numbers, IBANs) stay text.
std::optional<double> numericText(std::string_view s) {
    const std::string_view body = !s.empty() && (s[0] == '+' || s[0] == '-') ? s.substr(1) : s;
    if (body.empty() || !(text::isDigit(body[0]) || body[0] == '.')) return std::nullopt;
    if (body.size() > 1 && body[0] == '0' && body[1] != '.') return std::nullopt;
    const auto number = text::parseNumber(s);
    if (!number) return std::nullopt;
    if (body.find('.') == std::string_view::npos && *number > static_cast<double>(ZEND_LONG_MAX)) return std::nullopt;
    return number;
}

namespace {

/// Excel's limit per cell; PHPExcel silently cuts longer text too.
std::string cellText(std::string s) {
    constexpr std::size_t kLimit = 32767;
    if (s.size() > kLimit && text::utf16Length(s) > kLimit) {
        std::size_t units = 0, at = 0;
        while (at < s.size()) {
            std::size_t next = at;
            units += text::decodeUtf8(s, next) >= 0x10000 ? 2 : 1;
            if (units > kLimit) break;
            at = next;
        }
        s.resize(at);
    }
    if (s.find('\r') != std::string::npos)
        s = text::replaceAll(text::replaceAll(std::move(s), "\r\n", "\n"), "\r", "\n");
    return s;
}

CellValue defaultValue(const zval* value, bool formulas) {
    switch (Z_TYPE_P(value)) {
        case IS_NULL:
        case IS_UNDEF: return {};
        case IS_TRUE: return true;
        case IS_FALSE: return false;
        case IS_LONG:
        case IS_DOUBLE: return numberOf(value);
        case IS_ARRAY: return richTextOf(value);
        case IS_STRING: {
            const std::string_view s(Z_STRVAL_P(value), Z_STRLEN_P(value));
            if (formulas && s.size() > 1 && s[0] == '=') return Formula(std::string(s));
            if (!s.empty() && s[0] == '#') {
                if (const auto code = parseErrorText(s)) return *code;
            }
            if (const auto number = numericText(s)) return *number;
            return cellText(std::string(s));
        }
        default: wrongType(value);
    }
}

}  // namespace

CellValue valueOf(const zval* value, std::string_view type) {
    value = plain(value);
    if (type.empty()) return defaultValue(value, true);
    if (type == "data") return defaultValue(value, false);
    if (type == "null" || Z_TYPE_P(value) == IS_NULL) return {};
    if (Z_TYPE_P(value) == IS_ARRAY) return richTextOf(value);
    if (type == "s" || type == "str" || type == "inlineStr") return cellText(textOf(value));
    if (type == "n") return numberOf(value);
    if (type == "b") return truthOf(value);
    if (type == "f") {
        const std::string formula = textOf(value);
        return formula.empty() ? CellValue() : CellValue(Formula(formula));
    }
    if (type == "e") return parseErrorText(textOf(value)).value_or(ErrorCode::Null);
    throw Exception("Invalid datatype: " + std::string(type));
}

// --- Arrays -----------------------------------------------------------------------------------------------

ArrayOut::ArrayOut(zval* out, std::uint32_t size) : out_(out) {
    protect([&] { array_init_size(out, size); });
}
void ArrayOut::text(const char* key, std::string_view value) { setText(slot(key), value); }
void ArrayOut::number(const char* key, double value) { ZVAL_DOUBLE(slot(key), value); }
void ArrayOut::integer(const char* key, zend_long value) { ZVAL_LONG(slot(key), value); }
void ArrayOut::boolean(const char* key, bool value) { ZVAL_BOOL(slot(key), value); }
zval* ArrayOut::slot(const char* key) {
    zval* added = nullptr;
    protect([&] {
        zval empty;
        ZVAL_NULL(&empty);
        added = zend_hash_str_update(Z_ARRVAL_P(out_), key, std::strlen(key), &empty);
    });
    return added;
}
zval* ArrayOut::slot(zend_ulong index) {
    zval* added = nullptr;
    protect([&] {
        zval empty;
        ZVAL_NULL(&empty);
        added = zend_hash_index_update(Z_ARRVAL_P(out_), index, &empty);
    });
    return added;
}

ListOut::ListOut(zval* out, std::size_t size) : out_(out) {
    protect([&] { array_init_size(out, static_cast<std::uint32_t>(std::min<std::size_t>(size, 1u << 20))); });
}
zval* ListOut::slot() {
    zval* added = nullptr;
    protect([&] {
        zval empty;
        ZVAL_NULL(&empty);
        added = zend_hash_next_index_insert(Z_ARRVAL_P(out_), &empty);
    });
    if (!added) throw Exception("Array is too large");
    return added;
}

ArrayIn::ArrayIn(const zval* array, const char* what) {
    array = plain(array);
    if (Z_TYPE_P(array) != IS_ARRAY)
        throw Exception(std::string("Expected an array for ") + what + ", got " + zend_zval_type_name(array));
    table_ = Z_ARRVAL_P(array);
}
zval* ArrayIn::find(const char* key) const {
    zval* found = zend_hash_str_find(table_, key, std::strlen(key));
    return found && Z_TYPE_P(found) == IS_REFERENCE ? Z_REFVAL_P(found) : found;
}
bool ArrayIn::read(const char* key, std::string& target) const {
    const zval* v = find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return false;
    target = textOf(v);
    return true;
}
bool ArrayIn::read(const char* key, bool& target) const {
    const zval* v = find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return false;
    target = truthOf(v);
    return true;
}
bool ArrayIn::read(const char* key, int& target) const {
    const zval* v = find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return false;
    target = clampInt(integerOf(v));
    return true;
}
bool ArrayIn::read(const char* key, double& target) const {
    const zval* v = find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return false;
    target = numberOf(v);
    return true;
}

namespace {

template <class F>
void each(HashTable* table, F&& f) {
    zval* item;
    ZEND_HASH_FOREACH_VAL(table, item) { f(static_cast<const zval*>(plain(item))); }
    ZEND_HASH_FOREACH_END();
}

/// Converts the name of an option to its enumerator; an unknown name is an error.
template <class E, std::size_t N>
void choose(const ArrayIn& in, const char* key, E& target, const std::string_view (&names)[N]) {
    std::string name;
    if (!in.read(key, name) || name.empty()) return;
    for (std::size_t i = 0; i < N; ++i) {
        if (names[i] == name) {
            target = static_cast<E>(i);
            return;
        }
    }
    throw Exception(std::string("Invalid value for '") + key + "': '" + name + "'");
}

std::string joined(const std::vector<CellRange>& ranges) {
    std::string out;
    for (const CellRange& r : ranges) out += (out.empty() ? "" : " ") + r.toString();
    return out;
}

}  // namespace

std::vector<CellRange> rangesOf(std::string_view s) {
    std::string list(s);
    std::replace(list.begin(), list.end(), ',', ' ');
    std::vector<CellRange> out;
    for (std::string_view part : text::split(list, ' ')) {
        if (!part.empty()) out.push_back(CellRange::parse(part));
    }
    if (out.empty()) throw Exception("Empty cell range");
    return out;
}

// --- Styles
// ----------------------------------------------------------------------------------------------------

namespace {

/// In PHPExcel, gradient fills are among the pattern names too.
std::string_view fillName(FillType type) {
    if (type == FillType::GradientLinear) return "linear";
    if (type == FillType::GradientPath) return "path";
    return ooxml::toName(ooxml::kPatterns, type);
}

FillType fillOf(const std::string& name) {
    if (name == "linear") return FillType::GradientLinear;
    if (name == "path") return FillType::GradientPath;
    for (std::size_t i = 0; i < std::size(ooxml::kPatterns); ++i) {
        if (ooxml::kPatterns[i] == name) return static_cast<FillType>(i);
    }
    throw Exception("Invalid fill type: '" + name + "'");
}

/// ["rgb" => "FF0000"], ["argb" => "FFFF0000"] or just "FFFF0000". An empty value is the automatic color.
bool readColor(const ArrayIn& in, const char* key, Color& target) {
    const zval* v = in.find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return false;
    std::string hex;
    if (Z_TYPE_P(v) == IS_ARRAY) {
        const ArrayIn color(v);
        if (!color.read("argb", hex) && !color.read("rgb", hex)) return false;
    } else {
        hex = textOf(v);
    }
    target = hex.empty() ? Color() : Color(hex);
    return true;
}

void setBorder(ArrayOut& out, const char* key, const Border& border, const Workbook& book) {
    ArrayOut entry = out.array(key, 2);
    entry.text("style", ooxml::toName(ooxml::kBorderStyles, border.style));
    setColor(entry, "color", border.color, book);
}

void readBorder(const zval* values, Border& border) {
    if (Z_TYPE_P(values) != IS_ARRAY) return;
    const ArrayIn in(values);
    choose(in, "style", border.style, ooxml::kBorderStyles);
    choose(in, "borderStyle", border.style, ooxml::kBorderStyles);
    readColor(in, "color", border.color);
}

/// "protected" / "unprotected" / "inherit" or a boolean.
void readProtection(const ArrayIn& in, const char* key, bool& target, bool inherited) {
    const zval* v = in.find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return;
    if (Z_TYPE_P(v) != IS_STRING) {
        target = truthOf(v);
        return;
    }
    const std::string name = textOf(v);
    target = name == "protected" || (name != "unprotected" && (name == "inherit" ? inherited : truthOf(v)));
}

}  // namespace

void setColor(ArrayOut& out, const char* key, const Color& color, const Workbook& book) {
    // Theme colors are returned as the resulting color too; PHPExcel does the same when it reads the theme.
    out.array(key, 1).text("argb", text::hex(color.resolve(book.theme.colors.data()), 8));
}

void setFont(zval* out, const Font& f, const Workbook& book) {
    ArrayOut a(out, 9);
    a.text("name", f.name);
    a.number("size", f.size);
    a.boolean("bold", f.bold);
    a.boolean("italic", f.italic);
    a.text("underline", ooxml::toName(ooxml::kUnderlines, f.underline));
    a.boolean("strike", f.strikethrough);
    a.boolean("superScript", f.superscript);
    a.boolean("subScript", f.subscript);
    setColor(a, "color", f.color, book);
}

void setStyle(zval* out, const Style& s, const Workbook& book) {
    ArrayOut a(out, 8);
    setFont(a.slot("font"), s.font, book);
    {
        ArrayOut fill = a.array("fill", 4);
        fill.text("type", fillName(s.fill.type));
        fill.number("rotation", s.fill.rotation);
        const bool empty = s.fill.type == FillType::None;
        setColor(fill, "startcolor", empty && s.fill.startColor.isAuto() ? Color::argb(0xFFFFFFFF) : s.fill.startColor,
            book);
        setColor(fill, "endcolor", s.fill.endColor, book);
    }
    {
        ArrayOut borders = a.array("borders", 6);
        setBorder(borders, "left", s.borders.left, book);
        setBorder(borders, "right", s.borders.right, book);
        setBorder(borders, "top", s.borders.top, book);
        setBorder(borders, "bottom", s.borders.bottom, book);
        setBorder(borders, "diagonal", s.borders.diagonal, book);
        borders.integer("diagonaldirection", (s.borders.diagonalUp ? 1 : 0) | (s.borders.diagonalDown ? 2 : 0));
    }
    {
        ArrayOut alignment = a.array("alignment", 7);
        alignment.text("horizontal", ooxml::toName(ooxml::kHorizontal, s.alignment.horizontal));
        alignment.text("vertical", ooxml::toName(ooxml::kVertical, s.alignment.vertical));
        // PHPExcel represents vertically stacked text as -165.
        alignment.integer("rotation", s.alignment.textRotation == 255 ? -165 : s.alignment.textRotation);
        alignment.boolean("wrap", s.alignment.wrapText);
        alignment.boolean("shrinkToFit", s.alignment.shrinkToFit);
        alignment.integer("indent", s.alignment.indent);
        alignment.integer("readorder", s.alignment.readingOrder);
    }
    a.array("numberformat", 1).text("code", s.numberFormat);
    {
        ArrayOut protection = a.array("protection", 2);
        protection.text("locked", s.protection.locked ? "protected" : "unprotected");
        protection.text("hidden", s.protection.hidden ? "protected" : "unprotected");
    }
    a.boolean("quotePrefix", s.quotePrefix);
}

/// Nested array; nullptr if missing or null. A value that is not an array is not skipped silently.
static const zval* subarray(const ArrayIn& in, const char* key) {
    const zval* v = in.find(key);
    if (!v || Z_TYPE_P(v) == IS_NULL) return nullptr;
    if (Z_TYPE_P(v) != IS_ARRAY)
        throw Exception(std::string("Expected an array for ") + key + ", got " + zend_zval_type_name(v));
    return v;
}

void applyFont(Font& f, const zval* values) {
    const ArrayIn in(values, "font");
    std::string name;
    if (in.read("name", name) && !name.empty()) f.name = text::firstBytes(name, 255);
    double size = 0;
    if (in.read("size", size)) f.size = std::isfinite(size) && size > 0 ? std::clamp(size, 1.0, 409.0) : 10;
    in.read("bold", f.bold);
    in.read("italic", f.italic);
    if (const zval* u = in.find("underline"); u && Z_TYPE_P(u) != IS_NULL) {
        if (Z_TYPE_P(u) == IS_STRING) choose(in, "underline", f.underline, ooxml::kUnderlines);
        else f.underline = truthOf(u) ? Underline::Single : Underline::None;
    }
    in.read("strike", f.strikethrough);
    if (in.read("superScript", f.superscript) && f.superscript) f.subscript = false;
    if (in.read("subScript", f.subscript) && f.subscript) f.superscript = false;
    readColor(in, "color", f.color);
}

void applyStyle(Style& s, const zval* values, unsigned edges) {
    const ArrayIn in(values, "style");
    if (const zval* font = subarray(in, "font")) applyFont(s.font, font);
    if (const zval* fill = subarray(in, "fill")) {
        const ArrayIn f(fill);
        const bool isNew = s.fill.type == FillType::None;
        std::string type;
        if (f.read("type", type) && !type.empty()) s.fill.type = fillOf(type);
        if (f.read("rotation", s.fill.rotation) && !std::isfinite(s.fill.rotation)) s.fill.rotation = 0;
        readColor(f, "startcolor", s.fill.startColor);
        readColor(f, "endcolor", s.fill.endColor);
        Color both;
        if (readColor(f, "color", both)) s.fill.startColor = s.fill.endColor = both;
        // PHPExcel's colors for a fill that was given only a type; an automatic color would turn a solid fill black.
        if (isNew && s.fill.type != FillType::None) {
            if (s.fill.startColor.isAuto()) s.fill.startColor = Color::argb(0xFFFFFFFF);
            if (s.fill.endColor.isAuto()) s.fill.endColor = Color::argb(0xFF000000);
        }
        if (s.fill.type == FillType::Solid) s.fill.endColor = Color();
    }
    if (const zval* borders = subarray(in, "borders")) {
        const ArrayIn b(borders);
        // The most specific definition of each edge applies: left, then outline, then allborders. A single edge
        // is applied to the outer border of the range, not to every cell in it (PHPExcel's behavior).
        const auto side = [&](unsigned edge, const char* own, const char* inner, Border& target) {
            const bool outer = edges & edge;
            for (const char* key : {outer ? own : inner, outer ? "outline" : "inside", "allborders", "allBorders"}) {
                const zval* v = subarray(b, key);
                if (!v) continue;
                readBorder(v, target);
                return;
            }
        };
        side(detail::EdgeLeft, "left", "vertical", s.borders.left);
        side(detail::EdgeRight, "right", "vertical", s.borders.right);
        side(detail::EdgeTop, "top", "horizontal", s.borders.top);
        side(detail::EdgeBottom, "bottom", "horizontal", s.borders.bottom);
        if (const zval* v = subarray(b, "diagonal")) readBorder(v, s.borders.diagonal);
        int direction = 0;
        if (b.read("diagonaldirection", direction) || b.read("diagonalDirection", direction)) {
            s.borders.diagonalUp = direction & 1;
            s.borders.diagonalDown = direction & 2;
        }
    }
    if (const zval* alignment = subarray(in, "alignment")) {
        const ArrayIn a(alignment);
        choose(a, "horizontal", s.alignment.horizontal, ooxml::kHorizontal);
        choose(a, "vertical", s.alignment.vertical, ooxml::kVertical);
        int rotation = 0;
        if (a.read("rotation", rotation) || a.read("textRotation", rotation)) {
            if (rotation == 255 || rotation == -165) s.alignment.textRotation = 255;
            else if (rotation >= -90 && rotation <= 90) s.alignment.textRotation = rotation;
            else throw Exception("Text rotation should be a value between -90 and 90.");
        }
        a.read("wrap", s.alignment.wrapText);
        a.read("wrapText", s.alignment.wrapText);
        a.read("shrinkToFit", s.alignment.shrinkToFit);
        if (a.read("indent", s.alignment.indent)) {
            s.alignment.indent = std::clamp(s.alignment.indent, 0, 250);
            const auto h = s.alignment.horizontal;
            if (s.alignment.indent > 0 && h != HorizontalAlignment::General && h != HorizontalAlignment::Left &&
                h != HorizontalAlignment::Right)
                s.alignment.indent = 0;
        }
        if (a.read("readorder", s.alignment.readingOrder))
            s.alignment.readingOrder = std::clamp(s.alignment.readingOrder, 0, 2);
    }
    if (const zval* format = subarray(in, "numberformat")) {
        std::string code;
        if (ArrayIn(format).read("code", code)) {
            if (code.size() > 1024) throw Exception("Number format code is too long");
            s.numberFormat = code.empty() ? "General" : code;
        }
    }
    if (const zval* protection = subarray(in, "protection")) {
        const ArrayIn p(protection);
        readProtection(p, "locked", s.protection.locked, true);
        readProtection(p, "hidden", s.protection.hidden, false);
    }
    in.read("quotePrefix", s.quotePrefix);
}

DifferentialStyle differentialOf(const zval* values) {
    DifferentialStyle d;
    const ArrayIn in(values, "style");
    if (const zval* font = subarray(in, "font")) {
        const ArrayIn f(font);
        bool flag = false;
        if (f.read("bold", flag)) d.bold = flag;
        if (f.read("italic", flag)) d.italic = flag;
        if (f.read("strike", flag)) d.strikethrough = flag;
        Font full;
        if (const zval* u = f.find("underline"); u && Z_TYPE_P(u) != IS_NULL) {
            applyFont(full, font);
            d.underline = full.underline;
        }
        Color color;
        if (readColor(f, "color", color)) d.fontColor = color;
    }
    if (const zval* format = subarray(in, "numberformat")) {
        std::string code;
        if (ArrayIn(format).read("code", code) && !code.empty()) d.numberFormat = code;
    }
    if (const zval* fill = subarray(in, "fill")) {
        const ArrayIn f(fill);
        Fill result;
        std::string type;
        if (f.read("type", type) && !type.empty()) result.type = fillOf(type);
        const bool start = readColor(f, "startcolor", result.startColor),
                   end = readColor(f, "endcolor", result.endColor), both = readColor(f, "color", result.startColor);
        if (start || end || both || result.type != FillType::None) {
            // Excel reads the solid fill of a conditional format from the "end" color, and PHPExcel code mostly
            // sets only that one too.
            if (result.type == FillType::None) result.type = FillType::Solid;
            if (result.type == FillType::Solid && end && (!start || result.startColor.isAuto()))
                result.startColor = result.endColor;
            d.fill = result;
        }
    }
    if (const zval* borders = subarray(in, "borders")) {
        Style full;
        applyStyle(full, values, 15);
        if (full.borders != Borders()) d.borders = full.borders;
    }
    return d;
}

RichText richTextOf(const zval* runs) {
    RichText rich;
    each(ArrayIn(runs, "rich text").table(), [&](const zval* item) {
        if (Z_TYPE_P(item) != IS_ARRAY) {
            rich.addText(textOf(item));
            return;
        }
        const ArrayIn run(item);
        std::string piece;
        run.read("text", piece);
        const zval* font = run.find("font");
        if (font && Z_TYPE_P(font) == IS_ARRAY) {
            Font f;
            applyFont(f, font);
            rich.addRun(cellText(std::move(piece)), f);
        } else {
            rich.addText(cellText(std::move(piece)));
        }
    });
    return rich;
}

// --- Groups of settings
// -------------------------------------------------------------------------------------------

namespace {

void getSheet(zval* out, Worksheet& s) {
    ArrayOut a(out, 16);
    a.text("state", ooxml::toName(ooxml::kStates, s.getSheetState()));
    if (s.tabColor) a.text("tabColor", text::hex(s.tabColor->resolve(s.getWorkbook().theme.colors.data()), 8));
    else a.null("tabColor");
    a.boolean("showGridlines", s.showGridlines);
    a.boolean("showHeadings", s.showHeadings);
    a.boolean("showZeros", s.showZeros);
    a.boolean("rightToLeft", s.rightToLeft);
    a.integer("zoomScale", s.zoomScale);
    a.text("viewMode", ooxml::toName(ooxml::kViewModes, s.viewMode));
    a.boolean("summaryBelow", s.summaryBelow);
    a.boolean("summaryRight", s.summaryRight);
    a.number("defaultColumnWidth", s.defaultColumnWidth);
    a.number("defaultRowHeight", s.defaultRowHeight);
    a.text("freezePane", s.getFreezePane() ? s.getFreezePane()->toString() : "");
    a.text("selection", s.selection.toString());
}

void setSheet(Worksheet& s, const ArrayIn& in) {
    SheetState state = s.getSheetState();
    choose(in, "state", state, ooxml::kStates);
    if (state != s.getSheetState()) s.setSheetState(state);
    if (const zval* color = in.find("tabColor")) {
        const std::string hex = Z_TYPE_P(color) == IS_NULL ? "" : textOf(color);
        if (hex.empty()) s.tabColor.reset();
        else s.tabColor = Color(hex);
    }
    in.read("showGridlines", s.showGridlines);
    in.read("showHeadings", s.showHeadings);
    in.read("showZeros", s.showZeros);
    in.read("rightToLeft", s.rightToLeft);
    if (int zoom = 0; in.read("zoomScale", zoom)) s.zoomScale = std::clamp(zoom, 10, 400);
    choose(in, "viewMode", s.viewMode, ooxml::kViewModes);
    in.read("summaryBelow", s.summaryBelow);
    in.read("summaryRight", s.summaryRight);
    const auto size = [&](const char* key, double& target, double most) {
        double v = 0;
        if (in.read(key, v)) target = v >= 0 ? std::min(v, most) : -1;  // NaN becomes -1 too
    };
    size("defaultColumnWidth", s.defaultColumnWidth, 255);
    size("defaultRowHeight", s.defaultRowHeight, 409.5);
    std::string cell;
    if (in.read("freezePane", cell)) {
        if (cell.empty()) s.unfreezePane();
        else s.freezePane(cell);
    }
    if (in.read("selection", cell) && !cell.empty()) s.selection = rangesOf(cell).front();
}

void setPair(ArrayOut& a, const char* key, const std::optional<std::pair<std::uint32_t, std::uint32_t>>& pair) {
    if (!pair) return a.null(key);
    ListOut item = a.list(key, 2);
    ZVAL_LONG(item.slot(), pair->first);
    ZVAL_LONG(item.slot(), pair->second);
}

void readPair(const ArrayIn& in, const char* key, std::optional<std::pair<std::uint32_t, std::uint32_t>>& target,
    std::uint32_t most) {
    const zval* v = in.find(key);
    if (!v) return;
    target.reset();
    if (Z_TYPE_P(v) != IS_ARRAY) return;
    std::vector<zend_long> numbers;
    each(Z_ARRVAL_P(v), [&](const zval* item) { numbers.push_back(integerOf(item)); });
    if (numbers.size() < 2 || numbers[0] <= 0 || numbers[1] <= 0) return;
    if (numbers[0] > most || numbers[1] > most) throw Exception(std::string("Out of range: ") + key);
    target.emplace(static_cast<std::uint32_t>(std::min(numbers[0], numbers[1])),
        static_cast<std::uint32_t>(std::max(numbers[0], numbers[1])));
}

void getPage(zval* out, const PageSetup& p) {
    ArrayOut a(out, 16);
    a.text("orientation", ooxml::toName(ooxml::kOrientations, p.orientation));
    a.integer("paperSize", p.paperSize);
    a.integer("scale", p.scale);
    a.boolean("fitToPage", p.fitToPage);
    a.integer("fitToWidth", p.fitToWidth);
    a.integer("fitToHeight", p.fitToHeight);
    a.boolean("horizontalCentered", p.horizontalCentered);
    a.boolean("verticalCentered", p.verticalCentered);
    a.boolean("printGridlines", p.printGridlines);
    a.boolean("printHeadings", p.printHeadings);
    a.integer("firstPageNumber", p.firstPageNumber);
    {
        ListOut areas = a.list("printArea", p.printArea.size());
        for (const CellRange& r : p.printArea) areas.text(r.toString());
    }
    setPair(a, "repeatRows", p.repeatRows);
    setPair(a, "repeatColumns", p.repeatColumns);
}

void setPage(PageSetup& p, const ArrayIn& in) {
    choose(in, "orientation", p.orientation, ooxml::kOrientations);
    const auto bounded = [&](const char* key, int& target, int least, int most) {
        if (in.read(key, target)) target = std::clamp(target, least, most);
    };
    bounded("paperSize", p.paperSize, 0, 65535);
    bounded("scale", p.scale, 10, 400);
    in.read("fitToPage", p.fitToPage);
    bounded("fitToWidth", p.fitToWidth, 0, 32767);
    bounded("fitToHeight", p.fitToHeight, 0, 32767);
    in.read("horizontalCentered", p.horizontalCentered);
    in.read("verticalCentered", p.verticalCentered);
    in.read("printGridlines", p.printGridlines);
    in.read("printHeadings", p.printHeadings);
    bounded("firstPageNumber", p.firstPageNumber, -1, 32767);
    if (const zval* areas = subarray(in, "printArea")) {
        std::vector<CellRange> ranges;
        each(Z_ARRVAL_P(areas), [&](const zval* item) { ranges.push_back(CellRange::parse(textOf(item))); });
        p.printArea = std::move(ranges);
    }
    readPair(in, "repeatRows", p.repeatRows, kMaxRow);
    readPair(in, "repeatColumns", p.repeatColumns, kMaxColumn);
}

constexpr std::pair<const char*, double PageMargins::*> kMargins[] = {{"left", &PageMargins::left},
    {"right", &PageMargins::right}, {"top", &PageMargins::top}, {"bottom", &PageMargins::bottom},
    {"header", &PageMargins::header}, {"footer", &PageMargins::footer}};

constexpr std::pair<const char*, std::string HeaderFooter::*> kHeaders[] = {{"oddHeader", &HeaderFooter::oddHeader},
    {"oddFooter", &HeaderFooter::oddFooter}, {"evenHeader", &HeaderFooter::evenHeader},
    {"evenFooter", &HeaderFooter::evenFooter}, {"firstHeader", &HeaderFooter::firstHeader},
    {"firstFooter", &HeaderFooter::firstFooter}};

void getProtection(zval* out, const SheetProtection& p) {
    ArrayOut a(out, 20);
    a.boolean("sheet", p.enabled);
    a.boolean("objects", p.protectObjects);
    a.boolean("scenarios", p.protectScenarios);
    a.text("password", p.passwordHash);
    // Flags have the same meaning as in the file: true = forbidden (PHPExcel stores them this way too).
    for (const ooxml::ProtectionFlag& flag : ooxml::kProtectionFlags)
        a.boolean(std::string(flag.name).c_str(), !(p.*flag.allow));
}

void setProtection(SheetProtection& p, const ArrayIn& in) {
    in.read("sheet", p.enabled);
    in.read("objects", p.protectObjects);
    in.read("scenarios", p.protectScenarios);
    std::string hash;
    if (in.read("password", hash)) {
        if (hash.size() > 8) throw Exception("Password hash must be at most 8 hexadecimal digits");
        p.passwordHash = text::asciiUpper(hash);
        p.algorithmName.clear();
        p.hashValue.clear();
        p.saltValue.clear();
        p.spinCount = 0;
    }
    for (const ooxml::ProtectionFlag& flag : ooxml::kProtectionFlags) {
        bool locked = false;
        if (in.read(std::string(flag.name).c_str(), locked)) p.*flag.allow = !locked;
    }
}

void setPositions(ArrayOut& a, const char* key, std::vector<std::uint32_t> positions) {
    std::sort(positions.begin(), positions.end());
    ListOut item = a.list(key, positions.size());
    for (std::uint32_t p : positions) ZVAL_LONG(item.slot(), p);
}

void readPositions(const ArrayIn& in, const char* key, std::vector<std::uint32_t>& target, std::uint32_t most) {
    const zval* v = in.find(key);
    if (!v || Z_TYPE_P(v) != IS_ARRAY) return;
    std::vector<std::uint32_t> positions;
    each(Z_ARRVAL_P(v), [&](const zval* item) {
        const zend_long p = integerOf(item);
        if (p < 1 || p > most) throw Exception("Page break position out of range");
        positions.push_back(static_cast<std::uint32_t>(p));
    });
    target = std::move(positions);
}

[[noreturn]] void unknownGroup(std::string_view group) {
    throw Exception("Unknown settings group: '" + std::string(group) + "'");
}

}  // namespace

void getSheetSettings(zval* out, Worksheet& s, std::string_view group) {
    if (group == "sheet") return getSheet(out, s);
    if (group == "page") return getPage(out, s.getPageSetup());
    if (group == "protection") return getProtection(out, s.getProtection());
    if (group == "margins") {
        ArrayOut a(out, 6);
        for (const auto& [key, field] : kMargins) a.number(key, s.getPageMargins().*field);
        return;
    }
    if (group == "headerFooter") {
        ArrayOut a(out, 8);
        for (const auto& [key, field] : kHeaders) a.text(key, s.getHeaderFooter().*field);
        a.boolean("differentOddEven", s.getHeaderFooter().differentOddEven);
        a.boolean("differentFirst", s.getHeaderFooter().differentFirst);
        return;
    }
    if (group == "breaks") {
        ArrayOut a(out, 2);
        setPositions(a, "rows", s.rowBreaks);
        setPositions(a, "columns", s.columnBreaks);
        return;
    }
    if (group == "protectedRanges") {
        ListOut list(out, s.protectedRanges.size());
        for (const ProtectedRange& r : s.protectedRanges) {
            ArrayOut a = list.array(3);
            a.text("name", r.name);
            a.text("ranges", joined(r.ranges));
            a.text("password", r.passwordHash);
        }
        return;
    }
    unknownGroup(group);
}

void setSheetSettings(Worksheet& s, std::string_view group, const zval* values) {
    const ArrayIn in(values, "settings");
    if (group == "sheet") return setSheet(s, in);
    if (group == "page") return setPage(s.getPageSetup(), in);
    if (group == "protection") return setProtection(s.getProtection(), in);
    if (group == "margins") {
        for (const auto& [key, field] : kMargins) {
            double v = 0;
            if (in.read(key, v)) s.getPageMargins().*field = std::isfinite(v) ? std::clamp(v, 0.0, 49.0) : 0;
        }
        return;
    }
    if (group == "headerFooter") {
        HeaderFooter& h = s.getHeaderFooter();
        for (const auto& [key, field] : kHeaders) in.read(key, h.*field);
        in.read("differentOddEven", h.differentOddEven);
        in.read("differentFirst", h.differentFirst);
        return;
    }
    if (group == "breaks") {
        readPositions(in, "rows", s.rowBreaks, kMaxRow);
        readPositions(in, "columns", s.columnBreaks, kMaxColumn);
        return;
    }
    if (group == "protectedRanges") {
        std::vector<ProtectedRange> ranges;
        each(in.table(), [&](const zval* item) {
            const ArrayIn a(item, "protected range");
            ProtectedRange r;
            std::string where;
            a.read("name", r.name);
            a.read("ranges", where);
            a.read("password", r.passwordHash);
            r.ranges = rangesOf(where);
            ranges.push_back(std::move(r));
        });
        s.protectedRanges = std::move(ranges);
        return;
    }
    unknownGroup(group);
}

namespace {

constexpr std::pair<const char*, std::string DocumentProperties::*> kProperties[] = {
    {"creator", &DocumentProperties::creator}, {"lastModifiedBy", &DocumentProperties::lastModifiedBy},
    {"title", &DocumentProperties::title}, {"subject", &DocumentProperties::subject},
    {"description", &DocumentProperties::description}, {"keywords", &DocumentProperties::keywords},
    {"category", &DocumentProperties::category}, {"company", &DocumentProperties::company},
    {"manager", &DocumentProperties::manager}};

std::time_t timeOf(const zval* v) {
    return static_cast<std::time_t>(std::clamp<zend_long>(integerOf(v), -62135596800, 253402300799));
}

}  // namespace

void getBookSettings(zval* out, Workbook& book, std::string_view group) {
    if (group == "properties") {
        const DocumentProperties& p = book.getProperties();
        ArrayOut a(out, 12);
        for (const auto& [key, field] : kProperties) a.text(key, p.*field);
        a.integer("created", static_cast<zend_long>(p.created));
        a.integer("modified", static_cast<zend_long>(p.modified));
        ListOut custom = a.list("custom", p.custom.size());
        for (const auto& [name, value] : p.custom) {
            ArrayOut entry = custom.array(3);
            entry.text("name", name);
            if (const auto* s = std::get_if<std::string>(&value)) {
                entry.text("value", *s);
                entry.text("type", "s");
            } else if (const auto* n = std::get_if<double>(&value)) {
                entry.number("value", *n);
                entry.text("type", *n == std::floor(*n) && std::fabs(*n) < 1e15 ? "i" : "f");
            } else if (const auto* t = std::get_if<DateProperty>(&value)) {
                entry.integer("value", static_cast<zend_long>(t->timestamp));
                entry.text("type", "d");
            } else {
                entry.boolean("value", std::get<bool>(value));
                entry.text("type", "b");
            }
        }
        return;
    }
    if (group == "security") {
        const WorkbookSecurity& s = book.getSecurity();
        ArrayOut a(out, 3);
        a.boolean("lockStructure", s.lockStructure);
        a.boolean("lockWindows", s.lockWindows);
        a.text("password", s.passwordHash);
        return;
    }
    if (group == "format") {
        const FormatOptions& o = book.getFormatOptions();
        ArrayOut a(out, 5);
        a.text("decimalSeparator", o.decimalSeparator);
        a.text("thousandsSeparator", o.thousandsSeparator);
        a.text("language", o.language);
        a.boolean("date1904", o.date1904);
        a.boolean("phpStyle", o.phpStyle);
        return;
    }
    unknownGroup(group);
}

FormatOptions formatOptionsOf(const zval* values, FormatOptions o) {
    const ArrayIn in(values, "options");
    std::string s;
    if (in.read("language", s) && !s.empty()) {
        const FormatOptions old = o;
        o = FormatOptions::forLanguage(s);
        o.date1904 = old.date1904;
        o.phpStyle = old.phpStyle;
    }
    if (in.read("decimalSeparator", s) && !s.empty()) o.decimalSeparator = text::firstBytes(s, 8);
    if (in.read("thousandsSeparator", s)) o.thousandsSeparator = text::firstBytes(s, 8);
    in.read("date1904", o.date1904);
    in.read("phpStyle", o.phpStyle);
    return o;
}

void setBookSettings(Workbook& book, std::string_view group, const zval* values) {
    const ArrayIn in(values, "settings");
    if (group == "properties") {
        DocumentProperties& p = book.getProperties();
        for (const auto& [key, field] : kProperties) in.read(key, p.*field);
        if (const zval* v = in.find("created"); v && Z_TYPE_P(v) != IS_NULL) p.created = timeOf(v);
        if (const zval* v = in.find("modified"); v && Z_TYPE_P(v) != IS_NULL) p.modified = timeOf(v);
        if (const zval* custom = subarray(in, "custom")) {
            CustomProperties list;
            each(Z_ARRVAL_P(custom), [&](const zval* item) {
                const ArrayIn entry(item, "custom property");
                std::string name, type = "s";
                entry.read("name", name);
                entry.read("type", type);
                const zval* value = entry.find("value");
                if (name.empty()) throw Exception("Custom property has no name");
                DocumentProperties::CustomValue& target = list[name];
                if (!value) return;
                if (type == "b") target = truthOf(value);
                else if (type == "i" || type == "f") target = numberOf(value);
                else if (type == "d") target = DateProperty{timeOf(value)};
                else target = textOf(value);
            });
            p.custom = std::move(list);
        }
        return;
    }
    if (group == "security") {
        WorkbookSecurity& s = book.getSecurity();
        in.read("lockStructure", s.lockStructure);
        in.read("lockWindows", s.lockWindows);
        std::string hash;
        if (in.read("password", hash)) {
            if (hash.size() > 8) throw Exception("Password hash must be at most 8 hexadecimal digits");
            s.passwordHash = text::asciiUpper(hash);
        }
        return;
    }
    if (group == "format") {
        book.getFormatOptions() = formatOptionsOf(values, book.getFormatOptions());
        book.touch();
        return;
    }
    unknownGroup(group);
}

// --- Rows and columns
// ------------------------------------------------------------------------------------------------

namespace {

template <class D>
void setCommon(ArrayOut& a, const D& d) {
    a.boolean("visible", d.visible);
    a.integer("outlineLevel", d.outlineLevel);
    a.boolean("collapsed", d.collapsed);
    a.integer("style", d.styleIndex);
}

template <class D>
void readCommon(D& d, const ArrayIn& in, const Workbook& book) {
    in.read("visible", d.visible);
    if (int level = 0; in.read("outlineLevel", level)) d.setOutlineLevel(level);
    in.read("collapsed", d.collapsed);
    if (int style = 0; in.read("style", style)) {
        if (style < 0 || static_cast<std::size_t>(style) >= book.getStyleCount())
            throw Exception("Style index out of range");
        d.styleIndex = static_cast<std::uint32_t>(style);
    }
}

double sizeOf(double v, double most) noexcept { return v >= 0 ? std::min(v, most) : -1; }

}  // namespace

void setRowInfo(zval* out, const RowDimension& row) {
    ArrayOut a(out, 5);
    a.number("height", row.height);
    setCommon(a, row);
}
void applyRowInfo(RowDimension& row, const zval* values, const Workbook& book) {
    const ArrayIn in(values, "row");
    if (double height = 0; in.read("height", height)) row.height = sizeOf(height, 409.5);
    readCommon(row, in, book);
}
void setColumnInfo(zval* out, const ColumnDimension& column) {
    ArrayOut a(out, 6);
    a.number("width", column.width);
    a.boolean("autoSize", column.autoSize);
    setCommon(a, column);
}
void applyColumnInfo(ColumnDimension& column, const zval* values, const Workbook& book) {
    const ArrayIn in(values, "column");
    if (double width = 0; in.read("width", width)) column.width = sizeOf(width, 255);
    in.read("autoSize", column.autoSize);
    readCommon(column, in, book);
}

// --- Objects attached to cells
// ------------------------------------------------------------------------------------------

void setComment(zval* out, const Comment& c, const Workbook& book) {
    ArrayOut a(out, 6);
    a.text("author", c.author);
    setRichText(a.slot("text"), c.text, &book);
    a.integer("width", c.width);
    a.integer("height", c.height);
    a.boolean("visible", c.visible);
    a.text("fillColor", text::hex(c.fillColor.resolve(book.theme.colors.data()), 8));
}

Comment commentOf(const zval* values) {
    const ArrayIn in(values, "comment");
    Comment c;
    in.read("author", c.author);
    if (const zval* runs = in.find("text"); runs && Z_TYPE_P(runs) != IS_NULL)
        c.text = Z_TYPE_P(runs) == IS_ARRAY ? richTextOf(runs) : RichText(textOf(runs));
    if (in.read("width", c.width)) c.width = std::clamp(c.width, 10, 5000);
    if (in.read("height", c.height)) c.height = std::clamp(c.height, 10, 5000);
    in.read("visible", c.visible);
    if (std::string hex; in.read("fillColor", hex) && !hex.empty()) c.fillColor = Color(hex);
    return c;
}

namespace {
constexpr std::pair<const char*, std::string DataValidation::*> kValidationTexts[] = {
    {"formula1", &DataValidation::formula1}, {"formula2", &DataValidation::formula2},
    {"errorTitle", &DataValidation::errorTitle}, {"error", &DataValidation::error},
    {"promptTitle", &DataValidation::promptTitle}, {"prompt", &DataValidation::prompt}};
}  // namespace

void setValidation(zval* out, const std::vector<CellRange>& ranges, const DataValidation& v) {
    ArrayOut a(out, 16);
    a.text("ranges", joined(ranges));
    a.text("type", ooxml::toName(ooxml::kValidationTypes, v.type));
    a.text("operator", ooxml::toName(ooxml::kOperators, v.op));
    a.text("errorStyle", ooxml::toName(ooxml::kErrorStyles, v.errorStyle));
    for (const auto& [key, field] : kValidationTexts) a.text(key, v.*field);
    a.boolean("allowBlank", v.allowBlank);
    a.boolean("showDropDown", v.showDropDown);
    a.boolean("showInputMessage", v.showInputMessage);
    a.boolean("showErrorMessage", v.showErrorMessage);
}

DataValidation validationOf(const zval* values) {
    const ArrayIn in(values, "validation");
    DataValidation v;
    choose(in, "type", v.type, ooxml::kValidationTypes);
    choose(in, "operator", v.op, ooxml::kOperators);
    choose(in, "errorStyle", v.errorStyle, ooxml::kErrorStyles);
    for (const auto& [key, field] : kValidationTexts) in.read(key, v.*field);
    for (std::string* formula : {&v.formula1, &v.formula2}) {
        if (!formula->empty() && formula->front() == '=') formula->erase(0, 1);
    }
    in.read("allowBlank", v.allowBlank);
    in.read("showDropDown", v.showDropDown);
    in.read("showInputMessage", v.showInputMessage);
    in.read("showErrorMessage", v.showErrorMessage);
    return v;
}

void setConditional(zval* out, const ConditionalFormat& format, const Workbook& book) {
    ArrayOut a(out, 2);
    a.text("ranges", joined(format.ranges));
    ListOut rules = a.list("rules", format.rules.size());
    for (const ConditionalRule& rule : format.rules) {
        ArrayOut r = rules.array(20);
        r.text("type", ooxml::toName(ooxml::kRuleTypes, rule.type));
        r.text("operator", ooxml::toName(ooxml::kOperators, rule.op));
        {
            ListOut formulas = r.list("formulas", rule.formulas.size());
            for (const std::string& f : rule.formulas) formulas.text(f);
        }
        r.text("text", rule.text);
        r.boolean("stopIfTrue", rule.stopIfTrue);
        r.integer("priority", rule.priority);
        r.integer("rank", rule.rank);
        r.boolean("percent", rule.percent);
        r.boolean("bottom", rule.bottom);
        r.boolean("aboveAverage", rule.aboveAverage);
        r.boolean("equalAverage", rule.equalAverage);
        r.text("iconSet", rule.iconSet);
        r.boolean("showValue", rule.showValue);
        r.boolean("reverseIcons", rule.reverseIcons);
        {
            ListOut thresholds = r.list("thresholds", rule.thresholds.size());
            for (const ConditionalRule::Threshold& t : rule.thresholds) {
                ArrayOut limit = thresholds.array(2);
                limit.text("type", t.type);
                limit.text("value", t.value);
            }
        }
        {
            ListOut colors = r.list("colors", rule.colors.size());
            for (const Color& c : rule.colors) colors.text(text::hex(c.resolve(book.theme.colors.data()), 8));
        }
        ArrayOut style = r.array("style", 4);
        const DifferentialStyle& d = rule.style;
        if (d.bold || d.italic || d.strikethrough || d.underline || d.fontColor) {
            ArrayOut font = style.array("font", 5);
            if (d.bold) font.boolean("bold", *d.bold);
            if (d.italic) font.boolean("italic", *d.italic);
            if (d.strikethrough) font.boolean("strike", *d.strikethrough);
            if (d.underline) font.text("underline", ooxml::toName(ooxml::kUnderlines, *d.underline));
            if (d.fontColor) setColor(font, "color", *d.fontColor, book);
        }
        if (d.fill) {
            ArrayOut fill = style.array("fill", 3);
            fill.text("type", fillName(d.fill->type));
            setColor(fill, "startcolor", d.fill->startColor, book);
            setColor(fill, "endcolor", d.fill->type == FillType::Solid ? d.fill->startColor : d.fill->endColor, book);
        }
        if (d.borders) {
            ArrayOut borders = style.array("borders", 4);
            setBorder(borders, "left", d.borders->left, book);
            setBorder(borders, "right", d.borders->right, book);
            setBorder(borders, "top", d.borders->top, book);
            setBorder(borders, "bottom", d.borders->bottom, book);
        }
        if (d.numberFormat) style.array("numberformat", 1).text("code", *d.numberFormat);
    }
}

ConditionalFormat conditionalOf(const zval* values) {
    const ArrayIn in(values, "conditional format");
    ConditionalFormat format;
    std::string where;
    in.read("ranges", where);
    format.ranges = rangesOf(where);
    const zval* rules = in.find("rules");
    if (!rules) return format;
    each(ArrayIn(rules, "rules").table(), [&](const zval* item) {
        const ArrayIn r(item, "conditional rule");
        ConditionalRule rule;
        choose(r, "type", rule.type, ooxml::kRuleTypes);
        choose(r, "operator", rule.op, ooxml::kOperators);
        if (const zval* formulas = r.find("formulas"); formulas && Z_TYPE_P(formulas) == IS_ARRAY) {
            each(Z_ARRVAL_P(formulas), [&](const zval* f) {
                std::string formula = textOf(f);
                if (!formula.empty() && formula.front() == '=') formula.erase(0, 1);
                rule.formulas.push_back(std::move(formula));
            });
        }
        r.read("text", rule.text);
        r.read("stopIfTrue", rule.stopIfTrue);
        r.read("priority", rule.priority);
        r.read("rank", rule.rank);
        r.read("percent", rule.percent);
        r.read("bottom", rule.bottom);
        r.read("aboveAverage", rule.aboveAverage);
        r.read("equalAverage", rule.equalAverage);
        r.read("iconSet", rule.iconSet);
        r.read("showValue", rule.showValue);
        r.read("reverseIcons", rule.reverseIcons);
        if (const zval* thresholds = r.find("thresholds"); thresholds && Z_TYPE_P(thresholds) == IS_ARRAY) {
            each(Z_ARRVAL_P(thresholds), [&](const zval* t) {
                const ArrayIn limit(t, "threshold");
                ConditionalRule::Threshold threshold;
                limit.read("type", threshold.type);
                limit.read("value", threshold.value);
                rule.thresholds.push_back(std::move(threshold));
            });
        }
        if (const zval* colors = r.find("colors"); colors && Z_TYPE_P(colors) == IS_ARRAY) {
            each(Z_ARRVAL_P(colors), [&](const zval* c) { rule.colors.push_back(Color(textOf(c))); });
        }
        if (const zval* style = r.find("style"); style && Z_TYPE_P(style) == IS_ARRAY)
            rule.style = differentialOf(style);
        format.rules.push_back(std::move(rule));
    });
    return format;
}

// --- AutoFilter
// ---------------------------------------------------------------------------------------------------------------

namespace {
constexpr std::pair<const char*, int AutoFilter::DateGroup::*> kDateFields[] = {{"year", &AutoFilter::DateGroup::year},
    {"month", &AutoFilter::DateGroup::month}, {"day", &AutoFilter::DateGroup::day},
    {"hour", &AutoFilter::DateGroup::hour}, {"minute", &AutoFilter::DateGroup::minute},
    {"second", &AutoFilter::DateGroup::second}};
}  // namespace

void setFilter(zval* out, const AutoFilter& filter) {
    ArrayOut a(out, 2);
    a.text("range", filter.range.toString());
    ArrayOut columns = a.array("columns");
    for (const auto& [index, column] : filter.columns) {
        ArrayOut c(columns.slot(static_cast<zend_ulong>(index)), 7);
        {
            ListOut values = c.list("values", column.values.size());
            for (const std::string& v : column.values) values.text(v);
        }
        {
            ListOut groups = c.list("dateGroups", column.dateGroups.size());
            for (const AutoFilter::DateGroup& group : column.dateGroups) {
                ArrayOut fields = groups.array(6);
                for (const auto& [key, field] : kDateFields) {
                    if (group.*field >= 0) fields.integer(key, group.*field);
                }
            }
        }
        c.boolean("blank", column.includeBlank);
        {
            ListOut conditions = c.list("conditions", column.conditions.size());
            for (const AutoFilter::Condition& condition : column.conditions) {
                ArrayOut entry = conditions.array(2);
                entry.text("operator", ooxml::toName(ooxml::kOperators, condition.op));
                entry.text("value", condition.value);
            }
        }
        c.boolean("and", column.matchAll);
        c.text("dynamic", column.dynamic);
        if (column.top) {
            ArrayOut top = c.array("top", 3);
            top.number("count", column.top->count);
            top.boolean("percent", column.top->percent);
            top.boolean("bottom", column.top->bottom);
        } else {
            c.null("top");
        }
    }
}

void applyFilter(Worksheet& sheet, const zval* values) {
    if (Z_TYPE_P(plain(values)) == IS_NULL) {
        sheet.getAutoFilter().reset();
        return;
    }
    const ArrayIn in(values, "filter");
    std::string range;
    in.read("range", range);
    AutoFilter filter;
    filter.range = CellRange::parse(range);
    if (const zval* columns = subarray(in, "columns")) {
        zend_ulong index;
        zval* item;
        ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(columns), index, item) {
            if (index < 1 || index > kMaxColumn) throw Exception("Filter column out of range");
            const ArrayIn c(plain(item), "filter column");
            AutoFilter::Column column;
            if (const zval* list = c.find("values"); list && Z_TYPE_P(list) == IS_ARRAY)
                each(Z_ARRVAL_P(list), [&](const zval* v) { column.values.push_back(textOf(v)); });
            if (const zval* list = c.find("dateGroups"); list && Z_TYPE_P(list) == IS_ARRAY) {
                each(Z_ARRVAL_P(list), [&](const zval* g) {
                    const ArrayIn fields(g, "date group");
                    AutoFilter::DateGroup group;
                    for (const auto& [key, field] : kDateFields) fields.read(key, group.*field);
                    column.dateGroups.push_back(group);
                });
            }
            c.read("blank", column.includeBlank);
            if (const zval* list = c.find("conditions"); list && Z_TYPE_P(list) == IS_ARRAY) {
                each(Z_ARRVAL_P(list), [&](const zval* e) {
                    const ArrayIn entry(e, "condition");
                    AutoFilter::Condition condition;
                    choose(entry, "operator", condition.op, ooxml::kOperators);
                    entry.read("value", condition.value);
                    column.conditions.push_back(std::move(condition));
                });
            }
            c.read("and", column.matchAll);
            c.read("dynamic", column.dynamic);
            if (const zval* top = c.find("top"); top && Z_TYPE_P(top) == IS_ARRAY) {
                const ArrayIn t(top);
                AutoFilter::Top limit;
                t.read("count", limit.count);
                if (!std::isfinite(limit.count)) limit.count = 10;
                t.read("percent", limit.percent);
                t.read("bottom", limit.bottom);
                column.top = limit;
            }
            filter.columns[static_cast<std::uint32_t>(index)] = std::move(column);
        }
        ZEND_HASH_FOREACH_END();
    }
    sheet.getAutoFilter() = std::move(filter);
}

// --- Pictures and charts
// ---------------------------------------------------------------------------------------------------------

void setDrawing(zval* out, const Drawing& d) {
    ArrayOut a(out, 10);
    a.text("name", d.name);
    a.text("description", d.description);
    a.text("data", d.data);
    a.text("extension", d.extension);
    a.text("cell", d.anchor.toString());
    a.integer("offsetX", d.offsetX);
    a.integer("offsetY", d.offsetY);
    a.integer("width", d.width);
    a.integer("height", d.height);
    a.integer("rotation", d.rotation);
}

Drawing drawingOf(const zval* values) {
    const ArrayIn in(values, "drawing");
    std::string data, cell = "A1";
    in.read("data", data);
    Drawing d = Drawing::fromMemory(std::move(data));  // type and size are verified from the content
    in.read("name", d.name);
    in.read("description", d.description);
    in.read("cell", cell);
    d.anchor = CellAddress::parse(cell);
    in.read("offsetX", d.offsetX);
    in.read("offsetY", d.offsetY);
    int width = 0, height = 0;
    in.read("width", width);
    in.read("height", height);
    if (width > 0 && height > 0) d.setSize(width, height);
    else if (width > 0) d.setWidth(width);
    else if (height > 0) d.setHeight(height);
    in.read("rotation", d.rotation);
    for (int* v : {&d.offsetX, &d.offsetY}) *v = std::clamp(*v, 0, 30000);
    for (int* v : {&d.width, &d.height}) *v = std::clamp(*v, 1, 30000);
    d.rotation = std::clamp(d.rotation, -360, 360);
    return d;
}

namespace {

constexpr std::string_view kChartTypes[] = {"column", "columnStacked", "columnPercent", "bar", "barStacked",
    "barPercent", "line", "lineMarkers", "lineStacked", "area", "areaStacked", "areaPercent", "pie", "doughnut",
    "scatter", "scatterLines", "scatterSmooth", "radar", "radarFilled", "stock"};
constexpr std::string_view kLegendPositions[] = {"none", "r", "l", "t", "b", "tr"};

}  // namespace

void setChart(zval* out, const Chart& chart, const Workbook& book) {
    ArrayOut a(out, 12);
    a.text("name", chart.name);
    a.text("type", ooxml::toName(kChartTypes, chart.type));
    a.text("title", chart.title);
    a.text("xAxisTitle", chart.xAxisTitle);
    a.text("yAxisTitle", chart.yAxisTitle);
    a.text("yAxisFormat", chart.yAxisFormat);
    a.text("legend", ooxml::toName(kLegendPositions, chart.legend));
    a.boolean("showValues", chart.showValues);
    a.boolean("showPercent", chart.showPercent);
    a.text("topLeft", chart.topLeft.toString());
    a.text("bottomRight", chart.bottomRight.toString());
    ListOut series = a.list("series", chart.series.size());
    for (const ChartSeries& s : chart.series) {
        ArrayOut e = series.array(5);
        e.text("name", s.name);
        e.text("categories", s.categories);
        e.text("values", s.values);
        if (s.color) e.text("color", text::hex(s.color->resolve(book.theme.colors.data()), 8));
        else e.null("color");
        e.text("type", ooxml::toName(kChartTypes, s.type.value_or(chart.type)));
    }
}

Chart chartOf(const zval* values) {
    const ArrayIn in(values, "chart");
    Chart chart;
    in.read("name", chart.name);
    choose(in, "type", chart.type, kChartTypes);
    in.read("title", chart.title);
    in.read("xAxisTitle", chart.xAxisTitle);
    in.read("yAxisTitle", chart.yAxisTitle);
    in.read("yAxisFormat", chart.yAxisFormat);
    choose(in, "legend", chart.legend, kLegendPositions);
    in.read("showValues", chart.showValues);
    in.read("showPercent", chart.showPercent);
    std::string cell;
    if (in.read("topLeft", cell)) chart.topLeft = CellAddress::parse(cell);
    if (in.read("bottomRight", cell)) chart.bottomRight = CellAddress::parse(cell);
    if (const zval* series = subarray(in, "series")) {
        each(Z_ARRVAL_P(series), [&](const zval* item) {
            const ArrayIn e(item, "series");
            ChartSeries s;
            e.read("name", s.name);
            e.read("categories", s.categories);
            e.read("values", s.values);
            if (std::string hex; e.read("color", hex) && !hex.empty()) s.color = Color(hex);
            ChartType type = chart.type;
            choose(e, "type", type, kChartTypes);
            if (type != chart.type) s.type = type;
            chart.series.push_back(std::move(s));
        });
    }
    if (chart.series.empty()) throw Exception("Chart has no series");
    return chart;
}

}  // namespace sharpexcel_php
