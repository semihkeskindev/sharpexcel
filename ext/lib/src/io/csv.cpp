// Reading and writing CSV.
#include <algorithm>
#include <array>

#include "core/input.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "locale/locale.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

/// Reads fields from the stream in order; delimiters and line breaks inside quotes are part of the field.
class Tokenizer {
public:
    Tokenizer(std::string_view data, char delimiter, char enclosure)
        : data_(data), delimiter_(delimiter), enclosure_(enclosure) {}

    bool finished() const noexcept { return at_ >= data_.size(); }

    /// Reads a field; returns true if the row ended with it.
    bool next(std::string& field, bool& quoted) {
        field.clear();
        quoted = false;
        if (enclosure_ != '\0' && at_ < data_.size() && data_[at_] == enclosure_) {
            quoted = true;
            ++at_;
            while (true) {
                const std::size_t end = data_.find(enclosure_, at_);
                if (end == std::string_view::npos) {  // unclosed quote: take everything up to the end of the file
                    field += data_.substr(at_);
                    at_ = data_.size();
                    break;
                }
                field += data_.substr(at_, end - at_);
                at_ = end + 1;
                if (at_ >= data_.size() || data_[at_] != enclosure_) break;
                field += enclosure_;
                ++at_;
            }
        }
        // An unquoted field, or the text left after the closing quote
        const std::size_t start = at_;
        while (at_ < data_.size() && data_[at_] != delimiter_ && data_[at_] != '\n' && data_[at_] != '\r') ++at_;
        field += data_.substr(start, at_ - start);
        if (at_ >= data_.size()) return true;
        if (data_[at_] == delimiter_) {
            ++at_;
            return false;
        }
        if (data_[at_] == '\r' && at_ + 1 < data_.size() && data_[at_ + 1] == '\n') ++at_;
        ++at_;
        return true;
    }

private:
    std::string_view data_;
    char delimiter_, enclosure_;
    std::size_t at_ = 0;
};

/// The delimiter that looks most consistent in the first lines.
char detectDelimiter(std::string_view data, char enclosure) {
    static constexpr std::array<char, 4> kCandidates = {',', ';', '\t', '|'};
    std::array<std::vector<int>, 4> counts;
    std::array<int, 4> line{};
    bool quoted = false, any = false;
    const auto endLine = [&] {
        if (any) {
            for (std::size_t k = 0; k < 4; ++k) counts[k].push_back(line[k]);
        }
        line = {};
        any = false;
    };
    for (std::size_t i = 0; i < data.size() && counts[0].size() < 20; ++i) {
        const char c = data[i];
        if (enclosure != '\0' && c == enclosure) quoted = !quoted;
        if (quoted) continue;
        if (c == '\n') {
            endLine();
        } else if (c != '\r') {
            any = true;
            for (std::size_t k = 0; k < 4; ++k) line[k] += c == kCandidates[k] ? 1 : 0;
        }
    }
    endLine();
    double bestScore = 0;
    char best = ',';
    for (std::size_t k = 0; k < 4; ++k) {
        if (counts[k].empty()) continue;
        const auto [low, high] = std::minmax_element(counts[k].begin(), counts[k].end());
        double total = 0;
        for (int n : counts[k]) total += n;
        // Appearing the same number of times on every line is a strong sign (in lines such as "1,5;2,5", ';'
        // wins).
        double score = total / static_cast<double>(counts[k].size());
        if (*low == *high) score *= 10;
        else if (*low > 0) score *= 3;
        if (kCandidates[k] == ',') score *= 0.9;
        if (score > bestScore) {
            bestScore = score;
            best = kCandidates[k];
        }
    }
    return best;
}

}  // namespace

std::vector<std::string> CsvReader::listWorksheetNamesFromMemory(std::string_view) { return {"Sheet1"}; }

std::unique_ptr<Workbook> CsvReader::loadFromMemory(std::string_view data) {
    int codepage = 0;
    if (!encoding_.empty()) {
        codepage = text::codepageFromName(encoding_);
        if (codepage == 0) throw ReaderException("Unknown encoding: '" + encoding_ + "'");
    }
    std::string converted;
    if (text::startsWith(data, "\xEF\xBB\xBF")) {
        data.remove_prefix(3);
    } else if (text::startsWith(data, "\xFF\xFE") || text::startsWith(data, "\xFE\xFF")) {
        converted = text::decode(data.substr(2), data[0] == '\xFF' ? 1200 : 1201);
        data = converted;
    } else {
        if (codepage == 0) codepage = text::isValidUtf8(data) ? 65001 : 1252;
        if (codepage != 65001) {
            converted = text::decode(data, codepage);
            data = converted;
        }
    }

    char delimiter = delimiter_;
    // Excel's "sep=;" line
    if (data.size() >= 5 && text::iequals(data.substr(0, 4), "sep=")) {
        if (delimiter == '\0') delimiter = data[4];
        const std::size_t end = data.find('\n');
        data = end == std::string_view::npos ? std::string_view() : data.substr(end + 1);
    }
    if (delimiter == '\0') delimiter = detectDelimiter(data, enclosure_);

    auto workbook = std::make_unique<Workbook>();
    Worksheet& sheet = workbook->getSheet(0);
    const bool localized = !language_.empty();
    const FormatOptions options = FormatOptions::forLanguage(localized ? language_ : "en");
    std::unordered_map<std::string, std::uint32_t, detail::TextHash> formats;

    Tokenizer tokens(data, delimiter, enclosure_);
    detail::Poll poll;
    std::string field;
    bool quoted = false;
    std::uint32_t row = 1, column = 1;
    while (!tokens.finished()) {
        if (row > kMaxRow) throw ReaderException("CSV has more than 1048576 rows");
        poll();
        const bool last = tokens.next(field, quoted);
        if (column > kMaxColumn) throw ReaderException("CSV has more than 16384 columns");
        if (!field.empty() && wantsCell(column, row, sheet.getTitle())) {
            Cell& cell = sheet.getCell(column, row);
            const std::string_view trimmed = text::trim(field);
            bool done = false;
            if (convert_ && !trimmed.empty() && !detail::looksLikeCode(trimmed)) {
                if (localized) {
                    if (const auto parsed = detail::parseInput(trimmed, options)) {
                        cell.setValueExplicit(parsed->value, DataType::Number);
                        if (!parsed->format.empty()) {
                            const auto [it, added] = formats.try_emplace(parsed->format);
                            if (added) {
                                Style style;
                                style.numberFormat = parsed->format;
                                it->second = workbook->addStyle(style);
                            }
                            cell.setStyleIndex(it->second);
                        }
                        done = true;
                    }
                } else if (const auto number = text::parseNumber(trimmed)) {
                    cell.setValueExplicit(*number, DataType::Number);
                    done = true;
                }
                if (!done) {
                    if (const auto logical = detail::parseBoolean(trimmed, options.language)) {
                        cell.setValueExplicit(*logical, DataType::Boolean);
                        done = true;
                    }
                }
            }
            // Fields starting with "=" are deliberately not turned into formulas: a CSV may come from an
            // untrusted source.
            if (!done) cell.setValueExplicit(CellValue(text::replaceAll(field, "\r\n", "\n")), DataType::String);
        }
        if (last) {
            ++row;
            column = 1;
        } else {
            ++column;
        }
    }
    return workbook;
}

