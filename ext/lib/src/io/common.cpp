#include "io/common.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <ostream>

#include "core/access.hpp"
#include "formula/lexer.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"
#include "util/zip.hpp"

namespace sharpexcel {

// --- Shared helpers ------------------------------------------------------------------

namespace io {

Worksheet& SheetSet::add(const std::string& name) {
    std::u32string clean;
    for (char32_t c : text::toUtf32(name)) {
        if (c < 0x80 && std::string_view("\\/?*:[]").find(static_cast<char>(c)) != std::string_view::npos) c = '_';
        if (clean.size() < 31) clean += c;
    }
    while (!clean.empty() && clean.front() == '\'') clean.erase(0, 1);
    while (!clean.empty() && clean.back() == '\'') clean.pop_back();
    std::string title = clean.empty() ? "Sheet" : text::fromUtf32(clean);
    if (count_ >= 10000) throw LimitException("The workbook has more than 10000 sheets; refusing to read it");
    budget_.spend(4096);
    detail::checkInterrupt();
    const bool reuse = count_++ == 0;
    if (reuse) {
        workbook_.getSheet(0).setTitle(title);
        return workbook_.getSheet(0);
    }
    if (workbook_.getSheetByName(title)) {
        // The next number is remembered so that thousands of sheets with the same name are not counted from the
        // start every time.
        int& number = repeated_.emplace(text::lower(title), 1).first->second;
        const std::u32string base = text::toUtf32(title);
        do {
            const std::string suffix = " (" + std::to_string(++number) + ")";
            title = text::fromUtf32(base.substr(0, 31 - suffix.size())) + suffix;
        } while (workbook_.getSheetByName(title));
    }
    return workbook_.createSheet(title);
}

std::string usableFormat(std::string code) { return code.empty() || code.size() > 1024 ? "General" : code; }

std::string usableFontName(std::string name) { return name.size() > 255 ? "Calibri" : name; }

std::string limited(const std::string& text, std::size_t size) {
    if (text.size() <= size) return text;
    std::size_t end = 0;
    for (std::size_t units = 0; end < text.size();) {
        std::size_t next = end;
        units += text::decodeUtf8(text, next) >= 0x10000 ? 2u : 1u;
        if (units > size) break;
        end = next;
    }
    return text.substr(0, end);
}

std::string limitedHeader(const std::string& text) {
    std::string out = limited(text, kMaxHeader);
    if (out.size() == text.size()) return out;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (out[i] != '&') continue;
        const bool quoted = i + 1 < out.size() && out[i + 1] == '"';
        const std::size_t end = quoted ? out.find('"', i + 2) : i + 1;
        if (end >= out.size()) out.resize(i);
        else i = end;
    }
    return out;
}

std::string imageExtension(std::string_view data, std::string_view path) {
    const auto starts = [&](std::string_view magic) { return text::startsWith(data, magic); };
    if (starts("\x89PNG")) return "png";
    if (starts("\xFF\xD8\xFF")) return "jpeg";
    if (starts("GIF8")) return "gif";
    if (starts("BM")) return "bmp";
    if (starts("RIFF") && data.substr(0, 16).find("WEBP") != std::string_view::npos) return "webp";
    if (starts(std::string_view("II*\0", 4)) || starts(std::string_view("MM\0*", 4))) return "tiff";
    if (starts(std::string_view("\x01\0\0\0", 4)) && data.substr(0, 64).find(" EMF") != std::string_view::npos)
        return "emf";
    if (starts("\xD7\xCD\xC6\x9A")) return "wmf";
    // If the content is not recognized, the extension is kept only if it consists of a few letters.
    const std::string extension = text::lower(path.substr(path.rfind('.') + 1));
    const bool plain = !extension.empty() && extension.size() <= 5 &&
        std::all_of(
            extension.begin(), extension.end(), [](char c) { return (c >= 'a' && c <= 'z') || text::isDigit(c); });
    return plain ? extension : "bin";
}

namespace {
std::vector<CellRange> usable(std::vector<CellRange> ranges) {
    ranges.erase(std::remove_if(ranges.begin(), ranges.end(), [](const CellRange& r) { return r.isSingleCell(); }),
        ranges.end());
    return detail::keepDisjoint(std::move(ranges));
}
}  // namespace

void setMerges(Worksheet& sheet, std::vector<CellRange> ranges) {
    detail::Access::setMerges(sheet, usable(std::move(ranges)));
}
void setArrays(Worksheet& sheet, std::vector<CellRange> ranges) {
    detail::Access::setArrays(sheet, usable(std::move(ranges)));
}
void setState(Worksheet& sheet, SheetState state) { detail::Access::setState(sheet, state); }

void applyBuiltinName(std::string_view name, const std::string& formulaText, Worksheet& sheet) {
    if (name != "Print_Area" && name != "Print_Titles") return;
    std::vector<formula::Token> tokens;
    try {
        tokens = formula::tokenize(formulaText);
    } catch (const CalculationException&) {
        return;
    }
    for (const formula::Token& token : tokens) {
        if (token.type != formula::TokenType::Reference) continue;
        const CellRange range = token.reference.range();
        if (name == "Print_Area") sheet.getPageSetup().printArea.push_back(range);
        else if (range.isWholeRows()) sheet.getPageSetup().repeatRows = {{range.first.row, range.last.row}};
        else if (range.isWholeColumns()) sheet.getPageSetup().repeatColumns = {{range.first.column, range.last.column}};
    }
}

void requireBalanced(const Cell& cell) {
    const std::string& f = cell.getValue().formula().text;
    std::string open;
    bool valid = !text::trim(f).empty();
    for (std::size_t i = 0; i < f.size() && valid; ++i) {
        const char c = f[i];
        if (c == '"' || c == '\'') {
            const std::size_t end = f.find(c, i + 1);  // two quotes side by side: closed and opened again
            valid = end != std::string::npos;
            i = end;
        } else if (c == '(' || c == '{') {
            open += c;
        } else if (c == ')' || c == '}') {
            valid = !open.empty() && open.back() == (c == ')' ? '(' : '{');
            if (valid) open.pop_back();
        }
    }
    if (!valid || !open.empty())
        throw WriterException(quoteSheetName(cell.getWorksheet().getTitle()) + "!" + cell.getCoordinate() +
            ": unbalanced parentheses or quotes in formula '=" + f + "'");
}

void rejectEncrypted(std::string_view data) {
    if (!ole::looksLikeOle(data)) return;
    throw ReaderException(ole::Reader(data).contains("EncryptedPackage")
            ? "The workbook is password protected; decrypt it before reading"
            : "Not an XLSX file (it looks like an old binary Excel file)");
}

}  // namespace io

