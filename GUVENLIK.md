# Güvenlik

Neyin denendiği, ne bulunduğu ve uygulamanıza ne kaldığı. Bu testler geliştirme sırasında yapıldı; paket bağımsız bir denetimden geçmedi.

Varsayım: Excel dosyaları, hücre metinleri, formüller ve dosya yolları saldırgandan gelebilir. Kendi PHP kodunuz ve `registerFunction()` ile verdiğiniz işlevler güvenilirdir.

## Saldırı türüne göre davranış

| Saldırı | Pakette |
|---|---|
| Zip bombası | Dosya açıldığında 2 GB'ı aşarsa okunmaz. `setMaxExpandedSize()` ile düşürün. |
| Bellek tüketme | PHP'nin `memory_limit` sınırı eklentinin C++ tarafında ayırdığı belleğe de uygulanır; aşan işlem yakalanabilir bir istisna verir. |
| Uzun süren formül ya da dosya | `max_execution_time` hesabı ve okumayı da keser. Metin 32.767 karakter, dizi 16 milyon öğe, iç içe parantez 200 ile sınırlıdır. Komut satırında bu ayar varsayılan olarak 0'dır (sınırsız). |
| XXE, varlık bombası | xlsx ve ods motorun kendi XML okuyucusuyla okunur: belge türü tanımını (DOCTYPE) atlar, varlık tanımaz. 2003 XML dosyasında DOCTYPE varsa dosya reddedilir. |
| SSRF, dosya sızdırma | Dosyadaki bağlı resim, dış çalışma kitabı ve `WEBSERVICE`/`IMAGE` formülleri hiçbir yere istek göndermez, sunucudaki dosyayı okumaz. |
| `phar://`, `http://`, `php://filter` yolları | `load()`, `save()` ve `setPath()` yalnızca yerel dosya ile `php://output`, `input`, `memory`, `temp`, `stdin`, `stdout` kabul eder. Başkasına `PHPExcel_Settings::allowStreamWrapper()` ile siz izin verirsiniz. |
| HTML çıktısında XSS | Hücre, sayfa adı, not, yazı tipi, biçim kodu, belge özelliği ve üst/alt bilgi kaçışlanır; köprüde yalnızca `http`, `https`, `mailto`, `ftp`, `tel` ve sayfa içi adres kalır. |
| CSV/HTML'den formül sokma | Okurken `=` ile başlayan hücre metin kalır. Yazarken korunma isteğe bağlıdır: `setEscapeFormulas(true)`. |
| Nesne enjeksiyonu | Kitap, sayfa ve hücre `unserialize()` ile oluşturulamaz; pakette yıkıcısı (`__destruct`) olan sınıf yoktur. |
| Bozuk dosyayla çökertme | Aşağıdaki rastgele bozma testleri. |

## Neler yapıldı

Aksi yazılmadıkça testler, bellek hatalarını ve tanımsız davranışı yakalayan denetleyicilerle (AddressSanitizer, UBSan, LeakSanitizer) derlenmiş sürümlerde çalıştırıldı. Son halinde hiçbiri bulgu vermiyor.

- **Bozulmuş dosyalar:** libFuzzer ile toplam 2 saati aşan koşu; xlsx ve ods parçaları, xls kayıtları, csv, zip, sayı biçimleri ve formüller bozularak okundu, hesaplandı ve yeniden yazıldı.
- **Formül işlevleri:** 456 işlevin her biri yüzü aşkın çeşit değerle ve 199 kat iç içe denendi: 40 milyon hesap, 1,7 milyonu denetleyici altında. Aynı işlevler on binlerce satırlık aralıklarla da çalıştırıldı.
- **Bağımlılıklar:** döngü, bozuk hücre ve `INDIRECT` içeren 800 bin rastgele tablo, saklama yapmayan yalın bir hesaplayıcıyla karşılaştırıldı.
- **Eklentinin arayüzü:** bütün yöntemler rastgele ve bozuk değerlerle, geri çağrılardan ve kendini içeren dizilerden de geçerek 840 bin kez çağrıldı (PHP 8.4 ve çok iş parçacıklı 8.6).
- **Bellek tükenmesi:** eklentide 159 ayrı bellek sınırı, kütüphanede her bellek ayırma noktası tek tek başarısız edildi; her seferinde yakalanabilir hata geldi, sızıntı olmadı.
- **PHP-FPM:** tek işçiye 450 karışık istek (ölümcül hata, süre aşımı, `exit`, bozuk dosya); işçi ayakta kaldı, istekler arasında durum ve bellek taşınmadı.
- **Gerçek dosyalar:** açık kaynak projelerden 268 xlsx, xls ve ods dosyası açılıp 60.553 formülü yeniden hesaplandı.
- **Bilinen saldırılar:** `tests/guvenlik_test.php` (18 test) ve `ext/tests` (16 test), PHP 7.4 – 8.6'da.
- **Statik çözümleme:** cppcheck ve clang-tidy.

