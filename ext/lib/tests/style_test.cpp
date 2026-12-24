// Style editors, colors, and styles of columns, rows and the workbook.
#include "check.hpp"

using namespace sharpexcel;

namespace {

/// "thin none hair medium": left, top, right and bottom border of a cell
std::string borders(Worksheet& sheet, const std::string& cell) {
    static constexpr const char* kNames[] = {"none", "thin", "medium", "dashed", "dotted", "thick", "double", "hair"};
    const Borders b = sheet.getStyle(cell).get().borders;
    std::string out;
    for (const Border* side : {&b.left, &b.top, &b.right, &b.bottom})
        out += (out.empty() ? "" : " ") + std::string(kNames[static_cast<int>(side->style)]);
    return out;
}

}  // namespace

TEST(kinds_of_colors) {
    EQUAL(Color("FF0000").toHex(), "FFFF0000");
    EQUAL(Color("#80ff0000").toHex(), "80FF0000");
    EQUAL(Color::rgb(1, 2, 3).toHex(), "FF010203");
    EQUAL(Color().resolve(nullptr, 0xFF123456), 0xFF123456u);
    for (const char* wrong : {"", "red", "12345", "GG0000", "#1234567"}) THROWS(Color(wrong), Exception);
    // The palette of old files; 64 and above are the colors of the system.
    EQUAL(Color::indexed(2).toHex(), "FFFF0000");
    EQUAL(Color::indexed(10).toHex(), "FFFF0000");
    EQUAL(Color::indexed(64).resolve(nullptr, 0xFF111111), 0xFF111111u);
    // Theme colors, lighter and darker, in every part of the color circle
    EQUAL(Color::theme(1).toHex(), "FF000000");
    EQUAL(Color::theme(99).toHex(), "FF000000");
    const std::uint32_t theme[12] = {0xFFFF0000, 0xFFFF00FF, 0xFF00FF00, 0xFF0000FF, 0xFF808080, 0xFFC0A040, 0xFF40A0C0,
        0xFFA040C0, 0xFF102030, 0xFFF0E0D0, 0xFFFFFFFF, 0xFF000000};
    EQUAL(Color::theme(0, 0.5).toHex(theme), "FFFF8080");
    EQUAL(Color::theme(0, -0.5).toHex(theme), "FF800000");
    EQUAL(Color::theme(1, 0.5).toHex(theme), "FFFF80FF");
    EQUAL(Color::theme(2, -0.5).toHex(theme), "FF008000");
    EQUAL(Color::theme(3, 0.5).toHex(theme), "FF8080FF");
    EQUAL(Color::theme(4, 0.5).toHex(theme), "FFC0C0C0");
    EQUAL(Color::theme(10, -1).toHex(theme), "FF000000");
    CHECK(Color::theme(3) != Color::theme(3, 0.1));
}

TEST(font_editor) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    FontEditor font = s.getStyle("A1:B2").getFont();
    font.setName("Arial").setSize(20).setItalic().setUnderline(Underline::DoubleAccounting).setStrikethrough();
    font.setSuperscript();
    CHECK(font.get().superscript && !font.get().subscript);
    font.setSubscript();
    CHECK(!font.get().superscript && font.get().subscript);
    font.setSubscript(false).setSuperscript(false).setColor(Color::blue());
    const Font& f = s.getCell("B2").getStyle().font;
    EQUAL(font.getName(), "Arial");
    EQUAL(font.getSize(), 20);
    CHECK(font.getItalic() && !font.getBold() && f.strikethrough && !f.superscript && !f.subscript);
    EQUAL(f.underline, Underline::DoubleAccounting);
    CHECK(font.getColor() == Color::blue());
    CHECK(f != Font());
    THROWS(font.setSize(0), Exception);
    THROWS(font.setSize(500), Exception);
}

TEST(border_editor) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    BordersEditor b = s.getStyle("B2:D4").getBorders();
    b.getAllBorders().setBorderStyle(BorderStyle::Thin).setColor(Color::red());
    EQUAL(borders(s, "C3"), "thin thin thin thin");
    CHECK(s.getCell("C3").getStyle().borders.left.color == Color::red());
    b.getInside().set(BorderStyle::Hair);
    EQUAL(borders(s, "B2"), "thin thin hair hair");
    EQUAL(borders(s, "C3"), "hair hair hair hair");
    EQUAL(borders(s, "D4"), "hair hair thin thin");
    b.getVertical().setBorderStyle(BorderStyle::Medium);
    b.getHorizontal().setBorderStyle(BorderStyle::Dashed);
    EQUAL(borders(s, "B2"), "thin thin medium dashed");
    EQUAL(borders(s, "C3"), "medium dashed medium dashed");
    b.getOutline().setBorderStyle(BorderStyle::Thick);
    EQUAL(borders(s, "D4"), "medium dashed thick thick");
    BordersEditor one = s.getStyle("F1").getBorders();
    one.getLeft().setBorderStyle(BorderStyle::Thin);
    one.getTop().setBorderStyle(BorderStyle::Medium);
    one.getRight().setBorderStyle(BorderStyle::Dashed);
    one.getBottom().setBorderStyle(BorderStyle::Dotted);
    EQUAL(borders(s, "F1"), "thin medium dashed dotted");
    one.getDiagonal().set(BorderStyle::Double, Color::green());
    one.setDiagonalDirection(true, false);
    CHECK(one.get().diagonal == (Border{BorderStyle::Double, Color::green()}));
    CHECK(one.get().diagonalUp && !one.get().diagonalDown);
}

