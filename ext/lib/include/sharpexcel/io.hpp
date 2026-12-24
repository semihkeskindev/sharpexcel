// Dosya okuma ve yazma: xlsx, xls, ods, csv ve html (yalnızca yazma).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/workbook.hpp"

namespace sharpexcel {

enum class FileFormat : std::uint8_t { Unknown, Xlsx, Xls, Ods, Csv, Html };

// --- Okuyucular ----------------------------------------------------------------------

class Reader {
public:
    virtual ~Reader() = default;

    /// Yalnızca değerleri ve formülleri okur; stil, resim, grafik ve yorumları atlar.
    Reader& setReadDataOnly(bool on = true) { readDataOnly_ = on; return *this; }
    /// Yalnızca adı verilen sayfaları okur.
    Reader& setLoadSheetsOnly(std::vector<std::string> names) { onlySheets_ = std::move(names); return *this; }
    /// Büyük dosyanın bir bölümünü okumak için: false dönen hücreler atlanır.
    using CellFilter = std::function<bool(std::uint32_t column, std::uint32_t row, const std::string& sheet)>;
    Reader& setReadFilter(CellFilter filter) { filter_ = std::move(filter); return *this; }

    /// Dosyanın bellekte açılabileceği en büyük boy (varsayılan 2 GB). Sıkıştırılmış içerik,
    /// paylaşılan formüller ve yinelenen hücreler buna sayılır; aşılırsa LimitException fırlatılır.
    /// Dışarıdan yüklenen dosyalarda sunucunun belleğine göre küçültün.
    Reader& setMaxExpandedSize(std::uint64_t bytes) { maxExpandedSize_ = bytes; return *this; }

    std::unique_ptr<Workbook> load(const std::filesystem::path& path);
    virtual std::unique_ptr<Workbook> loadFromMemory(std::string_view data) = 0;
    /// Hücreleri okumadan sayfa adlarını döndürür.
    std::vector<std::string> listWorksheetNames(const std::filesystem::path& path);
    virtual std::vector<std::string> listWorksheetNamesFromMemory(std::string_view data) = 0;

protected:
    bool wantsSheet(const std::string& name) const;
    bool wantsCell(std::uint32_t column, std::uint32_t row, const std::string& sheet) const {
        return !filter_ || filter_(column, row, sheet);
    }
    bool readDataOnly_ = false;
    std::uint64_t maxExpandedSize_ = std::uint64_t{2} << 30;
    std::vector<std::string> onlySheets_;
    CellFilter filter_;
};

class XlsxReader : public Reader {
public:
    std::unique_ptr<Workbook> loadFromMemory(std::string_view data) override;
    std::vector<std::string> listWorksheetNamesFromMemory(std::string_view data) override;
};

/// Excel 97-2003 (BIFF8). Excel 5/95 dosyalarını da değerleriyle açar.
class XlsReader : public Reader {
public:
    std::unique_ptr<Workbook> loadFromMemory(std::string_view data) override;
    std::vector<std::string> listWorksheetNamesFromMemory(std::string_view data) override;
};

class OdsReader : public Reader {
public:
    std::unique_ptr<Workbook> loadFromMemory(std::string_view data) override;
    std::vector<std::string> listWorksheetNamesFromMemory(std::string_view data) override;
};

class CsvReader : public Reader {
public:
    /// '\0': içerikten bulunur (virgül, noktalı virgül, sekme ya da dikey çizgi).
    CsvReader& setDelimiter(char c) { delimiter_ = c; return *this; }
    CsvReader& setEnclosure(char c) { enclosure_ = c; return *this; }
    /// "UTF-8", "UTF-16", "windows-1254", "ISO-8859-9", "windows-1252"... Boşsa BOM'a ve
    /// içeriğe bakılır; UTF-8 değilse Türkçe Windows kodlaması (1254) varsayılır.
    CsvReader& setInputEncoding(std::string name) { encoding_ = std::move(name); return *this; }
    /// Sayı ve tarihleri hangi dile göre yorumlayacağı: "tr" → 1.250,50. Boşsa düz sayı.
    CsvReader& setLocale(std::string language) { language_ = std::move(language); return *this; }
    /// false: her alan metin olarak okunur.
    CsvReader& setConvertValues(bool on) { convert_ = on; return *this; }

    std::unique_ptr<Workbook> loadFromMemory(std::string_view data) override;
    std::vector<std::string> listWorksheetNamesFromMemory(std::string_view data) override;

private:
    char delimiter_ = '\0';
    char enclosure_ = '"';
    std::string encoding_;
    std::string language_;
    bool convert_ = true;
};

// --- Yazıcılar -----------------------------------------------------------------------------

class Writer {
public:
    explicit Writer(Workbook& workbook) : workbook_(workbook) {}
    virtual ~Writer() = default;

    /// Formül sonuçları dosyaya yazılsın mı? Kapalıysa Excel açılışta hesaplar.
    Writer& setPreCalculateFormulas(bool on) { precalculate_ = on; return *this; }

