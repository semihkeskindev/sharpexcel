# SharpExcel C++ kütüphanesi

PHPExcel'in işini C++'ta yapan elektronik tablo kütüphanesi: Excel dosyası oluşturur, okur, biçimlendirir ve formüllerini hesaplar. C++17 ile sıfırdan yazıldı; PHPExcel'in kaynak kodu kullanılmadı ve hiçbir dış kütüphane gerekmez. Metot adları PHPExcel'e yakın tutuldu, böylece eski kod satır satır taşınabilir.

```cpp
#include <sharpexcel/sharpexcel.hpp>
using namespace sharpexcel;

int main() {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Satış");
    s.fromArray({{"Ürün", "Adet", "Fiyat", "Tutar"},
                 {"Çay", 120, 45.5, "=B2*C2"},
                 {"Fındık", 80, 310, "=B3*C3"},
                 {"Toplam", nullptr, nullptr, "=SUM(D2:D3)"}});
    s.getStyle("A1:D1").getFont().setBold().setColor("FFFFFF");
    s.getStyle("A1:D1").getFill().setSolid("1F4E78");
    s.getStyle("C2:D4").getNumberFormat().setFormatCode(NumberFormat::CurrencyTry);
    s.getColumnDimension("A").setAutoSize();
    IOFactory::save(wb, "satis.xlsx");

    double toplam = s.getCell("D4").getCalculatedValue().number();  // 30260
    return toplam > 0 ? 0 : 1;
}
```

Bu klasör, [deponun kökündeki](../../README.md) PHP paketinin motorudur; PHP olmadan, tek başına da kullanılabilir.

## Derleme

