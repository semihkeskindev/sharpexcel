// Workbook and sheet operations: cells, styles, merges, insertion/deletion, copying, filters.
#include <algorithm>
#include <random>
#include <vector>
#include "check.hpp"

using namespace sharpexcel;

TEST(cell_values) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "text")
        .setCellValue("A2", 42)
        .setCellValue("A3", 1.5)
        .setCellValue("A4", true)
        .setCellValue("A5", "=A2*2")
        .setCellValue("A6", "00123");
    EQUAL(s.getCell("A1").getDataType(), DataType::String);
    EQUAL(s.getCell("A2").getValue(), 42);
    EQUAL(s.getCell("A4").getValue(), true);
    CHECK(s.getCell("A5").isFormula());
    EQUAL(s.getCell("A5").getCalculatedValue(), 84);
    EQUAL(s.getCell("A6").getValue(), "00123");
    s.setCellValueExplicit("A7", "=x", DataType::String);
    CHECK(!s.getCell("A7").isFormula());
    CHECK(s.findCell("Z99") == nullptr);
    EQUAL(s.getHighestRow(), 7);
    EQUAL(s.getHighestColumn(), "A");
    THROWS(s.getCell("A1").getValue().number(), Exception);
    EQUAL(s.setCellValue("B9", std::nan("")).getCell("B9").getValue(), ErrorCode::Num);
    s.removeCell("B9");
    // A reference keeps pointing to the same cell when rows are inserted.
    Cell& cell = s.getCell("A2");
    for (std::uint32_t i = 1; i <= 5000; ++i) s.setCellValue(3, i, i);
    s.insertNewRowBefore(1);
    EQUAL(cell.getCoordinate(), "A3");
    EQUAL(cell.getValue(), 42);
}

TEST(array_transfer) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"Name", "Quantity"}, {"Apple", 3}, {"Pear", nullptr}, {"Total", "=SUM(B2:B3)"}}, "A1");
    CHECK(s.findCell("B3") == nullptr);
    const CellArray values = s.toArray();
    EQUAL(values.rows, 4);
    EQUAL(values.at(3, 1), 3);
    EQUAL(s.rangeToArray("B4", false).at(0, 0).toString(), "=SUM(B2:B3)");
    s.getStyle("B2").getNumberFormat().setFormatCode("0.0");
    EQUAL(s.rangeToArray("B2:B2", true, true).at(0, 0), "3.0");
    int cells = 0;
    for (const auto& row : s.rows()) {
        for (const Cell& c : row) cells += c.getColumn() > 0;
    }
    EQUAL(cells, 7);
}

TEST(styles) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.getStyle("A1:C3").getFont().setBold().setColor("FF0000");
    s.getStyle("B2").getFont().setItalic();
    CHECK(s.getCell("A1").getStyle().font.bold);
    CHECK(s.getCell("B2").getStyle().font.bold && s.getCell("B2").getStyle().font.italic);
    CHECK(!s.getCell("D4").getStyle().font.bold);
    s.getStyle("A1:C3").getBorders().getOutline().setBorderStyle(BorderStyle::Medium);
    EQUAL(s.getCell("A1").getStyle().borders.left.style, BorderStyle::Medium);
    EQUAL(s.getCell("A1").getStyle().borders.right.style, BorderStyle::None);
    EQUAL(s.getCell("B2").getStyle().borders.top.style, BorderStyle::None);
    EQUAL(s.getCell("C3").getStyle().borders.bottom.style, BorderStyle::Medium);
    // The format of a whole column creates no cells; it is passed on to cells added later.
    const std::size_t before = s.getCellCount();
    s.getStyle("F:F").getNumberFormat().setFormatCode("0.00");
    EQUAL(s.getCellCount(), before);
    s.setCellValue("F10", 2);
    EQUAL(s.getCell("F10").getFormattedValue(), "2.00");
    // The same style is kept in the pool only once.
    const std::size_t styles = wb.getStyleCount();
    for (std::uint32_t r = 20; r < 220; ++r) s.getStyle(1, r).getFont().setBold().setColor("FF0000");
    EQUAL(wb.getStyleCount(), styles);
    wb.getDefaultStyle().getFont().setName("Arial");
    EQUAL(s.getCell("Z50").getStyle().font.name, "Arial");
}