    void save(const std::filesystem::path& path);
    void save(std::ostream& out);
    virtual std::string saveToMemory() = 0;

protected:
    /// Formül sonucunu verir; hesaplanamıyorsa hücrenin eski sonucuna düşer.
    CellValue resultOf(const Cell& cell) const;
    Workbook& workbook_;
    bool precalculate_ = true;
};

class XlsxWriter : public Writer {
public:
    using Writer::Writer;
    std::string saveToMemory() override;
};

/// Excel 97-2003: en çok 65.536 satır ve 256 sütun. Grafikler yazılmaz.
class XlsWriter : public Writer {
public:
    using Writer::Writer;
    std::string saveToMemory() override;
};

class OdsWriter : public Writer {
public:
    using Writer::Writer;
    std::string saveToMemory() override;
};

/// Tek sayfayı yazar (varsayılan: etkin sayfa).
class CsvWriter : public Writer {
public:
    using Writer::Writer;
    CsvWriter& setDelimiter(char c) { delimiter_ = c; return *this; }
    CsvWriter& setEnclosure(char c) { enclosure_ = c; return *this; }
    /// true: gerekmese de her alan (boşlar dahil) tırnak içine alınır.
    CsvWriter& setEncloseAll(bool on = true) { encloseAll_ = on; return *this; }
    /// Dosyanın başına Excel'in ayracı okuduğu "sep=;" satırını koyar.
    CsvWriter& setSeparatorLine(bool on = true) { separatorLine_ = on; return *this; }
    CsvWriter& setLineEnding(std::string s) { lineEnding_ = std::move(s); return *this; }
    CsvWriter& setSheetIndex(int index) { sheetIndex_ = index; return *this; }
    /// Excel'in Türkçe karakterleri doğru açması için UTF-8 BOM ekler.
    CsvWriter& setUseBom(bool on = true) { bom_ = on; return *this; }
    /// Türkçe Excel'in çift tıklamayla doğru açtığı düzen: noktalı virgül, ondalık virgül,
    /// DOĞRU/YANLIŞ ve BOM.
    CsvWriter& setTurkishExcel();
    CsvWriter& setDecimalSeparator(char c) { decimal_ = c; return *this; }
    /// false: sayıları biçimsiz (1234.5), true: ekranda göründüğü gibi ("1.234,50 ₺") yazar.
    CsvWriter& setFormatValues(bool on) { format_ = on; return *this; }
    /// "windows-1254" gibi; varsayılan UTF-8
    CsvWriter& setOutputEncoding(std::string name) { encoding_ = std::move(name); return *this; }
    /// Formül enjeksiyonuna karşı: = + - @ ile başlayan metinlerin başına tek tırnak koyar.
    CsvWriter& setEscapeFormulas(bool on = true) { escapeFormulas_ = on; return *this; }
    std::string saveToMemory() override;

private:
    char delimiter_ = ',';
    char enclosure_ = '"';
    char decimal_ = '.';
    std::string lineEnding_ = "\r\n";
    std::string encoding_ = "UTF-8";
    int sheetIndex_ = -1;
    bool bom_ = false;
    bool format_ = true;
    bool escapeFormulas_ = false;
    bool turkish_ = false;
    bool encloseAll_ = false;
    bool separatorLine_ = false;
};

class HtmlWriter : public Writer {
public:
    using Writer::Writer;
    /// -1: tüm görünür sayfalar
    HtmlWriter& setSheetIndex(int index) { sheetIndex_ = index; return *this; }
    /// true: yalnızca <table> üretir; <html>, <head> ve stil bloğu olmadan (satır içi stille).
    HtmlWriter& setFragment(bool on = true) { fragment_ = on; return *this; }
    std::string saveToMemory() override;

private:
    int sheetIndex_ = -1;
    bool fragment_ = false;
};

// --- Fabrika ---------------------------------------------------------------------------------

namespace IOFactory {

/// İçeriğe bakarak türü bulur; uzantıya güvenmez.
FileFormat identify(const std::filesystem::path& path);
FileFormat identifyData(std::string_view data);

/// "Xlsx", "Xls", "Ods", "Csv", "Html" ya da PHPExcel adları: "Excel2007", "Excel5", "OOCalc"
FileFormat formatFromName(std::string_view name) noexcept;
FileFormat formatFromExtension(const std::filesystem::path& path);

std::unique_ptr<Reader> createReader(std::string_view type);
std::unique_ptr<Reader> createReader(FileFormat format);
std::unique_ptr<Reader> createReaderForFile(const std::filesystem::path& path);
std::unique_ptr<Workbook> load(const std::filesystem::path& path);

std::unique_ptr<Writer> createWriter(Workbook& workbook, std::string_view type);
std::unique_ptr<Writer> createWriter(Workbook& workbook, FileFormat format);
/// Türü uzantıdan seçerek kaydeder.
void save(Workbook& workbook, const std::filesystem::path& path);

}  // namespace IOFactory

}  // namespace sharpexcel
