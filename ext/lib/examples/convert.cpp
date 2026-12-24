// Converts between file formats; the input type is detected from the content, the output type from the
// extension.
// Usage: convert old.xls new.xlsx
#include <iostream>

#include <sharpexcel/sharpexcel.hpp>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: convert input output\n";
        return 2;
    }
    try {
        const auto workbook = sharpexcel::IOFactory::load(argv[1]);
        sharpexcel::IOFactory::save(*workbook, argv[2]);
        std::cout << argv[2] << " written (" << workbook->getSheetCount() << " sheets)\n";
    } catch (const sharpexcel::Exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
