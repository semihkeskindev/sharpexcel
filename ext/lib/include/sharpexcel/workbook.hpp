// Çalışma kitabı: sayfalar, stil havuzu, tanımlı adlar ve belge özellikleri.
#pragma once

#include <cstdint>
#include <ctime>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include "sharpexcel/number_format.hpp"
#include "sharpexcel/style.hpp"
#include "sharpexcel/worksheet.hpp"

namespace sharpexcel {

class Calculation;

/// Tarih türündeki özel belge özelliği (UTC zaman damgası).
struct DateProperty {
    std::time_t timestamp = 0;
};

class DocumentProperties {
public:
    using CustomValue = std::variant<std::string, double, bool, DateProperty>;

    DocumentProperties& setCreator(std::string v) { creator = std::move(v); return *this; }
    DocumentProperties& setLastModifiedBy(std::string v) { lastModifiedBy = std::move(v); return *this; }
    DocumentProperties& setTitle(std::string v) { title = std::move(v); return *this; }
    DocumentProperties& setSubject(std::string v) { subject = std::move(v); return *this; }
    DocumentProperties& setDescription(std::string v) { description = std::move(v); return *this; }
    DocumentProperties& setKeywords(std::string v) { keywords = std::move(v); return *this; }
    DocumentProperties& setCategory(std::string v) { category = std::move(v); return *this; }
    DocumentProperties& setCompany(std::string v) { company = std::move(v); return *this; }
    DocumentProperties& setManager(std::string v) { manager = std::move(v); return *this; }
    DocumentProperties& setCustomProperty(const std::string& name, CustomValue value) {
        custom[name] = std::move(value);
        return *this;
    }

    std::string creator, lastModifiedBy, title, subject, description, keywords, category, company, manager;
    std::time_t created = std::time(nullptr);
    std::time_t modified = std::time(nullptr);
    std::map<std::string, CustomValue> custom;
};

/// Tanımlı ad: tek hücre, aralık, sabit ya da formül olabilir.
struct DefinedName {
    std::string name;
    std::string formula;               ///< "Veri!$A$1:$A$10" ya da "0.2" ("=" olmadan)
    const Worksheet* scope = nullptr;  ///< nullptr: tüm kitapta geçerli
    bool hidden = false;
    std::string comment = {};
};

struct WorkbookSecurity {
    bool lockStructure = false;
    bool lockWindows = false;
    std::string passwordHash;

    WorkbookSecurity& setPassword(std::string_view password) { passwordHash = hashPassword(password); return *this; }
};

/// Dosyadan okunan tema. xml boşsa yazarken varsayılan Office renkleri kullanılır.
struct Theme {
    std::string xml;
    std::array<std::uint32_t, 12> colors;
    Theme();
};

namespace detail {
/// Başka bir kitaba bağlantı (xl/externalLinks). İçeriği yorumlanmaz, xlsx'e aynen geri yazılır.
struct ExternalLink {
    std::string xml, relations;
};
}  // namespace detail

class Workbook {
public:
    /// Tek boş sayfayla başlar ("Sheet1").
    Workbook();
    ~Workbook();
    Workbook(const Workbook&) = delete;
    Workbook& operator=(const Workbook&) = delete;

    // Sayfalar (dizinler 0'dan başlar)
    Worksheet& getActiveSheet();
    std::size_t getActiveSheetIndex() const noexcept { return active_; }
    Worksheet& setActiveSheetIndex(std::size_t index);
    Worksheet& setActiveSheetIndexByName(std::string_view title);
    /// title boşsa sıradaki "SheetN" adı, index -1 ise sona eklenir.
    Worksheet& createSheet(std::string title = {}, int index = -1);
    /// Aynı kitap içinde ya da başka kitaptan sayfa kopyalar; stiller taşınır.
    Worksheet& copySheet(const Worksheet& source, std::string title = {}, int index = -1);
    void removeSheetByIndex(std::size_t index);
    void moveSheet(std::size_t from, std::size_t to);
    std::size_t getSheetCount() const noexcept { return sheets_.size(); }
    Worksheet& getSheet(std::size_t index);
    const Worksheet& getSheet(std::size_t index) const;
    Worksheet* getSheetByName(std::string_view title);
    const Worksheet* getSheetByName(std::string_view title) const;
    std::size_t getIndex(const Worksheet& sheet) const;
    std::vector<std::string> getSheetNames() const;

