// Formül motoru. Çoğu zaman doğrudan gerekmez; Cell::getCalculatedValue() bunu kullanır.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sharpexcel/value.hpp"

namespace sharpexcel {

class Cell;
class Workbook;
class Worksheet;

class Calculation {
public:
    /// Her argüman bir dizidir; tek değer 1×1 dizi olarak gelir.
    using UserFunction = std::function<CellValue(const std::vector<CellArray>& arguments)>;

    explicit Calculation(Workbook& workbook);
    ~Calculation();
    Calculation(const Calculation&) = delete;
    Calculation& operator=(const Calculation&) = delete;

    CellValue calculateCell(const Cell& cell);
    /// Hücreye yazmadan formül hesaplar: calculate("=SUM(A1:A5)*1.2", sheet)
    CellValue calculate(std::string_view formula, const Worksheet& sheet, CellAddress at = {});
    /// Sonucu dizi olan formüller için.
    CellArray calculateArray(std::string_view formula, const Worksheet& sheet, CellAddress at = {});

    /// Formüllerde kullanılabilecek yeni fonksiyon ekler. maxArguments = -1: sınırsız. Tek değerli bir
    /// argüman hata ise fonksiyon çağrılmaz, hata sonuç olur; aralıklardaki hatalar olduğu gibi verilir.
    void registerFunction(std::string name, int minArguments, int maxArguments, UserFunction function);

    /// Önbellek, kitap değiştikçe kendiliğinden yenilenir; buna yalnızca NOW/RAND gibi
    /// fonksiyonları değişiklik olmadan yeniden hesaplatmak için ihtiyaç duyulur.
    void clearCache();

    static std::vector<std::string> getFunctionNames();
    static bool isFunctionSupported(std::string_view name);
    /// En az ve en çok argüman sayısı; sınırsızsa ikincisi -1. Bilinmeyen adda boş.
    static std::optional<std::pair<int, int>> getFunctionArguments(std::string_view name);

    /// Türkçe Excel formülünü dosyalarda saklanan İngilizce biçime çevirir:
    /// "=EĞER(A1>0;TOPLA(B1:B5);0,5)" → "=IF(A1>0,SUM(B1:B5),0.5)"
    static std::string fromTurkish(std::string_view formula);
    static std::string toTurkish(std::string_view formula);

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace sharpexcel
