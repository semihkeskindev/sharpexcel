// Cell styles: value types (Style, Font, Fill...) and editors that chain calls on a range
// (sheet.getStyle("A1:C1").getFont().setBold(true)).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/coordinate.hpp"

namespace sharpexcel {

// The order of the enumerators matches the BIFF8 (xls) codes; do not change it.

enum class Underline : std::uint8_t { None, Single, Double, SingleAccounting, DoubleAccounting };

enum class BorderStyle : std::uint8_t {
    None,
    Thin,
    Medium,
    Dashed,
    Dotted,
    Thick,
    Double,
    Hair,
    MediumDashed,
    DashDot,
    MediumDashDot,
    DashDotDot,
    MediumDashDotDot,
    SlantDashDot
};

enum class FillType : std::uint8_t {
    None,
    Solid,
    MediumGray,
    DarkGray,
    LightGray,
    DarkHorizontal,
    DarkVertical,
    DarkDown,
    DarkUp,
    DarkGrid,
    DarkTrellis,
    LightHorizontal,
    LightVertical,
    LightDown,
    LightUp,
    LightGrid,
    LightTrellis,
    Gray125,
    Gray0625,
    GradientLinear,
    GradientPath
};

enum class HorizontalAlignment : std::uint8_t {
    General,
    Left,
    Center,
    Right,
    Fill,
    Justify,
    CenterContinuous,
    Distributed
};

enum class VerticalAlignment : std::uint8_t { Top, Center, Bottom, Justify, Distributed };

/// ARGB, theme or palette color. Can also be built from text: "FF0000", "#FF0000", "80FF0000"
class Color {
public:
    enum class Kind : std::uint8_t { Auto, Argb, Theme, Indexed };

    Color() = default;
    Color(const char* hex) : Color(std::string_view(hex)) {}
    Color(const std::string& hex) : Color(std::string_view(hex)) {}
    Color(std::string_view hex);

    static Color rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept;
    static Color argb(std::uint32_t value) noexcept;
    static Color theme(int index, double tint = 0) noexcept;
    static Color indexed(int index) noexcept;

    static Color black() noexcept { return argb(0xFF000000); }
    static Color white() noexcept { return argb(0xFFFFFFFF); }
    static Color red() noexcept { return argb(0xFFFF0000); }
    static Color green() noexcept { return argb(0xFF00FF00); }
    static Color blue() noexcept { return argb(0xFF0000FF); }
    static Color yellow() noexcept { return argb(0xFFFFFF00); }

    Kind kind = Kind::Auto;
    double tint = 0;
    std::uint32_t value = 0;

    bool isAuto() const noexcept { return kind == Kind::Auto; }
    /// The ARGB value. themeColors is a palette of 12 entries; the Office colors are used if it is not given.
    std::uint32_t resolve(
        const std::uint32_t* themeColors = nullptr, std::uint32_t automatic = 0xFF000000) const noexcept;
    std::string toHex(const std::uint32_t* themeColors = nullptr) const;  ///< "FFRRGGBB"

    friend bool operator==(const Color& a, const Color& b) noexcept {
        return a.kind == b.kind && a.value == b.value && a.tint == b.tint;
    }
    friend bool operator!=(const Color& a, const Color& b) noexcept { return !(a == b); }
};

struct Font {
    std::string name = "Calibri";
    double size = 11;
    bool bold = false;
    bool italic = false;
    bool strikethrough = false;
    bool superscript = false;
    bool subscript = false;
    Underline underline = Underline::None;
    Color color;

    friend bool operator==(const Font& a, const Font& b) noexcept;
    friend bool operator!=(const Font& a, const Font& b) noexcept { return !(a == b); }
};

struct Fill {
    FillType type = FillType::None;
    Color startColor;  ///< background color of a solid fill, pattern color of a pattern fill
    Color endColor;    ///< background of a pattern fill, end color of a gradient
    double rotation = 0;

    static Fill solid(Color color) {
        Fill fill;
        fill.type = FillType::Solid;
        fill.startColor = color;
        return fill;
    }
    static Fill gradient(Color from, Color to, double rotation = 90) {
        Fill fill;
        fill.type = FillType::GradientLinear;
        fill.startColor = from;
        fill.endColor = to;
        fill.rotation = rotation;
        return fill;
    }

