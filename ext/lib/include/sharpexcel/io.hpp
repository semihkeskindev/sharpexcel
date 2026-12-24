// Reading and writing files: xlsx, xls, ods, csv and html (write only).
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

// --- Readers -------------------------------------------------------------------------

class Reader {
public:
    virtual ~Reader() = default;

    /// Reads values and formulas only; skips styles, pictures, charts and comments.
    Reader& setReadDataOnly(bool on = true) {
        readDataOnly_ = on;
        return *this;
    }
    /// Reads only the named sheets.
    Reader& setLoadSheetsOnly(std::vector<std::string> names) {
        onlySheets_ = std::move(names);
        return *this;
    }
    /// For reading part of a large file: cells for which it returns false are skipped.
    using CellFilter = std::function<bool(std::uint32_t column, std::uint32_t row, const std::string& sheet)>;
    Reader& setReadFilter(CellFilter filter) {
        filter_ = std::move(filter);
        return *this;
    }

    /// Largest size the file may take up in memory once expanded (default 2 GB). Decompressed content, shared
    /// formulas and repeated cells all count towards it; LimitException is thrown when it is exceeded. Lower it
    /// to suit your server's memory when reading uploaded files.
    Reader& setMaxExpandedSize(std::uint64_t bytes) {
        maxExpandedSize_ = bytes;
        return *this;
    }

    std::unique_ptr<Workbook> load(const std::filesystem::path& path);
    virtual std::unique_ptr<Workbook> loadFromMemory(std::string_view data) = 0;
    /// Returns the sheet names without reading the cells.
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

/// Excel 97-2003 (BIFF8). Also opens Excel 5/95 files, values only.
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
    /// '\0': detected from the content (comma, semicolon, tab or vertical bar).
    CsvReader& setDelimiter(char c) {
        delimiter_ = c;
        return *this;
    }
    CsvReader& setEnclosure(char c) {
        enclosure_ = c;
        return *this;
    }
    /// "UTF-8", "UTF-16", "windows-1252", "ISO-8859-9", "windows-1254"... If empty, the BOM and the content
    /// decide; anything that is not valid UTF-8 is read as windows-1252.
    CsvReader& setInputEncoding(std::string name) {
        encoding_ = std::move(name);
        return *this;
    }
    /// Language used to interpret numbers and dates: "de" → 1.250,50. If empty, plain numbers.
    CsvReader& setLocale(std::string language) {
        language_ = std::move(language);
        return *this;
    }
    /// false: every field is read as text.
    CsvReader& setConvertValues(bool on) {
        convert_ = on;
        return *this;
    }

    std::unique_ptr<Workbook> loadFromMemory(std::string_view data) override;
    std::vector<std::string> listWorksheetNamesFromMemory(std::string_view data) override;

private:
    char delimiter_ = '\0';
    char enclosure_ = '"';
    std::string encoding_;
    std::string language_;
    bool convert_ = true;
};

// --- Writers -------------------------------------------------------------------------------

class Writer {
public:
    explicit Writer(Workbook& workbook) : workbook_(workbook) {}
    virtual ~Writer() = default;

    /// Should formula results be written to the file? If not, Excel calculates them on opening.
    Writer& setPreCalculateFormulas(bool on) {
        precalculate_ = on;
        return *this;
    }

    void save(const std::filesystem::path& path);
    void save(std::ostream& out);
    virtual std::string saveToMemory() = 0;

protected:
    /// Returns the result of the formula, or the cell's previous result if it cannot be calculated.
    CellValue resultOf(const Cell& cell) const;
    Workbook& workbook_;
    bool precalculate_ = true;
};

class XlsxWriter : public Writer {
public:
    using Writer::Writer;
    std::string saveToMemory() override;
};

/// Excel 97-2003: at most 65,536 rows and 256 columns. Charts are not written.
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

/// Writes a single sheet (default: the active one).
class CsvWriter : public Writer {
public:
    using Writer::Writer;
    CsvWriter& setDelimiter(char c) {
        delimiter_ = c;
        return *this;
    }
    CsvWriter& setEnclosure(char c) {
        enclosure_ = c;
        return *this;
    }
    /// true: every field, empty ones included, is quoted even when not necessary.
    CsvWriter& setEncloseAll(bool on = true) {
        encloseAll_ = on;
        return *this;
    }
    /// Puts a "sep=;" line at the top of the file, from which Excel reads the delimiter.
    CsvWriter& setSeparatorLine(bool on = true) {
        separatorLine_ = on;
        return *this;
    }
    CsvWriter& setLineEnding(std::string s) {
        lineEnding_ = std::move(s);
        return *this;
    }
    CsvWriter& setSheetIndex(int index) {
        sheetIndex_ = index;
        return *this;
    }
    /// Adds a UTF-8 BOM so that Excel shows non-ASCII characters correctly.
    CsvWriter& setUseBom(bool on = true) {
        bom_ = on;
        return *this;
    }
    /// The layout that an Excel in this language opens correctly with a double click: for "de", semicolons,
    /// decimal commas, WAHR/FALSCH and a BOM.
    CsvWriter& setLocale(std::string_view language);
    CsvWriter& setDecimalSeparator(char c) {
        decimal_ = c;
        return *this;
    }
    /// false: numbers are written plain (1234.5), true: as shown on screen ("$1,234.50").
    CsvWriter& setFormatValues(bool on) {
        format_ = on;
        return *this;
    }
    /// such as "windows-1252"; default UTF-8
    CsvWriter& setOutputEncoding(std::string name) {
        encoding_ = std::move(name);
        return *this;
    }
    /// Against formula injection: puts an apostrophe before text starting with = + - @.
    CsvWriter& setEscapeFormulas(bool on = true) {
        escapeFormulas_ = on;
        return *this;
    }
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
    std::string language_;
    bool encloseAll_ = false;
    bool separatorLine_ = false;
};

class HtmlWriter : public Writer {
public:
    using Writer::Writer;
    /// -1: all visible sheets
    HtmlWriter& setSheetIndex(int index) {
        sheetIndex_ = index;
        return *this;
    }
    /// true: produces only the <table>, without <html>, <head> and the style block (styles are inlined).
    HtmlWriter& setFragment(bool on = true) {
        fragment_ = on;
        return *this;
    }
    std::string saveToMemory() override;

private:
    int sheetIndex_ = -1;
    bool fragment_ = false;
};

// --- Factory ---------------------------------------------------------------------------------

namespace IOFactory {

/// Detects the type from the content; does not trust the extension.
FileFormat identify(const std::filesystem::path& path);
FileFormat identifyData(std::string_view data);

/// "Xlsx", "Xls", "Ods", "Csv", "Html" or the PHPExcel names: "Excel2007", "Excel5", "OOCalc"
FileFormat formatFromName(std::string_view name) noexcept;
FileFormat formatFromExtension(const std::filesystem::path& path);

std::unique_ptr<Reader> createReader(std::string_view type);
std::unique_ptr<Reader> createReader(FileFormat format);
std::unique_ptr<Reader> createReaderForFile(const std::filesystem::path& path);
std::unique_ptr<Workbook> load(const std::filesystem::path& path);

std::unique_ptr<Writer> createWriter(Workbook& workbook, std::string_view type);
std::unique_ptr<Writer> createWriter(Workbook& workbook, FileFormat format);
/// Saves, choosing the type from the extension.
void save(Workbook& workbook, const std::filesystem::path& path);

}  // namespace IOFactory

}  // namespace sharpexcel
