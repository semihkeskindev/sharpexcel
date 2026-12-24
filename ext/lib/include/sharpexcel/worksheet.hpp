// Çalışma sayfası: hücreler, stiller, birleştirme, sayfa yapısı ve sayfaya bağlı nesneler.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/cell.hpp"
#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/drawing.hpp"
#include "sharpexcel/range_set.hpp"
#include "sharpexcel/style.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {

class Workbook;

// --- Satır ve sütun özellikleri ----------------------------------------------------

class ColumnDimension {
public:
    /// Excel genişlik birimi (varsayılan yazı tipinde "0" karakteri sayısı).
    ColumnDimension& setWidth(double value) { width = value; autoSize = false; return *this; }
    /// Genişlik, dosya yazılırken içeriğe göre hesaplanır.
    ColumnDimension& setAutoSize(bool on = true) { autoSize = on; return *this; }
    ColumnDimension& setVisible(bool on) { visible = on; return *this; }
    ColumnDimension& setOutlineLevel(int level);
    ColumnDimension& setCollapsed(bool on = true) { collapsed = on; return *this; }

    double width = -1;  ///< -1: varsayılan genişlik
    std::uint32_t styleIndex = 0;
    int outlineLevel = 0;
    bool autoSize = false;
    bool visible = true;
    bool collapsed = false;
};

class RowDimension {
public:
    /// Punto cinsinden yükseklik.
    RowDimension& setRowHeight(double value) { height = value; return *this; }
    RowDimension& setVisible(bool on) { visible = on; return *this; }
    RowDimension& setOutlineLevel(int level);
    RowDimension& setCollapsed(bool on = true) { collapsed = on; return *this; }

    double height = -1;  ///< -1: otomatik
    std::uint32_t styleIndex = 0;
    int outlineLevel = 0;
    bool visible = true;
    bool collapsed = false;
};

// --- Sayfa yapısı ------------------------------------------------------------------

enum class Orientation : std::uint8_t { Default, Portrait, Landscape };

/// Sık kullanılan kâğıt kodları; setPaperSize herhangi bir Excel kodunu kabul eder.
struct PaperSize {
    static constexpr int Letter = 1, Legal = 5, A3 = 8, A4 = 9, A5 = 11, B4 = 12, B5 = 13;
};

class PageSetup {
public:
    PageSetup& setOrientation(Orientation value) { orientation = value; return *this; }
    PageSetup& setPaperSize(int code) { paperSize = code; return *this; }
    PageSetup& setScale(int percent) { scale = percent; fitToPage = false; return *this; }
    /// 0: o yönde sınırsız sayfa. Örnek: setFitToWidth(1).setFitToHeight(0)
    PageSetup& setFitToWidth(int pages) { fitToWidth = pages; fitToPage = true; return *this; }
    PageSetup& setFitToHeight(int pages) { fitToHeight = pages; fitToPage = true; return *this; }
    PageSetup& setHorizontalCentered(bool on = true) { horizontalCentered = on; return *this; }
    PageSetup& setVerticalCentered(bool on = true) { verticalCentered = on; return *this; }
    PageSetup& setPrintArea(std::string_view ranges) { printArea = parseRangeList(ranges); return *this; }
    /// Her sayfanın başında yinelenen satırlar / sütunlar.
    PageSetup& setRowsToRepeatAtTop(std::uint32_t first, std::uint32_t last) { repeatRows = {{first, last}}; return *this; }
    PageSetup& setColumnsToRepeatAtLeft(std::string_view first, std::string_view last) {
        repeatColumns = {{columnIndex(first), columnIndex(last)}};
        return *this;
    }
    PageSetup& setPrintGridlines(bool on = true) { printGridlines = on; return *this; }
    PageSetup& setPrintHeadings(bool on = true) { printHeadings = on; return *this; }
    PageSetup& setFirstPageNumber(int number) { firstPageNumber = number; return *this; }

    Orientation orientation = Orientation::Default;
    int paperSize = 0;  ///< 0: belirtilmemiş
    int scale = 100;
    bool fitToPage = false;
    int fitToWidth = 1;
    int fitToHeight = 1;
    bool horizontalCentered = false;
    bool verticalCentered = false;
    bool printGridlines = false;
    bool printHeadings = false;
    int firstPageNumber = -1;
    std::vector<CellRange> printArea;
    std::optional<std::pair<std::uint32_t, std::uint32_t>> repeatRows;
    std::optional<std::pair<std::uint32_t, std::uint32_t>> repeatColumns;
};

