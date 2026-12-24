// Opens any spreadsheet (xlsx, xls, ods, csv) and prints its non-empty cells.
// Usage: read_file input.xlsx [sheet name]
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

using namespace sharpexcel;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: read_file input [sheet name]\n";
        return 2;
    }
    try {
        const auto reader = IOFactory::createReaderForFile(argv[1]);
        if (argc > 2) reader->setLoadSheetsOnly({argv[2]});
        const auto workbook = reader->load(argv[1]);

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
                        std::cout << "[could not be calculated: " << e.what() << "]";
                    }
                    if (cell.isFormula()) std::cout << "\t" << cell.getValue().toString();
                    std::cout << "\n";
                }
            }
        }
    } catch (const Exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