    DocumentProperties& getProperties() noexcept { return properties_; }
    const DocumentProperties& getProperties() const noexcept { return properties_; }
    WorkbookSecurity& getSecurity() noexcept { return security_; }
    const WorkbookSecurity& getSecurity() const noexcept { return security_; }

    /// addNamedRange("KDV", sheet, "B1"): formüllerde =A1*KDV olarak kullanılır.
    void addNamedRange(const std::string& name, const Worksheet& sheet, std::string_view range, bool sheetScope = false);
    void addDefinedName(DefinedName name);
    /// scope verilirse önce o sayfaya özel adlara, sonra genel adlara bakar.
    const DefinedName* getDefinedName(std::string_view name, const Worksheet* scope = nullptr) const;
    void removeDefinedName(std::string_view name, const Worksheet* scope = nullptr);
    const std::vector<DefinedName>& getDefinedNames() const noexcept { return names_; }

    /// Stili verilmemiş tüm hücreleri etkiler: getDefaultStyle().getFont().setName("Arial")
    StyleEditor getDefaultStyle();
    /// Stili havuza ekler, aynısı varsa onun numarasını döndürür.
    std::uint32_t addStyle(const Style& style);
    const Style& getStyleByIndex(std::uint32_t index) const;
    std::size_t getStyleCount() const noexcept { return styles_.size(); }

    Calculation& getCalculation() noexcept { return *calculation_; }

    /// getFormattedValue, TEXT(), CSV ve HTML çıktısındaki ayraçlar, ay adları, DOĞRU/YANLIŞ
    /// ve hata adları: "tr", "en", "de", "fr", "es", "it". Dosyada saklanan değerler değişmez.
    Workbook& setLocale(std::string_view language);
    FormatOptions& getFormatOptions() noexcept { return formatOptions_; }
    const FormatOptions& getFormatOptions() const noexcept { return formatOptions_; }
    bool isDate1904() const noexcept { return formatOptions_.date1904; }
    Workbook& setDate1904(bool on);

    Workbook& setValueBinder(std::shared_ptr<const ValueBinder> binder);
    const ValueBinder& getValueBinder() const noexcept { return *binder_; }

    Theme theme;

    /// Her değişiklikte artar; hesaplama önbelleğinin geçerliliğini belirler.
    std::uint64_t revision() const noexcept { return revision_; }
    void touch() noexcept { ++revision_; }

private:
    friend class Worksheet;
    friend struct detail::Access;
    std::string uniqueTitle(std::string title) const;
    void rewriteFormulas(const std::function<std::string(const std::string& formula, const Worksheet* owner)>& f);

    static std::string titleKey(std::string_view title);

    class DefaultStyleTarget;
    using NameIndex = std::multimap<std::string, std::size_t>;
    NameIndex::iterator findName(const std::string& key, const Worksheet* scope);
    template <class F>
    void eraseNames(F&& unwanted);

    std::vector<std::unique_ptr<Worksheet>> sheets_;
    std::map<std::string, Worksheet*> titles_;  ///< harf duyarsız ad → sayfa
    std::size_t active_ = 0;
    std::deque<Style> styles_;
    std::unordered_multimap<std::size_t, std::uint32_t> styleIndex_;
    std::vector<DefinedName> names_;
    std::multimap<std::string, std::size_t> nameIndex_;  ///< küçük harfli ad → names_ içindeki yeri
    std::vector<detail::ExternalLink> externalLinks_;
    DocumentProperties properties_;
    WorkbookSecurity security_;
    FormatOptions formatOptions_;
    std::shared_ptr<const ValueBinder> binder_;
    std::uint64_t revision_ = 1;
    std::unique_ptr<Calculation> calculation_;
};

}  // namespace sharpexcel