namespace {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw ReaderException("Cannot open file: " + text::pathText(path));
    std::string data(std::istreambuf_iterator<char>(in), {});
    if (in.bad()) throw ReaderException("Cannot read file: " + text::pathText(path));
    return data;
}

}  // namespace

// --- Reader / Writer --------------------------------------------------------------------

std::unique_ptr<Workbook> Reader::load(const std::filesystem::path& path) { return loadFromMemory(readFile(path)); }

std::vector<std::string> Reader::listWorksheetNames(const std::filesystem::path& path) {
    const std::string data = readFile(path);
    return listWorksheetNamesFromMemory(data);
}

bool Reader::wantsSheet(const std::string& name) const {
    if (onlySheets_.empty()) return true;
    const std::string key = text::lower(name);
    return std::any_of(
        onlySheets_.begin(), onlySheets_.end(), [&](const std::string& s) { return text::lower(s) == key; });
}

void Writer::save(const std::filesystem::path& path) {
    // Build it in memory first: an existing file is not damaged if writing fails.
    const std::string data = saveToMemory();
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw WriterException("Cannot create file: " + text::pathText(path));
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out) throw WriterException("Cannot write file: " + text::pathText(path));
}

void Writer::save(std::ostream& out) {
    const std::string data = saveToMemory();
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) throw WriterException("Cannot write to stream");
}

CellValue Writer::resultOf(const Cell& cell) const {
    if (!cell.isFormula() && !cell.getWorksheet().getArrayFormulaRange(cell.getAddress())) return cell.getValue();
    if (precalculate_) {
        try {
            return cell.getCalculatedValue();
        } catch (const CalculationException&) {
            // A formula that cannot be calculated is written to the file anyway; Excel finds the result.
        }
    }
    return cell.getOldCalculatedValue();
}

// --- Factory --------------------------------------------------------------------------------