/// İnç cinsinden kenar boşlukları.
struct PageMargins {
    double left = 0.7;
    double right = 0.7;
    double top = 0.75;
    double bottom = 0.75;
    double header = 0.3;
    double footer = 0.3;
};

/// Excel kodlarıyla: &L sol, &C orta, &R sağ, &P sayfa no, &N toplam sayfa, &D tarih, &A sayfa adı
class HeaderFooter {
public:
    HeaderFooter& setOddHeader(std::string text) { oddHeader = std::move(text); return *this; }
    HeaderFooter& setOddFooter(std::string text) { oddFooter = std::move(text); return *this; }
    HeaderFooter& setEvenHeader(std::string text) { evenHeader = std::move(text); differentOddEven = true; return *this; }
    HeaderFooter& setEvenFooter(std::string text) { evenFooter = std::move(text); differentOddEven = true; return *this; }
    HeaderFooter& setFirstHeader(std::string text) { firstHeader = std::move(text); differentFirst = true; return *this; }
    HeaderFooter& setFirstFooter(std::string text) { firstFooter = std::move(text); differentFirst = true; return *this; }
    bool empty() const noexcept {
        return oddHeader.empty() && oddFooter.empty() && evenHeader.empty() && evenFooter.empty() &&
               firstHeader.empty() && firstFooter.empty();
    }

    std::string oddHeader, oddFooter, evenHeader, evenFooter, firstHeader, firstFooter;
    bool differentOddEven = false;
    bool differentFirst = false;
};

/// Sayfa koruması. Şifre yalnızca düzenlemeyi engeller; içeriği şifrelemez.
class SheetProtection {
public:
    SheetProtection& setSheet(bool on = true) { enabled = on; return *this; }
    SheetProtection& setPassword(std::string_view password);

    // true: koruma açıkken kullanıcı bu işlemi yapabilir.
    bool allowFormatCells = false;
    bool allowFormatColumns = false;
    bool allowFormatRows = false;
    bool allowInsertColumns = false;
    bool allowInsertRows = false;
    bool allowInsertHyperlinks = false;
    bool allowDeleteColumns = false;
    bool allowDeleteRows = false;
    bool allowSort = false;
    bool allowAutoFilter = false;
    bool allowPivotTables = false;
    bool allowSelectLockedCells = true;
    bool allowSelectUnlockedCells = true;
    bool protectObjects = false;
    bool protectScenarios = false;

    bool enabled = false;
    std::string passwordHash;  ///< 16 bitlik eski özet, onaltılık
    /// SHA tabanlı yeni özet; dosyadan okunursa aynen geri yazılır.
    std::string algorithmName, hashValue, saltValue;
    int spinCount = 0;
};

/// Excel'in 16 bitlik şifre özeti ("83AF" biçiminde).
std::string hashPassword(std::string_view password);

// --- Hücreye bağlı nesneler ------------------------------------------------------------

struct Hyperlink {
    std::string url;       ///< "https://...", "mailto:..." ya da "sheet://'Sayfa 2'!A1"
    std::string tooltip = {};
    bool isInternal() const noexcept { return url.compare(0, 8, "sheet://") == 0; }
};

struct Comment {
    std::string author;
    RichText text;
    int width = 144;   ///< piksel
    int height = 79;
    bool visible = false;
    Color fillColor = Color::rgb(255, 255, 225);

    Comment() = default;
    explicit Comment(std::string body, std::string by = {}) : author(std::move(by)), text(std::move(body)) {}
};

struct DataValidation {
    enum class Type : std::uint8_t { None, Whole, Decimal, List, Date, Time, TextLength, Custom };
    enum class Operator : std::uint8_t {
        Between, NotBetween, Equal, NotEqual, Greater, Less, GreaterOrEqual, LessOrEqual
    };
    enum class ErrorStyle : std::uint8_t { Stop, Warning, Information };

    Type type = Type::None;
    Operator op = Operator::Between;
    ErrorStyle errorStyle = ErrorStyle::Stop;
    std::string formula1;  ///< liste için "\"Evet,Hayır\"" ya da "$A$1:$A$5"
    std::string formula2;
    bool allowBlank = true;
    bool showDropDown = true;
    bool showInputMessage = true;
    bool showErrorMessage = true;
    std::string errorTitle;
    std::string error;
    std::string promptTitle;
    std::string prompt;

