// Biçimli bir satış raporu: formüller, koşullu biçim, grafik, açılır liste, yazdırma ayarları.
// Çalıştırma: rapor_olustur [cikti.xlsx]   (uzantı .xls, .ods, .csv ya da .html da olabilir)
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

using namespace sharpexcel;

int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : "satis_raporu.xlsx";
    try {
        Workbook workbook;
        workbook.setLocale("tr");
        workbook.getDefaultStyle().getFont().setName("Calibri").setSize(11);
        workbook.getProperties().setTitle("2026 Satış Raporu").setCreator("SharpExcel örneği");

        Worksheet& sheet = workbook.getActiveSheet();
        sheet.setTitle("Satışlar");

        // Başlık
        sheet.mergeCells("A1:F1").setCellValue("A1", "2026 Satış Raporu");
        auto title = sheet.getStyle("A1:F1");
        title.getFont().setSize(16).setBold().setColor("FFFFFF");
        title.getFill().setSolid("1F4E78");
        title.getAlignment().setHorizontal(HorizontalAlignment::Center).setVertical(VerticalAlignment::Center);
        sheet.getRowDimension(1).setRowHeight(30);

        // Veri
        sheet.fromArray({{"Ürün", "Bölge", "Adet", "Birim fiyat", "Tutar", "Durum"},
                         {"Çay", "Karadeniz", 120, 45.5},
                         {"Fındık", "Karadeniz", 80, 310},
                         {"İncir", "Ege", 45, 275.25},
                         {"Üzüm", "Ege", 200, 62.9},
                         {"Şeftali", "Marmara", 150, 38.4}},
                        "A3");
        const std::uint32_t first = 4, last = 8;
        for (std::uint32_t row = first; row <= last; ++row) {
            const std::string r = std::to_string(row);
            sheet.setCellValue("E" + r, "=C" + r + "*D" + r);
            sheet.setCellValue("F" + r, "Bekliyor");
        }
        sheet.setCellValue("A9", "Toplam").setCellValue("C9", "=SUM(C4:C8)").setCellValue("E9", "=SUM(E4:E8)");
        // Türkçe yazılmış formül de kullanılabilir.
        sheet.setCellValue("A11", "Ege payı").setCellValue("E11", Calculation::fromTurkish("=ETOPLA(B4:B8;\"Ege\";E4:E8)/E9"));

        // Biçim
        sheet.getStyle("A3:F3").getFont().setBold();
        sheet.getStyle("A3:F3").getFill().setSolid("D9E1F2");
        sheet.getStyle("A3:F9").getBorders().getAllBorders().set(BorderStyle::Thin, "A6A6A6");
        sheet.getStyle("A9:F9").getFont().setBold();
        sheet.getStyle("A9:F9").getBorders().getTop().set(BorderStyle::Medium, "1F4E78");
        sheet.getStyle("D4:E9").getNumberFormat().setFormatCode(NumberFormat::CurrencyTry);
        sheet.getStyle("E11").getNumberFormat().setFormatCode("0.0%");
        for (const char* column : {"A", "B", "C", "D", "E", "F"}) sheet.getColumnDimension(column).setAutoSize();

        // Tutarı 10.000 ₺'yi aşan satırlar yeşil
        DifferentialStyle good;
        good.fontColor = Color("006100");
        good.fill = Fill::solid("C6EFCE");
        sheet.addConditionalRule("E4:E8", ConditionalRule::cellIs(DataValidation::Operator::Greater, "10000", good));

        // Durum sütununda açılır liste
        DataValidation status = DataValidation::list({"Bekliyor", "Hazırlanıyor", "Gönderildi"});
        status.errorTitle = "Geçersiz durum";
        status.error = "Lütfen listeden seçin.";
        sheet.addDataValidation("F4:F8", status);

        // Grafik
        Chart chart(ChartType::Column, "Ürünlere göre tutar");
        chart.addSeries({"Satışlar!$E$3", "Satışlar!$A$4:$A$8", "Satışlar!$E$4:$E$8", Color("1F4E78")}).setPosition("A13", "G28");
        chart.legend = LegendPosition::None;
        sheet.addChart(chart);

        // Görünüm ve yazdırma
        sheet.freezePane("A4");
        sheet.setAutoFilter("A3:F8");
        sheet.getPageSetup().setPaperSize(PaperSize::A4).setOrientation(Orientation::Portrait).setFitToWidth(1).setFitToHeight(0);
        sheet.getHeaderFooter().setOddFooter("&L&D&RSayfa &P / &N");

        IOFactory::save(workbook, path);
        std::cout << path << " yazıldı. Toplam: " << sheet.getCell("E9").getFormattedValue() << ", Ege payı: " << sheet.getCell("E11").getFormattedValue() << "\n";
    } catch (const Exception& e) {
        std::cerr << "Hata: " << e.what() << "\n";
        return 1;
    }
}
