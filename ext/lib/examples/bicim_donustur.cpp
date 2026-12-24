// Dosya biçimleri arasında çevirir; girdinin türü içeriğinden, çıktının türü uzantısından anlaşılır.
// Çalıştırma: bicim_donustur eski.xls yeni.xlsx
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Kullanım: bicim_donustur girdi cikti\n";
        return 2;
    }
    try {
        const auto workbook = sharpexcel::IOFactory::load(argv[1]);
        sharpexcel::IOFactory::save(*workbook, argv[2]);
        std::cout << argv[2] << " yazıldı (" << workbook->getSheetCount() << " sayfa)\n";
    } catch (const sharpexcel::Exception& e) {
        std::cerr << "Hata: " << e.what() << "\n";
        return 1;
    }
}
