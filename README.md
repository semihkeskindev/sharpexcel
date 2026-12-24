# SharpExcel

PHPExcel'in yerine geçen Composer paketi. Sınıf ve yöntem adları aynıdır (`new PHPExcel()`, `PHPExcel_IOFactory::load()`...); dosya okuma, yazma ve formül hesabını ise C++ ile yazılmış `sharpexcel` eklentisi yapar. xlsx, xls, ods ve csv okur, yazar; PHP 7.4 – 8.6 ile çalışır.

*SharpExcel is a drop-in replacement for the abandoned PHPExcel library: the same PHP class names on top of a spreadsheet engine written in C++ as a PHP extension. The documentation is in Turkish.*

```php
$kitap = new PHPExcel();
$sayfa = $kitap->getActiveSheet();
$sayfa->fromArray([['Ürün', 'Adet', 'Fiyat', 'Tutar'], ['Çay', 120, 45.5, '=B2*C2']]);
$sayfa->getStyle('A1:D1')->getFont()->setBold(true);
PHPExcel_IOFactory::createWriter($kitap, 'Excel2007')->save('satis.xlsx');
```

## Kurulum

İki parça var: Composer paketi (PHP) ve eklenti (`sharpexcel.so`). İkisi de gerekir.

**1. Paketi projeye ekleyin.** Paket henüz Packagist'te değil; Composer'a depoyu bir kez tanıtın:

```sh
composer config repositories.sharpexcel vcs https://github.com/semihkeskindev/sharpexcel
composer remove phpoffice/phpexcel      # kuruluysa
composer require semihkeskindev/sharpexcel:dev-main
```

`phpoffice/phpexcel` isteyen başka paketleriniz varsa onlar da bu paketle çalışır (`replace`).

**2. Eklentiyi derleyip açın.** Derleyici ve PHP geliştirme dosyaları gerekir (Debian/Ubuntu: `sudo apt install g++ make autoconf php-dev`):

```sh
sudo vendor/bin/sharpexcel-kur --etkinlestir
```

İnternetten bir şey indirmez; paketin içindeki kaynağı derler, dener, PHP'nin eklenti klasörüne koyar ve ini dosyasını yazar. Yetkisiz de çalışır: `vendor/bin/sharpexcel-kur` derler ve kurmak için gereken komutu yazar. Başka bir PHP sürümü için `--php-config=/usr/bin/php-config8.4`, az bellekli sunucuda `--is=1`.

**3. Kontrol edin** ve PHP-FPM ya da Apache'yi yeniden başlatın:

```sh
php -m | grep sharpexcel
composer require ext-sharpexcel     # isteğe bağlı: eklentisi olmayan sunucuda "composer install" en başta durur
```

<details><summary>Diğer kurulum yolları</summary>

Elle:

```sh
cp -r vendor/semihkeskindev/sharpexcel/ext /tmp/sharpexcel-ext && cd /tmp/sharpexcel-ext
phpize && ./configure && make -j2 && make test && sudo make install
echo "extension=sharpexcel" | sudo tee /etc/php/8.3/mods-available/sharpexcel.ini && sudo phpenmod sharpexcel
```

Docker (resmî `php` imajı; Alpine türevlerinde önce `RUN apk add --no-cache libstdc++`):

```dockerfile
COPY vendor/semihkeskindev/sharpexcel/ext /usr/src/php/ext/sharpexcel
RUN docker-php-ext-install sharpexcel
```