TEST(merging) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "a").setCellValue("B1", "b");
    s.mergeCells("A1:C2");
    CHECK(s.getCell("B1").getValue().isNull());
    THROWS(s.mergeCells("C2:D3"), Exception);
    s.unmergeCells("A1:C2");
    CHECK(s.getMergedCells().empty());
}

TEST(row_insertion_and_deletion) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Data");
    Worksheet& other = wb.createSheet("Summary");
    for (std::uint32_t r = 1; r <= 10; ++r) s.setCellValue(1, r, r);
    s.setCellValue("B1", "=SUM(A1:A10)").setCellValue("B2", "=A5+$A$6").setCellValue("B3", "=\"A5\"&A5");
    other.setCellValue("A1", "=SUM(Data!A1:A10)").setCellValue("A2", "=A5");
    wb.addNamedRange("Area", s, "A3:A7");
    s.mergeCells("D5:E6");
    s.getComment("A5") = Comment("note");
    s.setHyperlink("A6", {"https://example.com"});
    s.addDataValidation("A5:A8", DataValidation::whole(1, 5));
    s.addConditionalRule("A1:A10", ConditionalRule::expression("A1>3", {}));
    s.getRowDimension(5).setRowHeight(40);

    s.insertNewRowBefore(5, 2);
    EQUAL(s.getCell("A7").getValue(), 5);
    EQUAL(s.getCell("B1").getValue().toString(), "=SUM(A1:A12)");
    EQUAL(s.getCell("B2").getValue().toString(), "=A7+$A$8");
    EQUAL(s.getCell("B3").getValue().toString(), "=\"A5\"&A7");
    EQUAL(other.getCell("A1").getValue().toString(), "=SUM(Data!A1:A12)");
    EQUAL(other.getCell("A2").getValue().toString(), "=A5");
    EQUAL(wb.getDefinedName("Area")->formula, "Data!$A$3:$A$9");
    EQUAL(s.getMergedCells()[0].toString(), "D7:E8");
    EQUAL(s.getComments().begin()->first.toString(), "A7");
    EQUAL(s.getHyperlinks().begin()->first.toString(), "A8");
    EQUAL(s.getDataValidations()[0].first[0].toString(), "A7:A10");
    EQUAL(s.getConditionalFormats()[0].ranges[0].toString(), "A1:A12");
    EQUAL(s.getRowDimension(7).height, 40);
    EQUAL(s.getCell("B1").getCalculatedValue(), 55);

    s.removeRow(5, 2);
    EQUAL(s.getCell("B1").getValue().toString(), "=SUM(A1:A10)");
    s.removeRow(5);
    EQUAL(s.getCell("B2").getValue().toString(), "=#REF!+$A$5");
    EQUAL(s.getCell("B1").getCalculatedValue(), 50);
    CHECK(s.getComments().empty());
    EQUAL(s.getMergedCells()[0].toString(), "D5:E5");
}

TEST(column_insertion_and_deletion) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{1, 2, 3, "=SUM(A1:C1)"}});
    s.getColumnDimension("B").setWidth(30);
    s.insertNewColumnBefore("B");
    EQUAL(s.getCell("E1").getValue().toString(), "=SUM(A1:D1)");
    EQUAL(s.getColumnDimension("C").width, 30);
    s.removeColumn("A");
    EQUAL(s.getCell("D1").getValue().toString(), "=SUM(A1:C1)");
    EQUAL(s.getCell("D1").getCalculatedValue(), 5);
}