    /// Açılır liste: DataValidation::list({"Evet", "Hayır"})
    static DataValidation list(const std::vector<std::string>& items);
    /// Seçenekleri hücrelerden alan liste: listFromRange("Ayarlar!$A$1:$A$20")
    static DataValidation listFromRange(std::string range);
    static DataValidation whole(long long from, long long to);
    static DataValidation decimal(double from, double to);
};

struct ConditionalRule {
    enum class Type : std::uint8_t {
        CellIs, Expression, ContainsText, NotContainsText, BeginsWith, EndsWith, ContainsBlanks,
        NotContainsBlanks, ContainsErrors, NotContainsErrors, DuplicateValues, UniqueValues,
        Top10, AboveAverage, ColorScale, DataBar, IconSet
    };
    using Operator = DataValidation::Operator;

    /// Renk ölçeği, veri çubuğu ve simge kümesindeki eşik: "min", "max", "num", "percent", "percentile", "formula"
    struct Threshold {
        std::string type;
        std::string value = {};
    };

    Type type = Type::Expression;
    Operator op = Operator::Equal;
    std::vector<std::string> formulas;
    std::string text;
    DifferentialStyle style;
    bool stopIfTrue = false;
    int priority = 0;  ///< 0: eklenme sırası
    // Top10 / AboveAverage
    int rank = 10;
    bool percent = false;
    bool bottom = false;
    bool aboveAverage = true;
    bool equalAverage = false;
    // ColorScale / DataBar / IconSet
    std::vector<Threshold> thresholds;
    std::vector<Color> colors;
    std::string iconSet = "3TrafficLights1";
    bool showValue = true;
    bool reverseIcons = false;

    static ConditionalRule cellIs(Operator op, std::string formula, DifferentialStyle style);
    static ConditionalRule between(std::string low, std::string high, DifferentialStyle style);
    static ConditionalRule expression(std::string formula, DifferentialStyle style);
    static ConditionalRule containsText(std::string text, DifferentialStyle style);
    static ConditionalRule colorScale(Color low, Color high);
    static ConditionalRule colorScale(Color low, Color middle, Color high);
    static ConditionalRule dataBar(Color color);
    static ConditionalRule icons(std::string iconSet);
};

struct ConditionalFormat {
    std::vector<CellRange> ranges;
    std::vector<ConditionalRule> rules;
};

class AutoFilter {
public:
    struct Condition {
        DataValidation::Operator op = DataValidation::Operator::Equal;
        std::string value;  ///< eşitlikte * ve ? joker karakter olarak kullanılabilir
    };
    /// Bir yılın, ayın, günün... tüm değerleri. Verilmeyen (-1) alanlar serbesttir.
    struct DateGroup {
        int year = 0, month = -1, day = -1, hour = -1, minute = -1, second = -1;
    };
    /// Sıralamadaki ilk ya da son N satır (ya da yüzde N).
    struct Top {
        double count = 10;
        bool percent = false;
        bool bottom = false;
    };
    /// Aynı anda yalnızca biri geçerlidir: top, dynamic, conditions ya da değer listesi.
    struct Column {
        std::vector<std::string> values;    ///< görünen değerler listesi
        std::vector<DateGroup> dateGroups;  ///< değer listesine ek olarak tarih grupları
        bool includeBlank = false;
        std::vector<Condition> conditions;  ///< en çok iki koşul
        bool matchAll = false;              ///< iki koşul VE ile bağlanır
        /// "today", "thisMonth", "lastYear", "M3", "Q1", "aboveAverage"... (ECMA-376 ST_DynamicFilterType)
        std::string dynamic;
        std::optional<Top> top;
        bool active() const noexcept {
            return !values.empty() || !dateGroups.empty() || includeBlank || !conditions.empty() || !dynamic.empty() || top;
        }
    };

    CellRange range;
    std::map<std::uint32_t, Column> columns;  ///< anahtar: sayfadaki sütun numarası

    Column& column(std::string_view letters) { return columns[columnIndex(letters)]; }
};

struct ProtectedRange {
    std::string name;
    std::vector<CellRange> ranges;
    std::string passwordHash = {};
};

enum class SheetState : std::uint8_t { Visible, Hidden, VeryHidden };
enum class SheetViewMode : std::uint8_t { Normal, PageBreakPreview, PageLayout };

// --- Sayfa ----------------------------------------------------------------------------------

class Worksheet {
public:
    /// Doğrudan kurmayın; Workbook::createSheet kullanın.
    Worksheet(Workbook& workbook, std::string title);
    Worksheet(const Worksheet&) = delete;
    Worksheet& operator=(const Worksheet&) = delete;