TEST(other_editors) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    StyleEditor style = s.getStyle("A1");
    style.getAlignment().setHorizontal(HorizontalAlignment::Center).setVertical(VerticalAlignment::Top);
    style.getAlignment().setWrapText().setShrinkToFit().setTextRotation(-90).setReadingOrder(2);
    const Alignment a = style.getAlignment().get();
    CHECK(a.wrapText && a.shrinkToFit);
    EQUAL(a.textRotation, -90);
    EQUAL(a.readingOrder, 2);
    EQUAL(a.vertical, VerticalAlignment::Top);
    // Only text at the left, right or distributed can be indented.
    style.getAlignment().setIndent(2);
    EQUAL(style.get().alignment.horizontal, HorizontalAlignment::Left);
    style.getAlignment().setHorizontal(HorizontalAlignment::Right).setIndent(3);
    EQUAL(style.get().alignment.horizontal, HorizontalAlignment::Right);
    THROWS(style.getAlignment().setTextRotation(91), Exception);
    THROWS(style.getAlignment().setReadingOrder(3), Exception);
    THROWS(style.getAlignment().setIndent(-1), Exception);
    style.getAlignment().setTextRotation(255);
    EQUAL(style.get().alignment.textRotation, 255);

    style.getProtection().setLocked(false).setHidden();
    CHECK(!style.getProtection().get().locked && style.getProtection().get().hidden);
    style.getFill()
        .setFillType(FillType::GradientLinear)
        .setStartColor(Color::red())
        .setEndColor(Color::blue())
        .setRotation(45);
    CHECK(style.getFill().get() == Fill::gradient(Color::red(), Color::blue(), 45));
    style.getFill().setSolid(Color::yellow());
    EQUAL(style.getFill().get().type, FillType::Solid);
    style.setQuotePrefix();
    CHECK(style.get().quotePrefix);
    style.modify([](Style& x) { x.numberFormat = "0.0"; });
    EQUAL(style.getNumberFormat().getFormatCode(), "0.0");
    unsigned seen = 0;
    s.getStyle("C3:D4").modifyWithEdges([&](Style& x, unsigned edges) {
        seen |= edges;
        x.font.bold = (edges & detail::EdgeLeft) != 0;
    });
    EQUAL(seen, 15);
    CHECK(s.getCell("C4").getStyle().font.bold && !s.getCell("D4").getStyle().font.bold);
}

TEST(styles_of_columns_rows_and_the_workbook) {
    Workbook wb;
    wb.getDefaultStyle().getFont().setName("Verdana");
    EQUAL(wb.getDefaultStyle().get().font.name, "Verdana");
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("B2", 1);
    s.getStyle("A:C").getFont().setBold();
    s.getStyle("2:3").getFont().setItalic();
    EQUAL(s.getStyle("C9").get().font.name, "Verdana");
    CHECK(s.getStyle("C9").get().font.bold && !s.getStyle("C9").get().font.italic);
    CHECK(s.getStyle("Z3").get().font.italic && !s.getStyle("Z3").get().font.bold);
    CHECK(s.getCell("B2").getStyle().font.bold && s.getCell("B2").getStyle().font.italic);
    EQUAL(s.getEffectiveStyleIndex({26, 3}), s.getRowDimensions().at(3).styleIndex);
    EQUAL(s.getEffectiveStyleIndex({3, 9}), s.getColumnDimensions().at(3).styleIndex);
    EQUAL(s.getEffectiveStyleIndex({26, 9}), 0);
    // Outline of whole rows: the line is drawn above the first and below the last one.
    s.getStyle("5:7").getBorders().getOutline().setBorderStyle(BorderStyle::Thin);
    EQUAL(borders(s, "D5"), "none thin none none");
    EQUAL(borders(s, "D6"), "none none none none");
    EQUAL(borders(s, "D7"), "none none none thin");
    // An area of the same size given as cells would need a billion of them.
    THROWS(s.getStyle("A1:XFC1048575").getFont().setBold(), Exception);
    Style copied = s.getStyle("B2").get();
    s.duplicateStyle(copied, "F1:F3 H1");
    CHECK(s.getCell("F3").getStyle() == copied && s.getCell("H1").getStyle() == copied);
    THROWS(wb.getStyleByIndex(9999), Exception);
    THROWS(s.getCell("A1").setStyleIndex(9999), Exception);
}