[PIE](https://github.com/php/pie):

```sh
pie repository:add path vendor/semihkeskindev/sharpexcel/ext
pie install semihkeskindev/ext-sharpexcel
```

Derlenmiş `sharpexcel.so` aynı işletim sistemi, işlemci ve PHP sürümüne sahip başka sunuculara kopyalanabilir.
</details>

**Paylaşımlı barındırmada kullanılamaz:** eklenti kurma yetkisi olan bir sunucu (VPS, Docker, kendi makineniz) gerekir. 64 bit PHP ister. Windows desteklenmez, WSL kullanın.

## Eski projeyi taşıma

- Composer kullanıyorsanız çoğu kod değişmeden çalışır; ayrılan yerler aşağıda.
- `require_once '.../PHPExcel/Classes/PHPExcel.php'` satırlarını silin; Composer kullanmıyorsanız yerine `require '.../sharpexcel/src/autoload.php'` yazın.
- `PHPExcel_Settings::setCacheStorageMethod()` gibi bellek ayarları kabul edilir ama etkisizdir; hücreler zaten PHP belleğinde değil, C++ tarafında tutulur.

### Uyumluluk nasıl ölçüldü?

- PHPExcel 1.8.2'nin kendi birim testleri aynı ortamda iki kitaplıkla da çalıştırıldı: 3.829 testin PHPExcel'de 214'ü, bu pakette 192'si başarısız. Yalnız bizde başarısız olan 60 testin çoğu, PHPExcel'in Excel'den ayrıldığı değerler.
- 250 gerçek dosya iki kitaplıkla okunup 19.091 hücresi, biçimleri ve ayarları karşılaştırıldı. Bu paket hepsini, PHPExcel 244'ünü açtı; xls ve xlsx'te kalan farklar PHPExcel'in okuyamadığı ya da bozduğu yerler.
- PHPExcel'in örnek betikleri çalıştırılıp çıktıları asıllarıyla karşılaştırıldı.

### Bilerek farklı olanlar

- **Formül başvuruları doğru kayar.** Satır/sütun ekleyip silince diğer sayfalardaki formüller, `$` işaretli başvurular ve koşullu biçimler de güncellenir; silinen hücreye başvuru `#REF!` olur. PHPExcel bunları olduğu gibi bırakıyordu.
- **`"=..."` ile başlayan CSV ve HTML hücresi metindir**, formül olmaz.
- **Bakmak değiştirmez.** `getCell('Z99')` hücre oluşturmaz, `getStyle()` etkin sayfayı değiştirmez.
- Döngüsel formül istisna verir; yinelemeli hesap yoktur.
- Tahvil, tarih ve benzeri işlevlerde PHPExcel ile Excel'in ayrıldığı yerde Excel'in sonucu verilir. `MAXIF`/`MINIF` yoktur (Excel'de de yok; `MAXIFS` kullanın).
- 3B grafikler düz yazılır, kabarcık ve yüzey grafikleri desteklenmez.
- SYLK ve Gnumeric okunamaz, `setLocale()` yalnızca `tr` ve `en` alır.
- Kitap nesneleri `serialize()` edilemez; dosya olarak saklayın (`$kitap->toString('Excel2007')`).
- Bazı ayarlar saklanır ama dosyaya yazılmaz: üst/alt bilgi resmi, çizim gölgesi, makro ve şerit, grafik ekseni süsleri.
- PDF için PHPExcel'deki gibi ayrı bir kitaplık gerekir: `composer require mpdf/mpdf`. TCPDF 6–7 ve Dompdf 3 de çalışır (`PHPExcel_Settings::setPdfRenderer`); TCPDF 7'nin yazı tiplerini kendi belgesindeki komutla üretin.

### Eklenenler

```php
$bayt = $kitap->toString('Excel2007');             // diske yazmadan
$kitap = PHPExcel_IOFactory::loadString($bayt);    // veritabanından, istekten
$okuyucu->setMaxExpandedSize(50 << 20);            // zip bombasına karşı açılmış boyut sınırı
$csv->setEscapeFormulas(true);                     // CSV'yi Excel'de açacak kişiyi formül enjeksiyonundan korur
PHPExcel_Calculation::getInstance($kitap)->registerFunction('KDV', function ($tutar, $oran = 0.2) { return $tutar * $oran; });
$native = $kitap->getNativeWorkbook();             // eklentinin kendi, daha yalın arayüzü (ext/sharpexcel.stub.php)
```

XLOOKUP, IFS, TEXTJOIN gibi PHPExcel'de olmayan işlevlerle birlikte 456 Excel işlevi hesaplanır. `.ods` de yazılır (`createWriter($kitap, 'OpenDocument')`).

## Hız

Aynı PHP kodu, bir milyon hücre (100 bin satır; her satırda 8 değer, 2 formül), PHP 7.4, 2,1 GHz Xeon sanal makine:

| | PHPExcel 1.8.2 | Bu paket |
|---|--:|--:|
| Hücreleri doldurma | 2,9 sn | 0,5 sn |
| Hesaplama ve xlsx yazma | 7,0 sn | 1,9 sn |
| xlsx okuma | 5,4 sn | 0,5 sn |
| `toArray()` | 8,8 sn | 0,7 sn |
| En çok bellek | 1,7 GB | 275 MB |

Hücreleri tek tek gezen kodda PHP'nin kendi yükü ağır basar; `fromArray()` ve `toArray()` en hızlı yoldur.

## Güvenlik

PHPExcel 1.8.2'nin yayımlanmış 20 güvenlik açığının (XXE, SSRF, XSS) hepsi için test vardır. Neyin, nasıl denendiği ve uygulamanıza düşen işler [GUVENLIK.md](GUVENLIK.md) dosyasında.

## Testler

```sh
php tests/calistir.php           # paket: uyumluluk ve güvenlik
cd ext && phpize && ./configure && make && make test   # eklenti
```

x86-64 üzerinde Ubuntu 24.04 (PHP 7.4 – 8.6) ve Alpine 3.25 (PHP 8.5) ile denendi. Denenmeyenler: ARM işlemciler, macOS, resmî Docker imajı ve çıktının Microsoft Excel'in kendisinde açılması (openpyxl, xlrd ve ISO şemasıyla denetlendi). İlk kullanımda bir çıktıyı kendi Excel'inizde açıp bakın.

## Depo düzeni

| Klasör | İçerik |
|---|---|
| `src/`, `bin/`, `tests/` | Composer paketi: PHPExcel sınıfları, kurulum betiği, uyumluluk ve güvenlik testleri |
| `ext/` | PHP eklentisi |
| `ext/lib/` | Motor: PHP'siz de kullanılabilen C++17 kütüphanesi ([belgesi](ext/lib/README.md)) |

## Lisans

[MIT](LICENSE). PHPExcel'in kaynak kodu kopyalanmadı; sınıf ve yöntem adları, sabitler ve hata metinleri uyumluluk için aynıdır. Bu proje PHPOffice ya da Microsoft ile bağlantılı değildir.
