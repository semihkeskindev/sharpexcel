// Herhangi bir tabloyu (xlsx, xls, ods, csv) açıp dolu hücrelerini ekrana yazar.
// Çalıştırma: dosya_oku girdi.xlsx [sayfa adı]
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

using namespace sharpexcel;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Kullanım: dosya_oku girdi [sayfa adı]\n";
        return 2;
    }
    try {
        const auto reader = IOFactory::createReaderForFile(argv[1]);
        if (argc > 2) reader->setLoadSheetsOnly({argv[2]});
        const auto workbook = reader->load(argv[1]);
        workbook->setLocale("tr");

        for (std::size_t i = 0; i < workbook->getSheetCount(); ++i) {
            const Worksheet& sheet = workbook->getSheet(i);
            std::cout << "== " << sheet.getTitle() << " (" << sheet.calculateWorksheetDimension().toString() << ")\n";
            for (const auto& row : sheet.rows()) {
                for (const Cell& cell : row) {
                    if (cell.getValue().isNull()) continue;
                    std::cout << cell.getCoordinate() << "\t";
                    try {
                        std::cout << cell.getFormattedValue();
                    } catch (const CalculationException& e) {
                        std::cout << "[hesaplanamadı: " << e.what() << "]";
                    }
                    if (cell.isFormula()) std::cout << "\t" << cell.getValue().toString();
                    std::cout << "\n";
                }
            }
        }
    } catch (const Exception& e) {
        std::cerr << "Hata: " << e.what() << "\n";
        return 1;
    }
}
