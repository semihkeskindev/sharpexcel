#include "sharpexcel/coordinate.hpp"

#include <algorithm>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {

bool isLetter(char c) noexcept { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }

/// Reads a part such as "$AB$12". If the letters or the digits are missing, the field stays 0.
bool parsePart(std::string_view text, std::uint32_t& column, std::uint32_t& row) noexcept {
    std::size_t i = 0;
    column = row = 0;
    if (i < text.size() && text[i] == '$') ++i;
    const std::size_t lettersAt = i;
    while (i < text.size() && isLetter(text[i])) {
        column = column * 26 + static_cast<std::uint32_t>((text[i] & ~0x20) - 'A' + 1);
        if (column > kMaxColumn) return false;
        ++i;
    }
    if (i > lettersAt && i < text.size() && text[i] == '$') ++i;
    while (i < text.size() && isDigit(text[i])) {
        row = row * 10 + static_cast<std::uint32_t>(text[i] - '0');
        if (row > kMaxRow) return false;
        ++i;
    }
    if (i != text.size() || text.empty()) return false;
    if (text.back() == '$') return false;
    // "A0" and "0" are invalid; if digits are present the row has to be at least 1.
    if (isDigit(text.back()) && row == 0) return false;
    return column != 0 || row != 0;
}

std::string_view trimmed(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    return text;
}

}  // namespace

std::string columnLetter(std::uint32_t column) {
    if (column == 0 || column > kMaxColumn) throw Exception("Column index out of range: " + std::to_string(column));
    char buffer[4];
    int n = 0;
    while (column > 0) {
        --column;
        buffer[n++] = static_cast<char>('A' + column % 26);
        column /= 26;
    }
    return std::string(std::reverse_iterator<char*>(buffer + n), std::reverse_iterator<char*>(buffer));
}

std::uint32_t columnIndex(std::string_view letters) {
    std::uint32_t column = 0;
    std::uint32_t row = 0;
    if (!parsePart(letters, column, row) || column == 0 || row != 0)
        throw Exception("Invalid column: '" + std::string(letters) + "'");
    return column;
}

std::optional<CellAddress> CellAddress::tryParse(std::string_view text) noexcept {
    CellAddress address;
    if (!parsePart(text, address.column, address.row)) return std::nullopt;
    if (address.column == 0 || address.row == 0) return std::nullopt;
    return address;
}

CellAddress CellAddress::parse(std::string_view text) {
    if (auto address = tryParse(trimmed(text))) return *address;
    throw Exception("Invalid cell coordinate: '" + std::string(text) + "'");
}

std::string CellAddress::toString() const { return columnLetter(column) + std::to_string(row); }

std::string CellAddress::toAbsolute() const { return "$" + columnLetter(column) + "$" + std::to_string(row); }

CellRange::CellRange(CellAddress a, CellAddress b) : CellRange(a.column, a.row, b.column, b.row) {}

CellRange::CellRange(std::uint32_t column1, std::uint32_t row1, std::uint32_t column2, std::uint32_t row2)
    : first{std::min(column1, column2), std::min(row1, row2)}, last{std::max(column1, column2), std::max(row1, row2)} {}

std::optional<CellRange> CellRange::tryParse(std::string_view text) noexcept {
    text = trimmed(text);
    const std::size_t colon = text.find(':');
    std::uint32_t c1 = 0, r1 = 0, c2 = 0, r2 = 0;
    if (colon == std::string_view::npos) {
        if (!parsePart(text, c1, r1) || c1 == 0 || r1 == 0) return std::nullopt;
        return CellRange(c1, r1, c1, r1);
    }
    if (!parsePart(text.substr(0, colon), c1, r1)) return std::nullopt;
    if (!parsePart(text.substr(colon + 1), c2, r2)) return std::nullopt;
    if ((c1 == 0) != (c2 == 0) || (r1 == 0) != (r2 == 0)) return std::nullopt;
    if (c1 == 0) {
        c1 = 1;
        c2 = kMaxColumn;
    }
    if (r1 == 0) {
        r1 = 1;
        r2 = kMaxRow;
    }
    return CellRange(c1, r1, c2, r2);
}

CellRange CellRange::parse(std::string_view text) {
    if (auto range = tryParse(text)) return *range;
    throw Exception("Invalid cell range: '" + std::string(text) + "'");
}