// --- Writer ------------------------------------------------------------------------------

CsvWriter& CsvWriter::setLocale(std::string_view language) {
    const detail::Locale* locale = detail::findLocale(language);
    if (!locale) throw Exception("Unknown locale: '" + std::string(text::firstBytes(language, 40)) + "'");
    language_ = std::string(locale->code);
    delimiter_ = locale->argumentSeparator();
    decimal_ = locale->decimalSeparator[0];
    bom_ = true;
    return *this;
}

std::string CsvWriter::saveToMemory() {
    const int codepage = text::codepageFromName(encoding_);
    if (codepage == 0) throw WriterException("Unknown encoding: '" + encoding_ + "'");
    const std::size_t index = sheetIndex_ < 0 ? workbook_.getActiveSheetIndex() : static_cast<std::size_t>(sheetIndex_);
    const Worksheet& sheet = workbook_.getSheet(index);

    FormatOptions options = workbook_.getFormatOptions();
    if (!language_.empty()) options.language = language_;
    options.decimalSeparator = std::string(1, decimal_);
    if (options.thousandsSeparator == options.decimalSeparator)
        options.thousandsSeparator = decimal_ == ',' ? "." : ",";

    const std::string special = std::string("\r\n") + delimiter_ + (enclosure_ ? std::string(1, enclosure_) : "");
    const auto append = [&](std::string& out, std::string s, bool isText) {
        if (escapeFormulas_ && isText && !s.empty() &&
            std::string_view("=+-@\t\r").find(s[0]) != std::string_view::npos)
            s.insert(0, 1, '\'');
        const bool quote = enclosure_ != '\0' &&
            (encloseAll_ || s.find_first_of(special) != std::string::npos ||
                (!s.empty() && (s.front() == ' ' || s.back() == ' ')));
        if (!quote) {
            out += s;
            return;
        }
        out += enclosure_;
        for (char c : s) {
            out += c;
            if (c == enclosure_) out += c;
        }
        out += enclosure_;
    };

    std::string out;
    if (separatorLine_) out = std::string("sep=") + delimiter_ + lineEnding_;
    const std::string blank = encloseAll_ && enclosure_ != '\0' ? std::string(2, enclosure_) : std::string();
    // Empty fields between and after the non-empty cells of the row
    const auto skipTo = [&](std::uint32_t& column, std::uint32_t target) {
        for (; column < target; ++column) {
            out += blank;
            out += delimiter_;
        }
    };
    const std::uint32_t width = sheet.getCellCount() == 0 ? 0 : sheet.getHighestColumnIndex();
    io::requireDenseArea(sheet, sheet.getHighestRow(), width, 500000000);
    detail::Poll poll;
    std::uint32_t expected = 1;
    for (const auto& row : sheet.rows()) {
        for (; expected < row.getRowIndex(); ++expected) {
            std::uint32_t column = 1;
            skipTo(column, width);
            if (width > 0) out += blank;
            out += lineEnding_;
        }
        std::uint32_t column = 1;
        bool written = false;  // the field at column has been written
        for (const Cell& cell : row) {
            poll();
            if (written) {
                out += delimiter_;
                ++column;
            }
            skipTo(column, cell.getColumn());
            written = true;
            const CellValue value = resultOf(cell);
            if (value.isNumber() && !format_) {
                std::string number = text::numberToString(value.number());
                std::replace(number.begin(), number.end(), '.', decimal_);
                append(out, number, false);
            } else {
                append(out,
                    NumberFormat::format(value, format_ ? cell.getStyle().numberFormat : "General", options).text,
                    value.isString() || value.isRichText());
            }
        }
        if (column < width) {
            out += delimiter_;
            skipTo(++column, width);
            out += blank;
        }
        out += lineEnding_;
        ++expected;
    }
    std::string encoded = text::encode(out, codepage);
    if (bom_) {
        if (codepage == 65001) encoded.insert(0, "\xEF\xBB\xBF");
        else if (codepage == 1200) encoded.insert(0, "\xFF\xFE");
        else if (codepage == 1201) encoded.insert(0, "\xFE\xFF");
    }
    return encoded;
}

}  // namespace sharpexcel