TEST(sheets) {
    Workbook wb;
    wb.getActiveSheet().setTitle("One");
    wb.createSheet("Fünf").setCellValue("A1", 7);
    wb.getSheet(0).setCellValue("A1", "=Fünf!A1+1");
    wb.getSheetByName("Fünf")->setTitle("New Name");
    EQUAL(wb.getSheet(0).getCell("A1").getValue().toString(), "='New Name'!A1+1");
    EQUAL(wb.getSheet(0).getCell("A1").getCalculatedValue(), 8);
    THROWS(wb.createSheet("new name"), Exception);
    THROWS(wb.createSheet("a/b"), Exception);
    THROWS(wb.createSheet(std::string(32, 'x')), Exception);
    wb.createSheet("Três", 0);
    EQUAL(wb.getSheetNames()[0], "Três");
    wb.moveSheet(0, 2);
    EQUAL(wb.getSheetNames()[2], "Três");
    wb.removeSheetByIndex(1);
    EQUAL(wb.getSheet(0).getCell("A1").getValue().toString(), "=#REF!+1");
    EQUAL(wb.getSheet(0).getCell("A1").getCalculatedValue(), ErrorCode::Ref);
}

TEST(sheet_copying) {
    Workbook source;
    Worksheet& s = source.getActiveSheet();
    s.setTitle("Source");
    s.setCellValue("A1", 5).setCellValue("A2", "=A1*2");
    s.getStyle("A1").getFill().setSolid("FFFF00");
    s.mergeCells("C1:D2");
    s.getComment("A1") = Comment("note", "Ann");
    Worksheet& same = source.copySheet(s);
    same.setCellValue("A1", 10);
    EQUAL(same.getCell("A2").getCalculatedValue(), 20);
    EQUAL(s.getCell("A2").getCalculatedValue(), 10);

    Workbook target;
    Worksheet& copy = target.copySheet(s, "Copy");
    EQUAL(copy.getCell("A1").getStyle().fill.startColor.toHex(), "FFFFFF00");
    EQUAL(copy.getMergedCells().size(), 1);
    EQUAL(copy.getComments().size(), 1);
    EQUAL(copy.getCell("A2").getCalculatedValue(), 10);
}

TEST(filter) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.fromArray({{"Product", "Quantity"}, {"Apple", 5}, {"Pear", 12}, {"Apple", 20}, {"Cherry", 1}});
    AutoFilter& filter = s.setAutoFilter("A1:B5");
    filter.column("A").values = {"Apple", "Pear"};
    filter.column("B").conditions = {{DataValidation::Operator::Greater, "10"}};
    s.applyAutoFilter();
    const auto visible = [&](std::uint32_t row) {
        const auto it = s.getRowDimensions().find(row);
        return it == s.getRowDimensions().end() || it->second.visible;
    };
    CHECK(visible(1));
    CHECK(!visible(2));
    CHECK(visible(3));
    CHECK(visible(4));
    CHECK(!visible(5));
}

TEST(value_binder) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    wb.setValueBinder(std::make_shared<AdvancedValueBinder>("de"));
    wb.setLocale("de");
    s.setCellValue("A1", "1.250,50")
        .setCellValue("A2", "18 %")
        .setCellValue("A3", "23.12.2026")
        .setCellValue("A4", "WAHR")
        .setCellValue("A5", "hello")
        .setCellValue("A6", "€1.250,00")
        .setCellValue("A7", "a\nb")
        .setCellValue("A8", "=1+1");
    EQUAL(s.getCell("A1").getValue(), 1250.5);
    NEAR(s.getCell("A2").getValue().number(), 0.18);
    EQUAL(s.getCell("A2").getFormattedValue(), "18%");
    EQUAL(s.getCell("A3").getValue(), 46379);
    EQUAL(s.getCell("A3").getFormattedValue(), "23.12.2026");
    EQUAL(s.getCell("A4").getValue(), true);
    EQUAL(s.getCell("A5").getValue(), "hello");
    EQUAL(s.getCell("A6").getFormattedValue(), "€1.250,00");
    CHECK(s.getCell("A7").getStyle().alignment.wrapText);
    EQUAL(s.getCell("A8").getCalculatedValue(), 2);
}

