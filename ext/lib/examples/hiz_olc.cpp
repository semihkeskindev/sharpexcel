// Doldurma, hesaplayıp yazma ve okuma sürelerini ölçer. Her satırda 8 değer ve 2 formül vardır.
// Çalıştırma: hiz_olc [satır sayısı] [dosya]
#include <chrono>
#include <cstdlib>
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

using namespace sharpexcel;

int main(int argc, char** argv) {
    const auto rows = static_cast<std::uint32_t>(argc > 1 ? std::atoi(argv[1]) : 100000);
    const std::string path = argc > 2 ? argv[2] : "hiz_testi.xlsx";
    auto start = std::chrono::steady_clock::now();
    const auto lap = [&](const char* name) {
        const auto now = std::chrono::steady_clock::now();
        std::cout << name << ": " << std::chrono::duration<double>(now - start).count() << " sn\n";
        start = std::chrono::steady_clock::now();
    };
    try {
        {
            Workbook workbook;
            Worksheet& sheet = workbook.getActiveSheet();
            for (std::uint32_t r = 1; r <= rows; ++r) {
                const std::string n = std::to_string(r);
                sheet.setCellValue(1, r, r).setCellValue(2, r, "Müşteri " + std::to_string(r % 5000)).setCellValue(3, r, r * 1.37);
                sheet.setCellValue(4, r, 46000 + r % 365).setCellValue(5, r, "Açıklama satırı numara " + n).setCellValue(6, r, r % 7 == 0);
                sheet.setCellValue(7, r, r % 100).setCellValue(8, r, 0.18);
                sheet.setCellValue(9, r, "=C" + n + "*G" + n).setCellValue(10, r, "=I" + n + "*(1+H" + n + ")");
            }
            sheet.getStyle("C1:C" + std::to_string(rows)).getNumberFormat().setFormatCode("#,##0.00");
            sheet.getStyle("D1:D" + std::to_string(rows)).getNumberFormat().setFormatCode("dd.mm.yyyy");
            lap("Doldurma");
            IOFactory::save(workbook, path);
            lap("Hesaplama ve yazma");
        }
        start = std::chrono::steady_clock::now();
        const auto workbook = IOFactory::load(path);
        lap("Okuma");
        std::cout << workbook->getSheet(0).getCellCount() << " hücre\n";
    } catch (const Exception& e) {
        std::cerr << "Hata: " << e.what() << "\n";
        return 1;
    }
}
