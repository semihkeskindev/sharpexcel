#include "sharpexcel/style.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "core/palette.hpp"
#include "sharpexcel/error.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel {

// --- Color -----------------------------------------------------------------------

Color::Color(std::string_view hex) {
    if (!hex.empty() && hex.front() == '#') hex.remove_prefix(1);
    std::uint32_t parsed = 0;
    bool ok = hex.size() == 6 || hex.size() == 8;
    for (char c : hex) {
        int digit = -1;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        if (digit < 0) ok = false;
        parsed = parsed << 4 | static_cast<std::uint32_t>(digit & 15);
    }
    if (!ok) throw Exception("Invalid color: '" + std::string(hex) + "' (expected RRGGBB or AARRGGBB)");
    kind = Kind::Argb;
    value = hex.size() == 6 ? 0xFF000000u | parsed : parsed;
}

Color Color::rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
    return argb(0xFF000000u | static_cast<std::uint32_t>(r) << 16 | static_cast<std::uint32_t>(g) << 8 | b);
}

Color Color::argb(std::uint32_t value) noexcept {
    Color c;
    c.kind = Kind::Argb;
    c.value = value;
    return c;
}

Color Color::theme(int index, double tint) noexcept {
    Color c;
    c.kind = Kind::Theme;
    c.value = static_cast<std::uint32_t>(index);
    c.tint = tint;
    return c;
}

Color Color::indexed(int index) noexcept {
    Color c;
    c.kind = Kind::Indexed;
    c.value = static_cast<std::uint32_t>(index);
    return c;
}

namespace {

/// Tint: shifts the lightness (L in HSL) towards white or black.
std::uint32_t applyTint(std::uint32_t argb, double tint) noexcept {
    if (tint == 0) return argb;
    const double r = ((argb >> 16) & 0xFF) / 255.0;
    const double g = ((argb >> 8) & 0xFF) / 255.0;
    const double b = (argb & 0xFF) / 255.0;
    const double high = std::max({r, g, b});
    const double low = std::min({r, g, b});
    double l = (high + low) / 2;
    double h = 0;
    double s = 0;
    const double d = high - low;
    if (d > 0) {
        s = l > 0.5 ? d / (2 - high - low) : d / (high + low);
        if (high == r) h = (g - b) / d + (g < b ? 6 : 0);
        else if (high == g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
        h /= 6;
    }
    l = tint < 0 ? l * (1 + tint) : l * (1 - tint) + tint;
    l = std::clamp(l, 0.0, 1.0);
    const double q = l < 0.5 ? l * (1 + s) : l + s - l * s;
    const double p = 2 * l - q;
    const auto channel = [&](double t) {
        if (t < 0) t += 1;
        if (t > 1) t -= 1;
        double v = p;
        if (t < 1.0 / 6) v = p + (q - p) * 6 * t;
        else if (t < 0.5) v = q;
        else if (t < 2.0 / 3) v = p + (q - p) * (2.0 / 3 - t) * 6;
        return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255));
    };
    return (argb & 0xFF000000u) | channel(h + 1.0 / 3) << 16 | channel(h) << 8 | channel(h - 1.0 / 3);
}

}  // namespace

std::uint32_t Color::resolve(const std::uint32_t* themeColors, std::uint32_t automatic) const noexcept {
    switch (kind) {
        case Kind::Argb: return applyTint(value, tint);
        case Kind::Theme: {
            const std::uint32_t* palette = themeColors ? themeColors : detail::kOfficeTheme;
            return applyTint(value < 12 ? palette[value] : automatic, tint);
        }
        case Kind::Indexed: return value < 64 ? detail::kIndexedColors[value] : automatic;
        case Kind::Auto: break;
    }
    return automatic;
}

std::string Color::toHex(const std::uint32_t* themeColors) const {
    return text::hex(resolve(themeColors), 8);
}

// --- Comparison and hashing ----------------------------------------------------------

