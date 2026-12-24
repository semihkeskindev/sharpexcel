// A formatted sales report: formulas, conditional formatting, chart, drop-down list, print settings.
// Usage: create_report [output.xlsx]   (the extension can also be .xls, .ods, .csv or .html)
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

using namespace sharpexcel;

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "sales_report.xlsx";
    try {
        Workbook workbook;
        workbook.getDefaultStyle().getFont().setName("Calibri").setSize(11);
        workbook.getProperties().setTitle("Sales Report 2026").setCreator("SharpExcel example");

        Worksheet& sheet = workbook.getActiveSheet();
        sheet.setTitle("Sales");

        // Title
        sheet.mergeCells("A1:F1").setCellValue("A1", "Sales Report 2026");
        auto title = sheet.getStyle("A1:F1");
        title.getFont().setSize(16).setBold().setColor("FFFFFF");
        title.getFill().setSolid("1F4E78");
        title.getAlignment().setHorizontal(HorizontalAlignment::Center).setVertical(VerticalAlignment::Center);
        sheet.getRowDimension(1).setRowHeight(30);

        // Data
        sheet.fromArray({{"Product", "Region", "Quantity", "Unit price", "Amount", "Status"},
                         {"Tea", "North", 120, 45.5},
                         {"Hazelnuts", "North", 80, 310},
                         {"Figs", "West", 45, 275.25},
                         {"Grapes", "West", 200, 62.9},
                         {"Peaches", "South", 150, 38.4}},
                        "A3");
        const std::uint32_t first = 4, last = 8;
        for (std::uint32_t row = first; row <= last; ++row) {
            const std::string r = std::to_string(row);
            sheet.setCellValue("E" + r, "=C" + r + "*D" + r);
            sheet.setCellValue("F" + r, "Pending");
        }
        sheet.setCellValue("A9", "Total").setCellValue("C9", "=SUM(C4:C8)").setCellValue("E9", "=SUM(E4:E8)");
        sheet.setCellValue("A11", "Share of the West").setCellValue("E11", "=SUMIF(B4:B8,\"West\",E4:E8)/E9");

        // Formatting
        sheet.getStyle("A3:F3").getFont().setBold();
        sheet.getStyle("A3:F3").getFill().setSolid("D9E1F2");
        sheet.getStyle("A3:F9").getBorders().getAllBorders().set(BorderStyle::Thin, "A6A6A6");
        sheet.getStyle("A9:F9").getFont().setBold();
        sheet.getStyle("A9:F9").getBorders().getTop().set(BorderStyle::Medium, "1F4E78");
        sheet.getStyle("D4:E9").getNumberFormat().setFormatCode(NumberFormat::CurrencyUsd);
        sheet.getStyle("E11").getNumberFormat().setFormatCode("0.0%");
        for (const char* column : {"A", "B", "C", "D", "E", "F"}) sheet.getColumnDimension(column).setAutoSize();

        // Rows with an amount above 10,000 in green
        DifferentialStyle good;
        good.fontColor = Color("006100");
        good.fill = Fill::solid("C6EFCE");
        sheet.addConditionalRule("E4:E8", ConditionalRule::cellIs(DataValidation::Operator::Greater, "10000", good));

        // Drop-down list in the status column
        DataValidation status = DataValidation::list({"Pending", "In progress", "Shipped"});
        status.errorTitle = "Invalid status";
        status.error = "Please choose from the list.";
        sheet.addDataValidation("F4:F8", status);

        // Chart
        Chart chart(ChartType::Column, "Amount by product");
        chart.addSeries({"Sales!$E$3", "Sales!$A$4:$A$8", "Sales!$E$4:$E$8", Color("1F4E78")}).setPosition("A13", "G28");
        chart.legend = LegendPosition::None;
        sheet.addChart(chart);

        // View and printing
        sheet.freezePane("A4");
        sheet.setAutoFilter("A3:F8");
        sheet.getPageSetup().setPaperSize(PaperSize::A4).setOrientation(Orientation::Portrait).setFitToWidth(1).setFitToHeight(0);
        sheet.getHeaderFooter().setOddFooter("&L&D&RPage &P / &N");

        IOFactory::save(workbook, path);
        std::cout << path << " written. Total: " << sheet.getCell("E9").getFormattedValue()
                  << ", share of the West: " << sheet.getCell("E11").getFormattedValue() << "\n";
    } catch (const Exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