Derlenen `sharpexcel.so` sertleştirilmiştir (tam RELRO, yığın koruması, çalıştırılamaz yığın, `_FORTIFY_SOURCE`). Standart kitaplığın sınır denetimleri de açıktır: gözden kaçmış bir taşma belleği okumak yerine isteği durdurur.

## PHPExcel'in yayımlanmış açıkları

`composer audit`, PHPExcel 1.8.2 için 20 kayıt gösterir ve paket artık bakım görmez. Buradaki karşılıkları `tests/guvenlik_test.php` içinde denenir:

| Kayıtlar | Konu |
|---|---|
| CVE-2019-12331, 2024-45048, 2024-45293, 2024-47873, 2024-48917 | Farklı kodlamalarla XXE |
| CVE-2024-45290, 2024-45291 | Dosyadaki resim yoluyla SSRF ve dosya okuma |
| CVE-2020-7776, 2024-45046, 2024-45292, 2024-56410, 2024-56411, 2024-56412, 2025-22131, 2025-23210 | HTML çıktısında XSS (not, stil, köprü, belge özelliği, sayfa adı) |
| CVE-2024-45060, 2024-56365, 2024-56366, 2024-56408, 2024-56409 | Web'den erişilebilen örnek dosyalar; bu pakette yoktur, test betikleri yalnızca komut satırından çalışır |

`replace` satırı yüzünden `composer audit` bu paket için PHPExcel'in kayıtlarını göstermez. PHP'nin ve PDF kitaplıklarının güncellemelerini siz izlersiniz.

## Testlerin bulduğu ve düzeltilenler

Geliştirme sırasında testler şunları ortaya çıkardı. Hepsi ilk yayımlanan sürümden önce düzeltildi ve kalıcı teste bağlandı.

- **Dizi dışını okuyan formül:** `=TOPLAMA(14;1;A1:A5)` (`AGGREGATE`) gibi dördüncü değeri eksik bir çağrı, ayrılan belleğin dışını okuyordu. İşlevlerin aldığı bütün değerler artık sınır denetiminden geçer.
- **Süreci çökerten formüller:** 20 bin terimli `=1+1+...`, birbirini çağıran 100 `INDIRECT` hücresi ya da küçük yığınlı iş parçacığında iç içe adlar yığın taşırıyordu.
- **Belleği tüketen dosyalar:** her hücresi öncekini ikiye katlayan `=A1&A1` zinciri, paylaşılan formül ve metinlerin hücre başına kopyalanması, aynı zip parçasının defalarca açılması, `max="16384"` sütun tanımının yinelenmesi.
- **İşlemciyi kilitleyen girdiler:** tek hücrelik formülle bitmeyen döngüye giren işlevler (`ACCRINTM`, `PRICEMAT`, `CUMIPMT`, `VDB`, `LCM`, `BINOM.INV`...), ilk hücresi bozuk uzun sütunlar (8.000 satır 22 saniye), karesel büyüyen joker arama, birleştirme, ad ve not listeleri, hash çakıştırma.
- **HTML ve XML'e sızma:** resim uzantısı, yazı tipi adı ve dil özniteliğinden HTML enjeksiyonu; temadaki DOCTYPE'ın yeni dosyaya aynen yazılması.

Aynı testler güvenlik dışında hatalar da buldu; onlar da düzeltildi:

- `=DÜŞEYARA(x;A:B;2;)` ve `=KAÇINCI(x;A:A;)` gibi son argümanı boş bırakılan aramalar tam eşleşme yerine yaklaşık arama yapıyor, **yanlış satırı döndürebiliyordu**.
- 1904 takvimli (eski Mac) dosyalarda `İŞGÜNÜ`, `HAFTASAY`, `SERİAY` gibi tarih işlevleri yanlış günü veriyordu.
- 17 milyar hücrelik `toArray()` isteği PHP sürecini öldürüyordu; artık yakalanabilir bir istisna verir.
- Büyük dosya açan PHP-FPM işçisi, istek bittikten sonra yüzlerce MB belleği bırakmıyordu.

## Uygulamanıza düşenler

- Yüklenen dosyanın boyutunu sınırlayın, `memory_limit` ve `max_execution_time` değerlerini kapatmayın. Kullanıcı dosyası okuyan sayfada `setMaxExpandedSize(100 << 20)` iyi bir başlangıçtır.
- Kullanıcıdan gelen dosya adını doğrudan `load()` ya da `save()` yoluna koymayın; paket sarmalayıcıları engeller ama `../../baska.xlsx` geçerli bir yerel yoldur.
- Başkalarının verisini CSV olarak indirtiyorsanız `setEscapeFormulas(true)` kullanın.
- `SharpExcel\MemoryException` ya da `PHPExcel_Exception` yakalandıktan sonra yarım kalan kitabı kullanmayın, yeniden açın.
- Sayfa parolası düzenlemeyi zorlaştırır, içeriği gizlemez.
- `vendor/` klasörünü web'e açmayın.