namespace IOFactory {

FileFormat identifyData(std::string_view data) {
    if (ole::looksLikeOle(data)) {
        const ole::Reader container(data);
        if (container.contains("EncryptedPackage")) return FileFormat::Xlsx;
        return container.contains("Workbook") || container.contains("Book") ? FileFormat::Xls : FileFormat::Unknown;
    }
    if (zip::ZipReader::looksLikeZip(data)) {
        const zip::ZipReader archive(data);
        if (archive.contains("mimetype") &&
            text::startsWith(archive.read("mimetype"), "application/vnd.oasis.opendocument.spreadsheet"))
            return FileFormat::Ods;
        for (const std::string& name : archive.names()) {
            if (text::lower(name).find("workbook.xml") != std::string::npos) return FileFormat::Xlsx;
        }
        return FileFormat::Unknown;
    }
    // BIFF stream without a container (Excel 4 and earlier, or bare BIFF5)
    if (data.size() > 8 && data[0] == '\x09' && (data[1] == '\x08' || data[1] == '\x04' || data[1] == '\x02') &&
        data[3] == '\0')
        return FileFormat::Xls;
    if (data.empty()) return FileFormat::Unknown;
    if (text::startsWith(data, "\xFF\xFE") || text::startsWith(data, "\xFE\xFF")) return FileFormat::Csv;
    const std::string_view head = data.substr(0, 4096);
    // Data with control characters is not plain text: a damaged xlsx, a PDF, a picture... Do not read garbage
    // by taking it for CSV.
    // The only exception is the 0x1A at the end of old DOS files.
    const auto binary = [](char c) { return (c >= 0 && c < 9) || (c > 13 && c < 32); };
    const auto found = std::find_if(head.begin(), head.end(), binary);
    if (found != head.end() && !(*found == 26 && head.size() == data.size() && found + 1 == head.end()))
        return FileFormat::Unknown;
    if (text::startsWith(head, "%PDF-")) return FileFormat::Unknown;
    const std::string start = text::lower(text::trim(head.substr(0, 512)));
    if (text::startsWith(start, "<!doctype html") || text::startsWith(start, "<html") ||
        text::startsWith(start, "<table"))
        return FileFormat::Html;
    return FileFormat::Csv;
}

FileFormat identify(const std::filesystem::path& path) { return identifyData(readFile(path)); }

FileFormat formatFromName(std::string_view name) noexcept {
    struct Alias {
        std::string_view name;
        FileFormat format;
    };
    static constexpr Alias kAliases[] = {{"xlsx", FileFormat::Xlsx}, {"xlsm", FileFormat::Xlsx},
        {"excel2007", FileFormat::Xlsx}, {"xls", FileFormat::Xls}, {"excel5", FileFormat::Xls},
        {"ods", FileFormat::Ods}, {"oocalc", FileFormat::Ods}, {"opendocument", FileFormat::Ods},
        {"csv", FileFormat::Csv}, {"txt", FileFormat::Csv}, {"tsv", FileFormat::Csv}, {"html", FileFormat::Html},
        {"htm", FileFormat::Html}};
    for (const Alias& alias : kAliases) {
        if (text::iequals(alias.name, name)) return alias.format;
    }
    return FileFormat::Unknown;
}

FileFormat formatFromExtension(const std::filesystem::path& path) {
    const std::string extension = text::pathText(path.extension());
    return extension.empty() ? FileFormat::Unknown : formatFromName(std::string_view(extension).substr(1));
}

std::unique_ptr<Reader> createReader(FileFormat format) {
    switch (format) {
        case FileFormat::Xlsx: return std::make_unique<XlsxReader>();
        case FileFormat::Xls: return std::make_unique<XlsReader>();
        case FileFormat::Ods: return std::make_unique<OdsReader>();
        case FileFormat::Csv: return std::make_unique<CsvReader>();
        case FileFormat::Html: throw ReaderException("Reading HTML files is not supported");
        case FileFormat::Unknown: break;
    }
    throw ReaderException("Unrecognized file format");
}

std::unique_ptr<Reader> createReader(std::string_view type) {
    const FileFormat format = formatFromName(type);
    if (format == FileFormat::Unknown) throw ReaderException("Unknown reader type: '" + std::string(type) + "'");
    return createReader(format);
}

std::unique_ptr<Reader> createReaderForFile(const std::filesystem::path& path) {
    const FileFormat format = identify(path);
    if (format == FileFormat::Unknown) throw ReaderException("Unrecognized file format: " + text::pathText(path));
    return createReader(format);
}

std::unique_ptr<Workbook> load(const std::filesystem::path& path) {
    const std::string data = readFile(path);
    const FileFormat format = identifyData(data);
    if (format == FileFormat::Unknown) throw ReaderException("Unrecognized file format: " + text::pathText(path));
    return createReader(format)->loadFromMemory(data);
}

std::unique_ptr<Writer> createWriter(Workbook& workbook, FileFormat format) {
    switch (format) {
        case FileFormat::Xlsx: return std::make_unique<XlsxWriter>(workbook);
        case FileFormat::Xls: return std::make_unique<XlsWriter>(workbook);
        case FileFormat::Ods: return std::make_unique<OdsWriter>(workbook);
        case FileFormat::Csv: return std::make_unique<CsvWriter>(workbook);
        case FileFormat::Html: return std::make_unique<HtmlWriter>(workbook);
        case FileFormat::Unknown: break;
    }
    throw WriterException("Unknown file format");
}

std::unique_ptr<Writer> createWriter(Workbook& workbook, std::string_view type) {
    const FileFormat format = formatFromName(type);
    if (format == FileFormat::Unknown) throw WriterException("Unknown writer type: '" + std::string(type) + "'");
    return createWriter(workbook, format);
}

void save(Workbook& workbook, const std::filesystem::path& path) {
    const FileFormat format = formatFromExtension(path);
    // Excel does not open macro files and templates whose extension does not match the content.
    const std::string extension = text::lower(text::pathText(path.extension()));
    if (extension == ".xlsm" || extension == ".xltx" || extension == ".xltm" || extension == ".xlt")
        throw WriterException("Cannot write " + extension +
            " files (macros and templates are not supported); save as .xlsx instead: " + text::pathText(path));
    if (format == FileFormat::Unknown)
        throw WriterException("Cannot tell the file format from the extension: " + text::pathText(path));
    const auto writer = createWriter(workbook, format);
    if (extension == ".tsv") static_cast<CsvWriter&>(*writer).setDelimiter('\t');
    writer->save(path);
}

}  // namespace IOFactory

}  // namespace sharpexcel