bool operator==(const Font& a, const Font& b) noexcept {
    return a.size == b.size && a.bold == b.bold && a.italic == b.italic &&
           a.strikethrough == b.strikethrough && a.superscript == b.superscript &&
           a.subscript == b.subscript && a.underline == b.underline && a.color == b.color &&
           a.name == b.name;
}

bool operator==(const Style& a, const Style& b) noexcept {
    return a.font == b.font && a.fill == b.fill && a.borders == b.borders &&
           a.alignment == b.alignment && a.protection == b.protection &&
           a.quotePrefix == b.quotePrefix && a.numberFormat == b.numberFormat;
}

namespace {

struct Hasher {
    std::size_t state = 0xCBF29CE484222325u & static_cast<std::size_t>(-1);
    void add(std::size_t v) noexcept {
        state ^= v + 0x9E3779B9u + (state << 6) + (state >> 2);
    }
    void add(double v) noexcept { add(detail::TextHash()(std::string_view(reinterpret_cast<const char*>(&v), sizeof v))); }
    void add(const std::string& v) noexcept { add(detail::TextHash()(v)); }
    void add(const Color& c) noexcept {
        add(static_cast<std::size_t>(c.kind) | static_cast<std::size_t>(c.value) << 2);
        add(c.tint);
    }
    void add(const Border& b) noexcept {
        add(static_cast<std::size_t>(b.style));
        add(b.color);
    }
};

}  // namespace

std::size_t Style::hash() const noexcept {
    Hasher h;
    h.add(font.name);
    h.add(font.size);
    h.add(static_cast<std::size_t>(font.bold) | static_cast<std::size_t>(font.italic) << 1 |
          static_cast<std::size_t>(font.strikethrough) << 2 | static_cast<std::size_t>(font.superscript) << 3 |
          static_cast<std::size_t>(font.subscript) << 4 | static_cast<std::size_t>(font.underline) << 5);
    h.add(font.color);
    h.add(static_cast<std::size_t>(fill.type));
    h.add(fill.startColor);
    h.add(fill.endColor);
    h.add(fill.rotation);
    h.add(borders.left);
    h.add(borders.right);
    h.add(borders.top);
    h.add(borders.bottom);
    h.add(borders.diagonal);
    h.add(static_cast<std::size_t>(borders.diagonalUp) | static_cast<std::size_t>(borders.diagonalDown) << 1);
    h.add(static_cast<std::size_t>(alignment.horizontal) | static_cast<std::size_t>(alignment.vertical) << 4 |
          static_cast<std::size_t>(alignment.wrapText) << 8 | static_cast<std::size_t>(alignment.shrinkToFit) << 9 |
          static_cast<std::size_t>(alignment.readingOrder) << 10);
    h.add(static_cast<std::size_t>(alignment.textRotation + 1000) | static_cast<std::size_t>(alignment.indent) << 12);
    h.add(numberFormat);
    h.add(static_cast<std::size_t>(protection.locked) | static_cast<std::size_t>(protection.hidden) << 1 |
          static_cast<std::size_t>(quotePrefix) << 2);
    return h.state;
}

// --- Editors ---------------------------------------------------------------------------