    Workbook& getWorkbook() const noexcept { return *workbook_; }
    const std::string& getTitle() const noexcept { return title_; }
    /// En çok 31 karakter; \ / ? * : [ ] içeremez. Formüllerdeki başvurular da güncellenir.
    Worksheet& setTitle(const std::string& title);

    // Hücreler. getCell olmayan hücreyi oluşturur, findCell oluşturmaz.
    Cell& getCell(std::string_view coordinate) { return getCell(CellAddress::parse(coordinate)); }
    Cell& getCell(std::uint32_t column, std::uint32_t row) { return getCell(CellAddress{column, row}); }
    Cell& getCell(CellAddress address);
    const Cell* findCell(CellAddress address) const noexcept { return cells_.find(address.column, address.row); }
    const Cell* findCell(std::string_view coordinate) const { return findCell(CellAddress::parse(coordinate)); }
    bool cellExists(std::string_view coordinate) const { return findCell(coordinate) != nullptr; }
    void removeCell(std::string_view coordinate);

    Worksheet& setCellValue(std::string_view coordinate, CellValue value);
    Worksheet& setCellValue(std::uint32_t column, std::uint32_t row, CellValue value);
    Worksheet& setCellValueExplicit(std::string_view coordinate, const CellValue& value, DataType type);
    /// Sonucu birden çok hücreye yayılan dizi formülü: setArrayFormula("C1:C3", "=A1:A3*B1:B3")
    Worksheet& setArrayFormula(std::string_view range, std::string formula);

    /// İki boyutlu veriyi start hücresinden başlayarak yazar. Boş (null) değerler atlanır.
    Worksheet& fromArray(const std::vector<std::vector<CellValue>>& rows, std::string_view start = "A1");
    /// calculate: formüllerin sonucu; format: hücrelerin ekranda görünen metni
    CellArray rangeToArray(std::string_view range, bool calculate = true, bool format = false) const;
    CellArray toArray(bool calculate = true, bool format = false) const;

    /// Dolu satırları, satır içinde dolu hücreleri sırayla gezer:
    /// for (const auto& row : sheet.rows()) for (const Cell& cell : row) ...
    class RowView;
    class RowRange;
    RowRange rows() const;
    /// Yalnızca verilen satırlar arası (ikisi de dahil).
    RowRange rows(std::uint32_t first, std::uint32_t last) const;
    std::size_t getCellCount() const noexcept { return cells_.size(); }

    std::uint32_t getHighestRow() const noexcept;
    std::uint32_t getHighestColumnIndex() const noexcept;
    std::string getHighestColumn() const { return columnLetter(getHighestColumnIndex()); }
    /// İçeriği kapsayan aralık; sayfa boşsa "A1".
    CellRange calculateWorksheetDimension() const;

    // Stiller
    StyleEditor getStyle(std::string_view ranges);
    StyleEditor getStyle(std::uint32_t column, std::uint32_t row);
    StyleEditor getStyle(std::vector<CellRange> ranges);
    Worksheet& duplicateStyle(const Style& style, std::string_view ranges);
    /// Hücre yoksa satırın, o da yoksa sütunun stiline düşer.
    std::uint32_t getEffectiveStyleIndex(CellAddress address) const;

    // Satır ve sütunlar
    ColumnDimension& getColumnDimension(std::string_view letters) { return columnDimensions_[columnIndex(letters)]; }
    ColumnDimension& getColumnDimension(std::uint32_t column);
    RowDimension& getRowDimension(std::uint32_t row);
    const std::map<std::uint32_t, ColumnDimension>& getColumnDimensions() const noexcept { return columnDimensions_; }
    const std::map<std::uint32_t, RowDimension>& getRowDimensions() const noexcept { return rowDimensions_; }
    /// autoSize işaretli sütunların genişliğini içerikten tahmin eder (yazıcılar kendisi çağırır).
    void calculateColumnWidths();
    double defaultColumnWidth = -1;
    double defaultRowHeight = -1;

    // Yapı değişiklikleri: formüller, birleştirmeler, adlar ve nesneler birlikte kayar.
    Worksheet& insertNewRowBefore(std::uint32_t row, std::uint32_t count = 1);
    Worksheet& insertNewColumnBefore(std::string_view column, std::uint32_t count = 1);
    Worksheet& removeRow(std::uint32_t row, std::uint32_t count = 1);
    Worksheet& removeColumn(std::string_view column, std::uint32_t count = 1);