TEST(column_width) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "short").setCellValue("B1", "a much longer text and therefore a wide column");
    s.getColumnDimension("A").setAutoSize();
    s.getColumnDimension("B").setAutoSize();
    s.calculateColumnWidths();
    CHECK(s.getColumnDimension("A").width > 4 && s.getColumnDimension("A").width < 9);
    CHECK(s.getColumnDimension("B").width > 35 && s.getColumnDimension("B").width < 60);
}

TEST(formula_that_cannot_be_calculated_does_not_prevent_saving) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "=A1+1").setCellValue("A2", "=UNKNOWN(1)").setCellValue("A3", "=\"(\"&'a(b'!A1");
    s.getColumnDimension("A").setAutoSize();
    for (const char* type : {"Xlsx", "Xls", "Ods", "Csv", "Html"})
        CHECK(!IOFactory::createWriter(wb, type)->saveToMemory().empty());
    // No file that Excel would treat as damaged is produced.
    for (const char* formula : {"=SUM(1", "=1)", "=\"a", "={1,2", "=(1}"}) {
        s.setCellValue("A3", formula);
        for (const char* type : {"Xlsx", "Xls", "Ods"})
            THROWS(IOFactory::createWriter(wb, type)->saveToMemory(), WriterException);
    }
}

TEST(row_height_limit) {
    Workbook wb;
    wb.getActiveSheet().setCellValue("A1", 1).getRowDimension(1).setRowHeight(1000);
    for (const char* type : {"Xlsx", "Xls"}) {
        const auto back =
            IOFactory::createReader(type)->loadFromMemory(IOFactory::createWriter(wb, type)->saveToMemory());
        EQUAL(back->getSheet(0).getRowDimensions().at(1).height, 409.5);
    }
}

TEST(password_hash) {
    // the same values as openpyxl
    EQUAL(hashPassword("test"), "CBEB");
    EQUAL(hashPassword("x"), "CEBA");
}

TEST(used_columns) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    EQUAL(s.getHighestColumn(), "A");
    s.setCellValue("C5", 1);
    s.setCellValue("H2", 2);
    s.setCellValue("H9", 3);
    EQUAL(s.calculateWorksheetDimension().toString(), "C2:H9");
    EQUAL(s.getHighestRow(8), 9u);
    EQUAL(s.getHighestRow(3), 5u);
    EQUAL(s.getHighestRow(4), 1u);
    EQUAL(s.getHighestColumnIndex(2), 8u);
    EQUAL(s.getHighestColumnIndex(5), 3u);
    EQUAL(s.getHighestColumnIndex(4), 1u);
    s.removeCell("H2");
    EQUAL(s.getHighestColumn(), "H");
    s.removeCell("H9");
    EQUAL(s.calculateWorksheetDimension().toString(), "C5");
    s.insertNewColumnBefore("A", 3);
    EQUAL(s.calculateWorksheetDimension().toString(), "F5");
    s.setCellValue("Z1", 1);
    s.removeColumn("F");
    EQUAL(s.calculateWorksheetDimension().toString(), "Y1");
}