FontEditor& FontEditor::setName(const std::string& name) {
    change([&](Style& s) { s.font.name = name; });
    return *this;
}
FontEditor& FontEditor::setSize(double points) {
    if (!(points > 0 && points <= 409)) throw Exception("Font size must be between 1 and 409");
    change([&](Style& s) { s.font.size = points; });
    return *this;
}
FontEditor& FontEditor::setBold(bool on) {
    change([&](Style& s) { s.font.bold = on; });
    return *this;
}
FontEditor& FontEditor::setItalic(bool on) {
    change([&](Style& s) { s.font.italic = on; });
    return *this;
}
FontEditor& FontEditor::setUnderline(Underline type) {
    change([&](Style& s) { s.font.underline = type; });
    return *this;
}
FontEditor& FontEditor::setStrikethrough(bool on) {
    change([&](Style& s) { s.font.strikethrough = on; });
    return *this;
}
FontEditor& FontEditor::setSuperscript(bool on) {
    change([&](Style& s) {
        s.font.superscript = on;
        if (on) s.font.subscript = false;
    });
    return *this;
}
FontEditor& FontEditor::setSubscript(bool on) {
    change([&](Style& s) {
        s.font.subscript = on;
        if (on) s.font.superscript = false;
    });
    return *this;
}
FontEditor& FontEditor::setColor(const Color& color) {
    change([&](Style& s) { s.font.color = color; });
    return *this;
}

FillEditor& FillEditor::setFillType(FillType type) {
    change([&](Style& s) { s.fill.type = type; });
    return *this;
}
FillEditor& FillEditor::setStartColor(const Color& color) {
    change([&](Style& s) { s.fill.startColor = color; });
    return *this;
}
FillEditor& FillEditor::setEndColor(const Color& color) {
    change([&](Style& s) { s.fill.endColor = color; });
    return *this;
}
FillEditor& FillEditor::setRotation(double degrees) {
    change([&](Style& s) { s.fill.rotation = degrees; });
    return *this;
}
FillEditor& FillEditor::setSolid(const Color& color) {
    change([&](Style& s) { s.fill = Fill::solid(color); });
    return *this;
}

BorderEditor& BorderEditor::setBorderStyle(BorderStyle style) {
    target_->modify([&](Style& s, unsigned edges) {
        selector_(s.borders, edges, [&](Border& b) { b.style = style; });
    });
    return *this;
}
BorderEditor& BorderEditor::setColor(const Color& color) {
    target_->modify([&](Style& s, unsigned edges) {
        selector_(s.borders, edges, [&](Border& b) { b.color = color; });
    });
    return *this;
}
BorderEditor& BorderEditor::set(BorderStyle style, const Color& color) {
    target_->modify([&](Style& s, unsigned edges) {
        selector_(s.borders, edges, [&](Border& b) { b = Border{style, color}; });
    });
    return *this;
}

namespace {
using Apply = std::function<void(Border&)>;
}

BorderEditor BordersEditor::getLeft() {
    return {target_, [](Borders& b, unsigned, const Apply& f) { f(b.left); }};
}
BorderEditor BordersEditor::getRight() {
    return {target_, [](Borders& b, unsigned, const Apply& f) { f(b.right); }};
}
BorderEditor BordersEditor::getTop() {
    return {target_, [](Borders& b, unsigned, const Apply& f) { f(b.top); }};
}
BorderEditor BordersEditor::getBottom() {
    return {target_, [](Borders& b, unsigned, const Apply& f) { f(b.bottom); }};
}
BorderEditor BordersEditor::getDiagonal() {
    return {target_, [](Borders& b, unsigned, const Apply& f) { f(b.diagonal); }};
}
BorderEditor BordersEditor::getAllBorders() {
    return {target_, [](Borders& b, unsigned, const Apply& f) {
                f(b.left);
                f(b.right);
                f(b.top);
                f(b.bottom);
            }};
}
BorderEditor BordersEditor::getOutline() {
    return {target_, [](Borders& b, unsigned edges, const Apply& f) {
                if (edges & detail::EdgeLeft) f(b.left);
                if (edges & detail::EdgeRight) f(b.right);
                if (edges & detail::EdgeTop) f(b.top);
                if (edges & detail::EdgeBottom) f(b.bottom);
            }};
}
BorderEditor BordersEditor::getInside() {
    return {target_, [](Borders& b, unsigned edges, const Apply& f) {
                if (!(edges & detail::EdgeLeft)) f(b.left);
                if (!(edges & detail::EdgeRight)) f(b.right);
                if (!(edges & detail::EdgeTop)) f(b.top);
                if (!(edges & detail::EdgeBottom)) f(b.bottom);
            }};
}
BorderEditor BordersEditor::getHorizontal() {
    return {target_, [](Borders& b, unsigned edges, const Apply& f) {
                if (!(edges & detail::EdgeTop)) f(b.top);
                if (!(edges & detail::EdgeBottom)) f(b.bottom);
            }};
}
BorderEditor BordersEditor::getVertical() {
    return {target_, [](Borders& b, unsigned edges, const Apply& f) {
                if (!(edges & detail::EdgeLeft)) f(b.left);
                if (!(edges & detail::EdgeRight)) f(b.right);
            }};
}
BordersEditor& BordersEditor::setDiagonalDirection(bool up, bool down) {
    change([&](Style& s) {
        s.borders.diagonalUp = up;
        s.borders.diagonalDown = down;
    });
    return *this;
}

