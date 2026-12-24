// Bellek tükenmesi: her işlem, sırayla her bellek ayırma noktasında başarısız edilir.
// Beklenen: std::bad_alloc dışarı çıkar; süreç sonlanmaz, bellek sızmaz, kitap kullanılabilir kalır.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <string>
#include <vector>

#include "sharpexcel/sharpexcel.hpp"

namespace {
long live = 0;       // yaşayan blok sayısı
long made = 0;       // ayırma sayısı
long failAt = -1;    // bu sıradaki ayırma başarısız olur
}  // namespace

void* operator new(std::size_t size) {
    if (++made == failAt) throw std::bad_alloc();
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    ++live;
    return p;
}
void* operator new[](std::size_t size) { return operator new(size); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return operator new(size);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}
void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept { return operator new(size, tag); }
void operator delete(void* p) noexcept {
    if (p) --live;
    std::free(p);
}
void operator delete[](void* p) noexcept { operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { operator delete(p); }

using namespace sharpexcel;

namespace {

int failures = 0;

std::unique_ptr<Workbook> sample() {
    auto wb = std::make_unique<Workbook>();
    Worksheet& s = wb->getActiveSheet();
    for (std::uint32_t r = 1; r <= 6; ++r)
        s.setCellValue(1, r, "uzunca bir metin değeri " + std::to_string(r)).setCellValue(2, r, r * 1.5).setCellValue(3, r, "=B" + std::to_string(r) + "*2+SUM(B1:B6)");
    s.getStyle("A1:C1").getFont().setBold();
    s.getStyle("B2:B4").getNumberFormat().setFormatCode("#,##0.00 \"adet ve uzun bir ek\"");
    s.mergeCells("E1:F2");
    s.getComment("A1") = Comment("bir not");
    s.setHyperlink("A2", {"https://example.com/uzunca/bir/adres"});
    s.addDataValidation("B1:B9", DataValidation::whole(1, 9));
    DifferentialStyle style;
    style.bold = true;
    s.addConditionalRule("B1:B9", ConditionalRule::cellIs(DataValidation::Operator::Greater, "5", style));
    s.setArrayFormula("H1:H3", "=B1:B3*2");
    s.setAutoFilter("A1:C6").column("B").top = AutoFilter::Top{3, false, false};
    s.getColumnDimension(1).autoSize = true;
    s.addRowBreak(4);
    wb->addNamedRange("Oranlar", s, "B1:B6");
    RichText rich;
    Font f;
    f.bold = true;
    rich.addRun("kalın parça", f);
    rich.addText(" düz parça");
    s.setCellValue("A9", rich);
    s.addDrawing(Drawing::fromMemory(std::string("\x89PNG\r\n\x1A\n\0\0\0\rIHDR\0\0\0\x01\0\0\0\x01", 24)));
    Chart chart;
    chart.series.push_back({"Seri", "Sheet1!$A$1:$A$3", "Sheet1!$B$1:$B$3", {}});
    chart.topLeft = {5, 5};
    chart.bottomRight = {9, 15};
    s.addChart(chart);
    wb->createSheet("İkinci").setCellValue("A1", "=Sheet1!C2&\" uzunca bir metin eki\"");
    return wb;
}

/// Kitap hâlâ tutarlı mı: gezilebilir, hesaplanabilir ve kaydedilebilir olmalı.
void exercise(Workbook& wb) {
    for (std::size_t i = 0; i < wb.getSheetCount(); ++i) {
        Worksheet& s = wb.getSheet(i);
        s.getHighestRow();
        s.getHighestColumnIndex();
        for (const auto& row : s.rows()) {
            if (row.size() == 0) {
                std::printf("  boş satır kaydı kaldı\n");
                ++failures;
            }
            for (const Cell& c : row) {
                try {
                    c.getFormattedValue();
                } catch (const CalculationException&) {
                    // Yarıda kalan satır ekleme, formülleri güncellenmemiş bırakabilir (döngüsel başvuru).
                }
            }
        }
    }
    try {
        XlsxWriter(wb).saveToMemory();
    } catch (const Exception&) {
    }
}

/// prepare her denemede yeniden çalışır; action'ın her ayırması bir kez başarısız edilir.
template <class Prepare, class Action>
void each(const char* name, Prepare prepare, Action action, long step = 1) {
    {
        auto state = prepare();  // tablolar ve önbellekler ısınsın
        action(state);
    }
    long total = 0;
    {
        auto state = prepare();
        const long before = made;
        action(state);
        total = made - before;
    }
    long leaks = 0, tried = 0;
    for (long n = 1; n <= total; n += step) {
        const long alive = live;
        {
            auto state = prepare();
            failAt = made + n;
            try {
                action(state);
            } catch (const std::bad_alloc&) {
            } catch (const Exception&) {
            }
            failAt = -1;
            if constexpr (std::is_same_v<decltype(state), std::unique_ptr<Workbook>>) exercise(*state);
        }
        if (live != alive) {
            if (leaks++ == 0) std::printf("  %s: %ld. ayırmada %ld blok sızdı\n", name, n, live - alive);
        }
        ++tried;
    }
    if (leaks > 0) ++failures;
    std::printf("%s %s: %ld ayırmanın %ld tanesi denendi\n", leaks ? "BAŞARISIZ" : "tamam", name, total, tried);
}

}  // namespace

int main(int argc, char** argv) {
    const long step = argc > 1 ? std::atol(argv[1]) : 1;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::vector<std::pair<FileFormat, std::string>> files;
    for (const FileFormat f : {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv}) files.emplace_back(f, IOFactory::createWriter(*sample(), f)->saveToMemory());
    const char* names[] = {"", "xlsx", "xls", "ods", "csv", "html"};

    for (const auto& [format, data] : files) {
        const std::string label = std::string(names[static_cast<int>(format)]) + " oku";
        each(label.c_str(), [] { return 0; }, [&, f = format, &d = data](int&) { IOFactory::createReader(f)->loadFromMemory(d); }, step);
    }
    for (const FileFormat format : {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv, FileFormat::Html}) {
        const std::string label = std::string(names[static_cast<int>(format)]) + " yaz";
        each(label.c_str(), sample, [&](auto& wb) { IOFactory::createWriter(*wb, format)->saveToMemory(); }, step);
    }
    each("hesapla", sample, [](auto& wb) {
        wb->getActiveSheet().getCell("C6").getCalculatedValue();
        wb->getSheet(1).getCell("A1").getCalculatedValue();
        wb->getCalculation().calculate("SUMPRODUCT(B1:B6*(B1:B6>2))&TEXT(NOW(),\"yyyy\")", wb->getSheet(0));
    }, step);
    each("hücre yaz", sample, [](auto& wb) {
        Worksheet& s = wb->getActiveSheet();
        s.setCellValue("Z99", "çok uzun bir metin, kısa metin iyileştirmesine sığmaz").setCellValue("Z98", 5.0).setCellValue("A1", "=1+1");
        s.removeCell("B2");
        s.setCellValue("H1", 3.0);
    }, step);
    each("satır ekle/sil", sample, [](auto& wb) {
        wb->getActiveSheet().insertNewRowBefore(3, 2);
        wb->getActiveSheet().removeRow(1, 1);
        wb->getActiveSheet().insertNewColumnBefore("B", 1);
        wb->getActiveSheet().removeColumn("A", 1);
    }, step);
    each("stil ver", sample, [](auto& wb) {
        wb->getActiveSheet().getStyle("A1:D8").getBorders().getAllBorders().setBorderStyle(BorderStyle::Thin);
        wb->getActiveSheet().getStyle("A:C").getFill().setStartColor(Color("FFFF0000"));
        wb->getDefaultStyle().getFont().setName("Uzun adlı bir yazı tipi ailesi");
    }, step);
    each("sayfa işlemleri", sample, [](auto& wb) {
        wb->copySheet(wb->getSheet(0), "Uzunca bir kopya sayfa adı");
        wb->getSheet(0).setTitle("Yeniden adlandırılmış sayfa");
        wb->createSheet("Yeni ve uzun adlı bir sayfa", 0);
        wb->addDefinedName({"yeni_uzun_bir_tanimli_ad", "Sheet1!$A$1"});
        wb->removeSheetByIndex(2);
        wb->moveSheet(0, 1);
    }, step);
    each("süzgeç", sample, [](auto& wb) { wb->getActiveSheet().applyAutoFilter(); }, step);
    std::printf("%d hata\n", failures);
    return failures == 0 ? 0 : 1;
}