bool CellRange::contains(CellAddress cell) const noexcept {
    return cell.column >= first.column && cell.column <= last.column && cell.row >= first.row && cell.row <= last.row;
}

bool CellRange::contains(const CellRange& other) const noexcept {
    return contains(other.first) && contains(other.last);
}

bool CellRange::intersects(const CellRange& other) const noexcept {
    return first.column <= other.last.column && other.first.column <= last.column && first.row <= other.last.row &&
        other.first.row <= last.row;
}

std::optional<CellRange> CellRange::intersection(const CellRange& other) const noexcept {
    if (!intersects(other)) return std::nullopt;
    return CellRange(std::max(first.column, other.first.column), std::max(first.row, other.first.row),
        std::min(last.column, other.last.column), std::min(last.row, other.last.row));
}

std::string CellRange::toString() const {
    if (isWholeColumns()) return columnLetter(first.column) + ":" + columnLetter(last.column);
    if (isWholeRows()) return std::to_string(first.row) + ":" + std::to_string(last.row);
    if (isSingleCell()) return first.toString();
    return first.toString() + ":" + last.toString();
}

std::string CellRange::toAbsolute() const {
    if (isWholeColumns()) return "$" + columnLetter(first.column) + ":$" + columnLetter(last.column);
    if (isWholeRows()) return "$" + std::to_string(first.row) + ":$" + std::to_string(last.row);
    if (isSingleCell()) return first.toAbsolute();
    return first.toAbsolute() + ":" + last.toAbsolute();
}

std::vector<CellRange> parseRangeList(std::string_view text) {
    std::vector<CellRange> ranges;
    std::size_t i = 0;
    while (i < text.size()) {
        const std::size_t end = std::min(text.find_first_of(" ,", i), text.size());
        if (end > i) ranges.push_back(CellRange::parse(text.substr(i, end - i)));
        i = end + 1;
    }
    if (ranges.empty()) throw Exception("Invalid cell range: '" + std::string(text) + "'");
    return ranges;
}

std::string rangeListToString(const std::vector<CellRange>& ranges) {
    std::string out;
    for (const CellRange& range : ranges) {
        if (!out.empty()) out += ' ';
        out += range.toString();
    }
    return out;
}

std::string quoteSheetName(std::string_view name) {
    bool plain = !name.empty() && !isDigit(name.front()) && name.front() != '.';
    for (char c : name) {
        if (!isLetter(c) && !isDigit(c) && c != '_' && c != '.') plain = false;
    }
    // Names that look like references or values, such as "A1", "R1C1", "RC" or "TRUE", need quotes.
    if (plain && (CellAddress::tryParse(name) || text::iequals(name, "TRUE") || text::iequals(name, "FALSE")))
        plain = false;
    if (plain && (name.front() == 'R' || name.front() == 'r' || name.front() == 'C' || name.front() == 'c')) {
        bool looksR1C1 = true;
        for (char c : name) {
            const char upper = static_cast<char>(c & ~0x20);
            if (!isDigit(c) && upper != 'R' && upper != 'C') looksR1C1 = false;
        }
        if (looksR1C1) plain = false;
    }
    if (plain) return std::string(name);
    std::string out = "'";
    for (char c : name) {
        out += c;
        if (c == '\'') out += '\'';
    }
    out += '\'';
    return out;
}

std::pair<std::string, std::string> splitSheetReference(std::string_view text) {
    text = trimmed(text);
    if (!text.empty() && text.front() == '\'') {
        std::string sheet;
        std::size_t i = 1;
        while (i < text.size()) {
            if (text[i] == '\'') {
                if (i + 1 < text.size() && text[i + 1] == '\'') {
                    sheet += '\'';
                    i += 2;
                    continue;
                }
                break;
            }
            sheet += text[i++];
        }
        if (i + 1 < text.size() && text[i + 1] == '!') return {sheet, std::string(text.substr(i + 2))};
        return {"", std::string(text)};
    }
    const std::size_t bang = text.rfind('!');
    if (bang == std::string_view::npos) return {"", std::string(text)};
    return {std::string(text.substr(0, bang)), std::string(text.substr(bang + 1))};
}

}  // namespace sharpexcel