AlignmentEditor& AlignmentEditor::setHorizontal(HorizontalAlignment value) {
    change([&](Style& s) { s.alignment.horizontal = value; });
    return *this;
}
AlignmentEditor& AlignmentEditor::setVertical(VerticalAlignment value) {
    change([&](Style& s) { s.alignment.vertical = value; });
    return *this;
}
AlignmentEditor& AlignmentEditor::setWrapText(bool on) {
    change([&](Style& s) { s.alignment.wrapText = on; });
    return *this;
}
AlignmentEditor& AlignmentEditor::setShrinkToFit(bool on) {
    change([&](Style& s) { s.alignment.shrinkToFit = on; });
    return *this;
}
AlignmentEditor& AlignmentEditor::setTextRotation(int degrees) {
    if (degrees != 255 && (degrees < -90 || degrees > 90))
        throw Exception("Text rotation must be between -90 and 90 (or 255 for stacked text)");
    change([&](Style& s) { s.alignment.textRotation = degrees; });
    return *this;
}
AlignmentEditor& AlignmentEditor::setIndent(int level) {
    if (level < 0 || level > 250) throw Exception("Indent must be between 0 and 250");
    change([&](Style& s) {
        s.alignment.indent = level;
        // Indentation only makes sense with left/right/distributed alignment.
        if (level > 0 && s.alignment.horizontal != HorizontalAlignment::Left &&
            s.alignment.horizontal != HorizontalAlignment::Right &&
            s.alignment.horizontal != HorizontalAlignment::Distributed)
            s.alignment.horizontal = HorizontalAlignment::Left;
    });
    return *this;
}
AlignmentEditor& AlignmentEditor::setReadingOrder(int order) {
    if (order < 0 || order > 2) throw Exception("Reading order must be 0, 1 or 2");
    change([&](Style& s) { s.alignment.readingOrder = order; });
    return *this;
}

NumberFormatEditor& NumberFormatEditor::setFormatCode(const std::string& code) {
    change([&](Style& s) { s.numberFormat = code.empty() ? "General" : code; });
    return *this;
}

ProtectionEditor& ProtectionEditor::setLocked(bool on) {
    change([&](Style& s) { s.protection.locked = on; });
    return *this;
}
ProtectionEditor& ProtectionEditor::setHidden(bool on) {
    change([&](Style& s) { s.protection.hidden = on; });
    return *this;
}

StyleEditor& StyleEditor::modifyWithEdges(const std::function<void(Style&, unsigned)>& change) {
    target_->modify(change);
    return *this;
}

StyleEditor& StyleEditor::modify(const std::function<void(Style&)>& f) {
    change(f);
    return *this;
}
StyleEditor& StyleEditor::apply(const Style& style) {
    change([&](Style& s) { s = style; });
    return *this;
}
StyleEditor& StyleEditor::setQuotePrefix(bool on) {
    change([&](Style& s) { s.quotePrefix = on; });
    return *this;
}

}  // namespace sharpexcel
