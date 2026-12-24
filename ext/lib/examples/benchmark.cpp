// Measures the time to fill, to calculate and write, and to read. Each row has 8 values and 2 formulas.
// Usage: benchmark [rows] [file]
#include <chrono>
#include <cstdlib>
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

using namespace sharpexcel;

int main(int argc, char** argv) {
    const auto rows = static_cast<std::uint32_t>(argc > 1 ? std::atoi(argv[1]) : 100000);
    const std::string path = argc > 2 ? argv[2] : "benchmark.xlsx";
    auto start = std::chrono::steady_clock::now();
    const auto lap = [&](const char* name) {
        const auto now = std::chrono::steady_clock::now();
        std::cout << name << ": " << std::chrono::duration<double>(now - start).count() << " s\n";
        start = std::chrono::steady_clock::now();
    };
    try {
        {
            Workbook workbook;
            Worksheet& sheet = workbook.getActiveSheet();
            for (std::uint32_t r = 1; r <= rows; ++r) {
                const std::string n = std::to_string(r);
                sheet.setCellValue(1, r, r)
                    .setCellValue(2, r, "Customer " + std::to_string(r % 5000))
                    .setCellValue(3, r, r * 1.37);
                sheet.setCellValue(4, r, 46000 + r % 365)
                    .setCellValue(5, r, "Description line number " + n)
                    .setCellValue(6, r, r % 7 == 0);
                sheet.setCellValue(7, r, r % 100).setCellValue(8, r, 0.18);
                sheet.setCellValue(9, r, "=C" + n + "*G" + n).setCellValue(10, r, "=I" + n + "*(1+H" + n + ")");
            }
            sheet.getStyle("C1:C" + std::to_string(rows)).getNumberFormat().setFormatCode("#,##0.00");
            sheet.getStyle("D1:D" + std::to_string(rows)).getNumberFormat().setFormatCode("yyyy-mm-dd");
            lap("Filling");
            IOFactory::save(workbook, path);
            lap("Calculating and writing");
        }
        start = std::chrono::steady_clock::now();
        const auto workbook = IOFactory::load(path);
        lap("Reading");
        std::cout << workbook->getSheet(0).getCellCount() << " cells\n";
    } catch (const Exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