    /// Sol üst dışındaki hücrelerin değeri silinir (Excel'deki gibi).
    Worksheet& mergeCells(std::string_view range);
    Worksheet& unmergeCells(std::string_view range);
    const std::vector<CellRange>& getMergedCells() const noexcept { return merges_; }

    /// Verilen hücrenin üstündeki satırları ve solundaki sütunları dondurur.
    Worksheet& freezePane(std::string_view topLeftCell);
    Worksheet& unfreezePane() { freezePane_.reset(); return *this; }
    const std::optional<CellAddress>& getFreezePane() const noexcept { return freezePane_; }

    // Bağlı nesneler
    Worksheet& setHyperlink(std::string_view coordinate, Hyperlink link);
    const std::map<CellAddress, Hyperlink>& getHyperlinks() const noexcept { return hyperlinks_; }
    Comment& getComment(std::string_view coordinate) { return comments_[CellAddress::parse(coordinate)]; }
    void removeComment(std::string_view coordinate) { comments_.erase(CellAddress::parse(coordinate)); }
    std::map<CellAddress, Comment>& getComments() noexcept { return comments_; }
    const std::map<CellAddress, Comment>& getComments() const noexcept { return comments_; }

    Worksheet& addDataValidation(std::string_view ranges, DataValidation validation);
    std::vector<std::pair<std::vector<CellRange>, DataValidation>>& getDataValidations() noexcept { return validations_; }
    const std::vector<std::pair<std::vector<CellRange>, DataValidation>>& getDataValidations() const noexcept { return validations_; }

    Worksheet& addConditionalRule(std::string_view ranges, ConditionalRule rule);
    std::vector<ConditionalFormat>& getConditionalFormats() noexcept { return conditionalFormats_; }
    const std::vector<ConditionalFormat>& getConditionalFormats() const noexcept { return conditionalFormats_; }

    AutoFilter& setAutoFilter(std::string_view range);
    std::optional<AutoFilter>& getAutoFilter() noexcept { return autoFilter_; }
    const std::optional<AutoFilter>& getAutoFilter() const noexcept { return autoFilter_; }
    /// Süzgece uymayan satırları gizler (Excel bunu dosyayı açınca kendisi yapmaz).
    void applyAutoFilter();

    Drawing& addDrawing(Drawing drawing);
    std::deque<Drawing>& getDrawings() noexcept { return drawings_; }
    const std::deque<Drawing>& getDrawings() const noexcept { return drawings_; }
    Chart& addChart(Chart chart);
    std::deque<Chart>& getCharts() noexcept { return charts_; }
    const std::deque<Chart>& getCharts() const noexcept { return charts_; }

    Worksheet& addRowBreak(std::uint32_t afterRow);
    Worksheet& addColumnBreak(std::string_view afterColumn);

    PageSetup& getPageSetup() noexcept { return pageSetup_; }
    const PageSetup& getPageSetup() const noexcept { return pageSetup_; }
    PageMargins& getPageMargins() noexcept { return pageMargins_; }
    const PageMargins& getPageMargins() const noexcept { return pageMargins_; }
    HeaderFooter& getHeaderFooter() noexcept { return headerFooter_; }
    const HeaderFooter& getHeaderFooter() const noexcept { return headerFooter_; }
    SheetProtection& getProtection() noexcept { return protection_; }
    const SheetProtection& getProtection() const noexcept { return protection_; }

    // Görünüm
    Worksheet& setSheetState(SheetState state);
    SheetState getSheetState() const noexcept { return state_; }
    Worksheet& setSelectedCells(std::string_view range) { selection = CellRange::parse(range); return *this; }
    Worksheet& setShowGridlines(bool on) { showGridlines = on; return *this; }

    std::optional<Color> tabColor;
    CellRange selection;
    bool showGridlines = true;
    bool showHeadings = true;
    bool showZeros = true;
    bool rightToLeft = false;
    int zoomScale = 100;
    SheetViewMode viewMode = SheetViewMode::Normal;
    bool summaryBelow = true;  ///< gruplamada özet satırı altta mı
    bool summaryRight = true;
    std::vector<ProtectedRange> protectedRanges;
    std::vector<std::uint32_t> rowBreaks;
    std::vector<std::uint32_t> columnBreaks;