    friend bool operator==(const Fill& a, const Fill& b) noexcept {
        return a.type == b.type && a.startColor == b.startColor && a.endColor == b.endColor && a.rotation == b.rotation;
    }
    friend bool operator!=(const Fill& a, const Fill& b) noexcept { return !(a == b); }
};

struct Border {
    BorderStyle style = BorderStyle::None;
    Color color;

    friend bool operator==(const Border& a, const Border& b) noexcept {
        return a.style == b.style && a.color == b.color;
    }
    friend bool operator!=(const Border& a, const Border& b) noexcept { return !(a == b); }
};

struct Borders {
    Border left;
    Border right;
    Border top;
    Border bottom;
    Border diagonal;
    bool diagonalUp = false;
    bool diagonalDown = false;

    static Borders all(BorderStyle style, Color color = {}) {
        Borders b;
        b.left = b.right = b.top = b.bottom = Border{style, color};
        return b;
    }

    friend bool operator==(const Borders& a, const Borders& b) noexcept {
        return a.left == b.left && a.right == b.right && a.top == b.top && a.bottom == b.bottom &&
            a.diagonal == b.diagonal && a.diagonalUp == b.diagonalUp && a.diagonalDown == b.diagonalDown;
    }
    friend bool operator!=(const Borders& a, const Borders& b) noexcept { return !(a == b); }
};

struct Alignment {
    HorizontalAlignment horizontal = HorizontalAlignment::General;
    VerticalAlignment vertical = VerticalAlignment::Bottom;
    int textRotation = 0;  ///< -90..90 degrees; 255 = vertically stacked text
    int indent = 0;
    int readingOrder = 0;  ///< 0 by context, 1 left to right, 2 right to left
    bool wrapText = false;
    bool shrinkToFit = false;

    friend bool operator==(const Alignment& a, const Alignment& b) noexcept {
        return a.horizontal == b.horizontal && a.vertical == b.vertical && a.textRotation == b.textRotation &&
            a.indent == b.indent && a.readingOrder == b.readingOrder && a.wrapText == b.wrapText &&
            a.shrinkToFit == b.shrinkToFit;
    }
    friend bool operator!=(const Alignment& a, const Alignment& b) noexcept { return !(a == b); }
};

struct Protection {
    bool locked = true;   ///< only takes effect while sheet protection is on
    bool hidden = false;  ///< hides the formula

    friend bool operator==(const Protection& a, const Protection& b) noexcept {
        return a.locked == b.locked && a.hidden == b.hidden;
    }
    friend bool operator!=(const Protection& a, const Protection& b) noexcept { return !(a == b); }
};

struct Style {
    Font font;
    Fill fill;
    Borders borders;
    Alignment alignment;
    std::string numberFormat = "General";
    Protection protection;
    bool quotePrefix = false;  ///< the content stays text even if it starts with =

    std::size_t hash() const noexcept;
    friend bool operator==(const Style& a, const Style& b) noexcept;
    friend bool operator!=(const Style& a, const Style& b) noexcept { return !(a == b); }
};

/// A style used in conditional formatting that changes only the fields it sets.
struct DifferentialStyle {
    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<bool> strikethrough;
    std::optional<Underline> underline;
    std::optional<Color> fontColor;
    std::optional<Fill> fill;
    std::optional<Borders> borders;
    std::optional<std::string> numberFormat;

    friend bool operator==(const DifferentialStyle& a, const DifferentialStyle& b) noexcept {
        return a.bold == b.bold && a.italic == b.italic && a.strikethrough == b.strikethrough &&
            a.underline == b.underline && a.fontColor == b.fontColor && a.fill == b.fill && a.borders == b.borders &&
            a.numberFormat == b.numberFormat;
    }
};

// --- Editors ---------------------------------------------------------------------

namespace detail {

/// Position of a cell within the selected range, to tell outer borders from inner ones.
enum Edge : unsigned { EdgeLeft = 1, EdgeRight = 2, EdgeTop = 4, EdgeBottom = 8 };

class StyleTarget {
public:
    virtual ~StyleTarget() = default;
    virtual const Style& current() const = 0;
    virtual void modify(const std::function<void(Style&, unsigned edges)>& change) = 0;
};

class EditorBase {
public:
    explicit EditorBase(std::shared_ptr<StyleTarget> target) : target_(std::move(target)) {}

protected:
    const Style& style() const { return target_->current(); }
    template <class F>
    void change(F&& f) {
        target_->modify([&](Style& s, unsigned) { f(s); });
    }
    std::shared_ptr<StyleTarget> target_;
};

}  // namespace detail

class FontEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    FontEditor& setName(const std::string& name);
    FontEditor& setSize(double points);
    FontEditor& setBold(bool on = true);
    FontEditor& setItalic(bool on = true);
    FontEditor& setUnderline(Underline type = Underline::Single);
    FontEditor& setStrikethrough(bool on = true);
    FontEditor& setSuperscript(bool on = true);
    FontEditor& setSubscript(bool on = true);
    FontEditor& setColor(const Color& color);
    const Font& get() const { return style().font; }
    const std::string& getName() const { return get().name; }
    double getSize() const { return get().size; }
    bool getBold() const { return get().bold; }
    bool getItalic() const { return get().italic; }
    Color getColor() const { return get().color; }
};

class FillEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    FillEditor& setFillType(FillType type);
    FillEditor& setStartColor(const Color& color);
    FillEditor& setEndColor(const Color& color);
    FillEditor& setRotation(double degrees);
    /// Shortcut: solid fill.
    FillEditor& setSolid(const Color& color);
    const Fill& get() const { return style().fill; }
};

class BorderEditor {
public:
    using Selector = std::function<void(Borders&, unsigned edges, const std::function<void(Border&)>&)>;
    BorderEditor(std::shared_ptr<detail::StyleTarget> target, Selector selector)
        : target_(std::move(target)), selector_(std::move(selector)) {}
    BorderEditor& setBorderStyle(BorderStyle style);
    BorderEditor& setColor(const Color& color);
    BorderEditor& set(BorderStyle style, const Color& color = {});

private:
    std::shared_ptr<detail::StyleTarget> target_;
    Selector selector_;
};

class BordersEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    BorderEditor getLeft();
    BorderEditor getRight();
    BorderEditor getTop();
    BorderEditor getBottom();
    BorderEditor getDiagonal();
    BorderEditor getAllBorders();  ///< all four edges of every cell
    BorderEditor getOutline();     ///< only the outline of the range
    BorderEditor getInside();      ///< only the lines inside the range
    BorderEditor getHorizontal();  ///< horizontal lines inside
    BorderEditor getVertical();    ///< vertical lines inside
    BordersEditor& setDiagonalDirection(bool up, bool down);
    const Borders& get() const { return style().borders; }
};

class AlignmentEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    AlignmentEditor& setHorizontal(HorizontalAlignment value);
    AlignmentEditor& setVertical(VerticalAlignment value);
    AlignmentEditor& setWrapText(bool on = true);
    AlignmentEditor& setShrinkToFit(bool on = true);
    AlignmentEditor& setTextRotation(int degrees);
    AlignmentEditor& setIndent(int level);
    AlignmentEditor& setReadingOrder(int order);
    const Alignment& get() const { return style().alignment; }
};

class NumberFormatEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    NumberFormatEditor& setFormatCode(const std::string& code);
    const std::string& getFormatCode() const { return style().numberFormat; }
};

class ProtectionEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    ProtectionEditor& setLocked(bool on = true);
    ProtectionEditor& setHidden(bool on = true);
    const Protection& get() const { return style().protection; }
};

/// Result of getStyle(). Reads from the first cell of the range and writes to all of it.
class StyleEditor : public detail::EditorBase {
public:
    using EditorBase::EditorBase;
    FontEditor getFont() { return FontEditor(target_); }
    FillEditor getFill() { return FillEditor(target_); }
    BordersEditor getBorders() { return BordersEditor(target_); }
    AlignmentEditor getAlignment() { return AlignmentEditor(target_); }
    NumberFormatEditor getNumberFormat() { return NumberFormatEditor(target_); }
    ProtectionEditor getProtection() { return ProtectionEditor(target_); }

    const Style& get() const { return style(); }
    /// Changes several fields in one pass; the fastest way for large ranges.
    StyleEditor& modify(const std::function<void(Style&)>& change);
    /// Also reports which edges of the range the cell is on (detail::Edge bits).
    StyleEditor& modifyWithEdges(const std::function<void(Style&, unsigned edges)>& change);
    /// Replaces the whole style with the given one.
    StyleEditor& apply(const Style& style);
    StyleEditor& setQuotePrefix(bool on = true);
};

}  // namespace sharpexcel