CMake 3.15+, C++17 derleyicisi ve 64 bit hedef yeterlidir (Linux'ta GCC 9, 13, 15 ve Clang 17, 18 ile denendi; MSVC ayarları hazır ama denenmedi).

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Projenize eklemek için depoyu alt klasöre alıp:

```cmake
add_subdirectory(sharpexcel/ext/lib)
target_link_libraries(uygulamam PRIVATE sharpexcel::sharpexcel)
```

Ya da `cmake --install build --prefix ...` ile kurup `find_package(sharpexcel)` kullanın. `examples/` klasöründe rapor oluşturma, dosya okuma, biçim dönüştürme ve hız ölçümü örnekleri var.

## Dosya biçimleri

| | xlsx | xls | ods | csv | html |
|---|:-:|:-:|:-:|:-:|:-:|
| Okuma / yazma | ✓ / ✓ | ✓ / ✓ | ✓ / ✓ | ✓ / ✓ | – / ✓ |
| Değer, formül, dizi formülü | ✓ | ✓ | ✓ | yalnızca değer | yalnızca değer |
| Yazı tipi, dolgu, kenarlık, sayı biçimi, hizalama | ✓ | ✓ | ✓ | – | ✓ |
| Birleştirme, satır/sütun boyutu, gizleme | ✓ | ✓ | ✓ | – | ✓ |
| Zengin metin, yorum, bağlantı, resim | ✓ | ✓ | ✓ | – | ✓ |
| Dondurma, süzgeç aralığı, tanımlı ad, belge özellikleri | ✓ | ✓ | ✓ | – | – |
| Veri doğrulama, koşullu biçim | ✓ | ✓ ¹ | – | – | – |
| Sayfa koruması, yazdırma ayarları, gruplama | ✓ | ✓ | – ² | – | – |
| Grafik (20 tür, sütun + çizgi gibi karma olanlar dahil), veri çubuğu, renk ölçeği, simge | ✓ | – | – | – | – |

¹ Aralık başına en çok 3 kural (biçimin sınırı).  ² Yalnızca yazdırma alanı.

xls en çok 65.536 satır ve 256 sütun alır; aşılırsa `WriterException` fırlatılır, veri sessizce kesilmez.

## PHPExcel'den geçiş

| PHPExcel | SharpExcel |
|---|---|
| `new PHPExcel()` | `Workbook wb;` |
| `PHPExcel_IOFactory::load('a.xls')` | `IOFactory::load("a.xls")` |
| `PHPExcel_IOFactory::createWriter($x, 'Excel2007')->save('a.xlsx')` | `IOFactory::createWriter(wb, "Excel2007")->save("a.xlsx")` ya da `IOFactory::save(wb, "a.xlsx")` |
| `$s->setCellValueByColumnAndRow(0, 1, $v)` | `s.setCellValue(1, 1, v)` |
| `$s->setCellValueExplicit('A1', $v, PHPExcel_Cell_DataType::TYPE_STRING)` | `s.setCellValueExplicit("A1", v, DataType::String)` |
| `$s->getStyle('A1')->applyFromArray([...])` | `s.getStyle("A1").modify([](Style& st) { st.font.bold = true; })` |
| `$s->getCell('A1')->getHyperlink()->setUrl($u)` | `s.setHyperlink("A1", {u})` |
| `$s->getComment('A1')->getText()->createTextRun($t)` | `s.getComment("A1") = Comment(t, "Yazar")` |
| `PHPExcel_Worksheet_Drawing` | `s.addDrawing(Drawing::fromFile("logo.png")).setCoordinates("A1").setHeight(50)` |
| `PHPExcel_Shared_Date::PHPToExcel(...)` | `Date::toSerial(2026, 12, 23)`, `Date::fromTimestamp(t)` |
| `new PHPExcel_Cell_AdvancedValueBinder()` | `wb.setValueBinder(std::make_shared<AdvancedValueBinder>("tr"))` |

`setCellValue`, `getCell`, `getCalculatedValue`, `getFormattedValue`, `getStyle()->getFont()->setBold()`, `mergeCells`, `freezePane`, `getColumnDimension`, `insertNewRowBefore`, `setAutoFilter`, `getPageSetup`, `setReadDataOnly`, `setReadFilter` gibi çağrılar aynı adla durur; `->` yerine `.` yazmak çoğu zaman yeter.

Davranış farkları:

- **Sütun numarası 1'den başlar** (PHPExcel 1.8'de 0'dan).
- **Metin metin kalır.** `setCellValue("A1", "12")` sayı değil metin yazar. `"1.250,50"`, `"%18"`, `"23.12.2026"` gibi girdilerin çevrilmesini istiyorsanız `AdvancedValueBinder` kullanın.
- `mergeCells`, Excel gibi, sol üst dışındaki hücrelerin değerini siler.
- `#DIV/0!` gibi Excel hataları değer olarak döner; sözdizimi hatası ve döngüsel başvuru `CalculationException` fırlatır.

## Sık gereken işler

Dosya okuma. Tür içerikten anlaşılır, uzantı yanlış olsa da olur:

```cpp
auto wb = IOFactory::load("girdi.xls");
for (const auto& row : wb->getActiveSheet().rows()) {
    for (const Cell& cell : row) {
        std::cout << cell.getCoordinate() << " = " << cell.getFormattedValue() << "\n";
    }
}
```

Büyük dosyanın yalnızca gereken bölümünü okuma:

```cpp
XlsxReader reader;
reader.setReadDataOnly().setLoadSheetsOnly({"Veri"});
reader.setReadFilter([](std::uint32_t column, std::uint32_t row, const std::string&) { return column <= 5 && row <= 1000; });
auto wb = reader.load("buyuk.xlsx");
```

Türkçe formül, Türkçe görünüm ve Türkçe Excel'in çift tıklamayla açtığı CSV:

```cpp
s.setCellValue("B10", Calculation::fromTurkish("=EĞER(TOPLA(B1:B9)>0;TOPLA(B1:B9)*1,2;0)"));
wb.setLocale("tr");  // getFormattedValue ve HTML: 1.234,50 / 23 Aralık / DOĞRU
CsvWriter(wb).setTurkishExcel().save("rapor.csv");
```

Kendi fonksiyonunuz:

```cpp
wb.getCalculation().registerFunction("KDVLI", 2, 2, [](const std::vector<CellArray>& a) -> CellValue {
    return a[0].at(0, 0).toNumber() * (1 + a[1].at(0, 0).toNumber());
});
s.setCellValue("C1", "=KDVLI(A1,0.2)");
```

Web'den indirme ya da veritabanı alanı için diske hiç yazmadan:

```cpp
std::string bytes = XlsxWriter(wb).saveToMemory();
auto kopya = XlsxReader().loadFromMemory(bytes);
```

Güvenilmeyen dosya ya da formül işlerken:

```cpp
XlsxReader reader;
reader.setMaxExpandedSize(100u << 20);  // zip bombası: açılmış boyut 100 MB'ı aşarsa ReaderException
auto wb = reader.load("yuklenen.xlsx");
CsvWriter(*wb).setEscapeFormulas().save("rapor.csv");  // "=..." ile başlayan metin Excel'de çalışmasın
```

`setInterruptHandler()` ile verdiğiniz işlev uzun hesap ve okuma sırasında düzenli çağrılır; istisna fırlatarak işi kesebilirsiniz. Bellek yetmezse `std::bad_alloc` gelir; o kitabı bırakın, yarım kalmış olabilir.

## Formüller

456 Excel fonksiyonu desteklenir: matematik, istatistik, dağılımlar, metin, tarih, arama (`XLOOKUP` dahil), finans, mühendislik, veritabanı. Tam liste: `Calculation::getFunctionNames()`.

Desteklenmeyenler: `FILTER`, `SORT`, `UNIQUE`, `LET`, `LAMBDA` ve benzeri dinamik dizi fonksiyonları, `ODDF*`/`ODDL*`, küp ve web fonksiyonları, başka dosyalara başvurular. Böyle bir formül xlsx dosyasında korunur ve son kayıtlı sonucu kullanılır; yalnızca yeniden hesaplanamaz.

`Tablo1[Tutar]` biçimindeki başvurular dosya okunurken normal aralığa çevrilir (`Veri!$D$2:$D$20`) ve hesaplanır.

`TEXT(A1;"gg.aa.yyyy")` gibi Türkçe biçim kodları çevrilmez; `"dd.mm.yyyy"` yazın.

## Bilinmesi gereken sınırlar

- **Bir dosyayı açıp kaydetmek, tanınmayan parçaları düşürür:** pivot tablo, makro (VBA), şekil ve metin kutusu, dilimleyici, Excel tablosunun kendisi (hücreleri ve formülleri kalır, çizgili görünümü gider). `.xlsm` olarak kaydetmek bu yüzden hata verir.
- 3B grafikler düz okunur. Kabarcık ve yüzey grafikleri atlanır.
- Şifreyle açılan dosyalar okunamaz; anlaşılır bir hata verilir. Sayfa koruması şifresi düzenlemeyi engeller, içeriği şifrelemez.
- PHPExcel'deki PDF yazıcısı ile HTML, SYLK, Gnumeric ve Excel 2003 XML okuyucuları yok (HTML, 2003 XML ve PDF, deponun kökündeki PHP paketinde var).
- Excel 4.0 ve öncesi okunamaz; Excel 5/95 dosyalarının yalnızca değerleri okunur.
- Otomatik sütun genişliği yazı tipi ölçülerinden tahmindir, Excel'inkinden birkaç piksel sapabilir.
- `Workbook` iş parçacıkları arasında kilitsiz paylaşılamaz; ayrı `Workbook` nesneleri aynı anda kullanılabilir.

## Hız

Her satırda 8 değer ve 2 formül olan xlsx dosyası; 2,1 GHz Xeon sanal makine, GCC 13, tek iş parçacığı. Karşılaştırma PHPExcel'in devamı olan PhpSpreadsheet 5.13 (PHP 8.3) iledir, çünkü PHPExcel güncel PHP'de çalışmaz.

| | Hücre | Doldurma | Hesaplama + yazma | Okuma | En çok bellek |
|---|--:|--:|--:|--:|--:|
| SharpExcel | 200 bin | 0,04 sn | 0,35 sn | 0,11 sn | 44 MB |
| PhpSpreadsheet | 200 bin | 2,5 sn | 5,8 sn | 3,2 sn | 171 MB |
| SharpExcel | 1 milyon | 0,18 sn | 1,8 sn | 0,55 sn | 193 MB |
| SharpExcel | 10 milyon | 2,1 sn | 20 sn | 5,2 sn | 1,8 GB |

Kendi makinenizde ölçmek için: `build/examples/hiz_olc 100000`

## Doğrulama

- 119 test (GCC ve Clang ile; ayrıca AddressSanitizer ve UBSan altında) `ctest` ile çalışır.
- 6.672 satırlık işlev verisi (PhpSpreadsheet projesinin Excel ile karşılaştırılmış testleri) hesaplanıp farklar tek tek incelendi.
- Açık kaynak projelerden alınan 268 gerçek xlsx, xls ve ods dosyasındaki 60.553 formül yeniden hesaplandı. Kayıtlı sonuçtan ayrılan 23 formülün 9'u `TODAY`/`NOW`, kalanı başka programların mantıksal değeri sayı olarak yazdığı ya da farklı hata kodu kaydettiği hücreler.
- Aynı dosyalar yeniden yazılıp openpyxl ve xlrd ile özgünleriyle karşılaştırıldı: 3,3 milyon hücrede değer kaybı yok.
- Üretilen xlsx parçaları ISO/IEC 29500 şemasıyla denetlendi; çıktılar LibreOffice, openpyxl, xlrd ve PhpSpreadsheet ile açıldı.
- 456 işlevin her biri yüzü aşkın çeşit değerle denendi (40 milyon hesap, 1,7 milyonu sanitizer altında); 800 bin rastgele bağımlılık tablosu yalın bir hesaplayıcıyla karşılaştırıldı.
- Bozulmuş dosya, formül ve biçim kodları libFuzzer ile 2 saatten uzun sınandı; son halinde bulgu yok.

**Denenmeyenler:** Microsoft Excel'in kendisi, Windows/MSVC ve macOS. İlk kullanımda çıktıyı kendi Excel sürümünüzde bir kez açıp kontrol edin.