    /// Sonucu birden çok hücreye yayılan dizi formüllerinin alanları.
    const std::vector<CellRange>& getArrayFormulaRanges() const noexcept { return arrayRanges_.items(); }
    /// Hücre böyle bir alanın içindeyse o alan, değilse nullptr.
    const CellRange* getArrayFormulaRange(CellAddress address) const noexcept;

private:
    friend class Workbook;
    friend class Cell;
    friend struct detail::Access;

    void touch() noexcept;
    void restructure(bool rows, std::uint32_t at, std::uint32_t count, bool insert);
    void modifyStyles(const std::vector<CellRange>& ranges,
                      const std::function<void(Style&, unsigned edges)>& change);
    void copyFrom(const Worksheet& source);

    class RangeStyleTarget;

    Workbook* workbook_;
    std::string title_;
    SheetState state_ = SheetState::Visible;
    detail::CellStore cells_;
    std::map<std::uint32_t, ColumnDimension> columnDimensions_;
    std::map<std::uint32_t, RowDimension> rowDimensions_;
    std::vector<CellRange> merges_;
    detail::RangeSet mergeIndex_;     ///< mergeCells'in çakışma denetimi için; merges_ başka yoldan değişince boşaltılır
    bool mergeIndexReady_ = false;
    detail::RangeSet arrayRanges_;
    std::optional<CellAddress> freezePane_;
    std::map<CellAddress, Hyperlink> hyperlinks_;
    std::map<CellAddress, Comment> comments_;
    std::vector<std::pair<std::vector<CellRange>, DataValidation>> validations_;
    std::vector<ConditionalFormat> conditionalFormats_;
    std::optional<AutoFilter> autoFilter_;
    std::deque<Drawing> drawings_;
    std::deque<Chart> charts_;
    PageSetup pageSetup_;
    PageMargins pageMargins_;
    HeaderFooter headerFooter_;
    SheetProtection protection_;
};

/// Bir satırın dolu hücreleri.
class Worksheet::RowView {
public:
    class iterator {
    public:
        explicit iterator(const detail::CellStore::Slot* slot) noexcept : slot_(slot) {}
        Cell& operator*() const noexcept { return *slot_->cell; }
        Cell* operator->() const noexcept { return slot_->cell; }
        iterator& operator++() noexcept { ++slot_; return *this; }
        bool operator!=(const iterator& other) const noexcept { return slot_ != other.slot_; }
        bool operator==(const iterator& other) const noexcept { return slot_ == other.slot_; }

    private:
        const detail::CellStore::Slot* slot_;
    };

    RowView(std::uint32_t index, const detail::CellStore::Row& row) noexcept : index_(index), row_(&row) {}
    std::uint32_t getRowIndex() const noexcept { return index_; }
    std::size_t size() const noexcept { return row_->size(); }
    iterator begin() const noexcept { return iterator(row_->data()); }
    iterator end() const noexcept { return iterator(row_->data() + row_->size()); }
    /// Verilen sütundan başlayan ilk dolu hücre.
    iterator from(std::uint32_t column) const noexcept {
        const auto slot = std::lower_bound(row_->begin(), row_->end(), column,
                                           [](const auto& s, std::uint32_t c) { return s.column < c; });
        return iterator(row_->data() + (slot - row_->begin()));
    }

private:
    std::uint32_t index_;
    const detail::CellStore::Row* row_;
};

class Worksheet::RowRange {
public:
    class iterator {
    public:
        explicit iterator(detail::CellStore::Rows::const_iterator it) noexcept : it_(it) {}
        RowView operator*() const noexcept { return RowView(it_->first, it_->second); }
        iterator& operator++() noexcept { ++it_; return *this; }
        bool operator!=(const iterator& other) const noexcept { return it_ != other.it_; }
        bool operator==(const iterator& other) const noexcept { return it_ == other.it_; }

    private:
        detail::CellStore::Rows::const_iterator it_;
    };

    RowRange(detail::CellStore::Rows::const_iterator first, detail::CellStore::Rows::const_iterator last) noexcept
        : first_(first), last_(last) {}
    iterator begin() const noexcept { return iterator(first_); }
    iterator end() const noexcept { return iterator(last_); }

private:
    detail::CellStore::Rows::const_iterator first_;
    detail::CellStore::Rows::const_iterator last_;
};

inline Worksheet::RowRange Worksheet::rows() const { return {cells_.rows().begin(), cells_.rows().end()}; }

inline Worksheet::RowRange Worksheet::rows(std::uint32_t first, std::uint32_t last) const {
    return {cells_.rows().lower_bound(first), cells_.rows().upper_bound(last)};
}

}  // namespace sharpexcel
