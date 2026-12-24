// Hücre adresleri ve aralıklar. Satır ve sütunlar her yerde 1'den başlar.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sharpexcel {

inline constexpr std::uint32_t kMaxRow = 1048576;
inline constexpr std::uint32_t kMaxColumn = 16384;

/// 1 → "A", 28 → "AB"
std::string columnLetter(std::uint32_t column);

/// "A" → 1, "XFD" → 16384. Geçersiz metinde istisna fırlatır.
std::uint32_t columnIndex(std::string_view letters);

struct CellAddress {
    std::uint32_t column = 1;
    std::uint32_t row = 1;

    /// "B7" ya da "$B$7" biçimini çözer.
    static CellAddress parse(std::string_view text);
    static std::optional<CellAddress> tryParse(std::string_view text) noexcept;

    std::string toString() const;    ///< "B7"
    std::string toAbsolute() const;  ///< "$B$7"

    friend bool operator==(const CellAddress& a, const CellAddress& b) noexcept {
        return a.column == b.column && a.row == b.row;
    }
    friend bool operator!=(const CellAddress& a, const CellAddress& b) noexcept { return !(a == b); }
    /// Satır öncelikli sıralama (dosyaya yazma sırası).
    friend bool operator<(const CellAddress& a, const CellAddress& b) noexcept {
        return a.row != b.row ? a.row < b.row : a.column < b.column;
    }
};

struct CellRange {
    CellAddress first;
    CellAddress last;

    CellRange() = default;
    CellRange(CellAddress a, CellAddress b);
    CellRange(std::uint32_t column1, std::uint32_t row1, std::uint32_t column2, std::uint32_t row2);

    /// "A1:C5", "A1", "B:D" (tam sütun) ve "2:4" (tam satır) biçimlerini çözer.
    static CellRange parse(std::string_view text);
    static std::optional<CellRange> tryParse(std::string_view text) noexcept;

    std::uint32_t columnCount() const noexcept { return last.column - first.column + 1; }
    std::uint32_t rowCount() const noexcept { return last.row - first.row + 1; }
    std::uint64_t cellCount() const noexcept {
        return static_cast<std::uint64_t>(columnCount()) * rowCount();
    }
    bool isSingleCell() const noexcept { return first == last; }
    bool isWholeColumns() const noexcept { return first.row == 1 && last.row == kMaxRow; }
    bool isWholeRows() const noexcept { return first.column == 1 && last.column == kMaxColumn; }

    bool contains(CellAddress cell) const noexcept;
    bool contains(const CellRange& other) const noexcept;
    bool intersects(const CellRange& other) const noexcept;
    std::optional<CellRange> intersection(const CellRange& other) const noexcept;

    std::string toString() const;    ///< "A1:C5"; tek hücrede "A1"
    std::string toAbsolute() const;  ///< "$A$1:$C$5"

    friend bool operator==(const CellRange& a, const CellRange& b) noexcept {
        return a.first == b.first && a.last == b.last;
    }
    friend bool operator!=(const CellRange& a, const CellRange& b) noexcept { return !(a == b); }
};

/// Boşluk ya da virgülle ayrılmış aralık listesi: "A1:B2 D4,F6:F9"
std::vector<CellRange> parseRangeList(std::string_view text);
std::string rangeListToString(const std::vector<CellRange>& ranges);

/// Sayfa adını formülde kullanılacak hale getirir: Gelir 2026 → 'Gelir 2026'
std::string quoteSheetName(std::string_view name);

/// "'Gelir 2026'!A1:B2" → {"Gelir 2026", "A1:B2"}. Sayfa yoksa ilk alan boştur.
std::pair<std::string, std::string> splitSheetReference(std::string_view text);

}  // namespace sharpexcel