TEST(input_with_leading_zeros) {
    // Dates and times may start with zero; "00123", made up of digits only, is an identifier.
    Workbook wb;
    wb.setValueBinder(std::make_shared<AdvancedValueBinder>("de"));
    Worksheet& s = wb.getActiveSheet();
    s.setCellValue("A1", "01.02.2026");
    s.setCellValue("A2", "09:30");
    s.setCellValue("A3", "00123");
    s.setCellValue("A4", "0,5");
    EQUAL(s.getCell("A1").getValue().number(), Date::toSerial(2026, 2, 1));
    CHECK(std::abs(s.getCell("A2").getValue().number() - 9.5 / 24) < 1e-12);
    EQUAL(s.getCell("A3").getValue().string(), "00123");
    EQUAL(s.getCell("A4").getValue().number(), 0.5);
    const auto csv = CsvReader().setLocale("de").setDelimiter(';').loadFromMemory("01.02.2026;0532;09:30\n");
    EQUAL(csv->getActiveSheet().getCell("A1").getValue().number(), Date::toSerial(2026, 2, 1));
    EQUAL(csv->getActiveSheet().getCell("B1").getValue().string(), "0532");
    CHECK(csv->getActiveSheet().getCell("C1").getValue().isNumber());
}

// The range index gives the same results as a plain list that goes through the items one by one, for adding,
// deleting and finding overlaps.
TEST(range_set) {
    std::mt19937 random(11);
    for (int round = 0; round < 60; ++round) {
        detail::RangeSet set;
        std::vector<CellRange> plain;
        const std::uint32_t rows = round % 3 == 0 ? 40 : round % 3 == 1 ? 3000 : kMaxRow;
        for (int step = 0; step < 400; ++step) {
            const std::uint32_t column = 1 + static_cast<std::uint32_t>(random() % 30),
                                row = 1 + static_cast<std::uint32_t>(random() % rows);
            const std::uint32_t height = random() % 8 == 0 ? static_cast<std::uint32_t>(random() % rows)
                                                           : static_cast<std::uint32_t>(random() % 4);
            const CellRange range(column, row, std::min(kMaxColumn, column + static_cast<std::uint32_t>(random() % 4)),
                std::min(kMaxRow, row + height));
            const auto found =
                std::find_if(plain.begin(), plain.end(), [&](const CellRange& r) { return r.intersects(range); });
            const CellRange* const overlap = set.overlapping(range);
            CHECK((overlap != nullptr) == (found != plain.end()) && (!overlap || overlap->intersects(range)));
            if (!overlap) {
                set.add(range);
                plain.push_back(range);
            } else if (random() % 3 == 0) {
                const CellRange gone = *overlap;
                set.erase(gone);
                plain.erase(std::find(plain.begin(), plain.end(), gone));
            }
            CHECK(set.items().size() == plain.size());
            const CellRange* const at = set.find(range.first);
            const auto expected =
                std::find_if(plain.begin(), plain.end(), [&](const CellRange& r) { return r.contains(range.first); });
            CHECK((at != nullptr) == (expected != plain.end()) && (!at || *at == *expected));
        }
    }
}

TEST(merge_index) {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    for (std::uint32_t r = 1; r <= 40000; ++r) {  // this would take seconds if the overlap check were quadratic
        s.mergeCells(CellRange(1, r, 3, r).toString());
        s.mergeCells(CellRange(4, r, 5, r).toString());
    }
    EQUAL(s.getMergedCells().size(), 80000u);
    THROWS(s.mergeCells("C7:D9"), Exception);
    s.mergeCells("A7:C7");  // the same again: nothing changes
    EQUAL(s.getMergedCells().size(), 80000u);
    s.unmergeCells("A7:C7").unmergeCells("A8:C8");
    s.mergeCells("A7:C8");
    THROWS(s.mergeCells("A8:B8"), Exception);
    s.insertNewRowBefore(1, 5);
    THROWS(s.mergeCells("A12:C12"), Exception);
    s.unmergeCells("A12:C13");
    s.mergeCells("B12:C12");
    THROWS(s.unmergeCells("A12:B12"), Exception);
    CHECK(s.getMergedRange(CellAddress::parse("B7")) &&
        *s.getMergedRange(CellAddress::parse("B7")) == CellRange::parse("A7:C7"));
    s.unmergeCells("A7:C7");  // a range that moves when rows are inserted
    CHECK(!s.getMergedRange(CellAddress::parse("B7")) && !s.getMergedRange(CellAddress::parse("Z1")));
}
