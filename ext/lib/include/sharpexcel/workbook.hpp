// Workbook: sheets, style pool, defined names and document properties.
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

/// Custom document property of date type (UTC timestamp).
struct DateProperty {
    std::time_t timestamp = 0;
};

/// Custom document properties in the order in which they were added.
class CustomProperties {
public:
    using Value = std::variant<std::string, double, bool, DateProperty>;

    /// The property with this name; it is added if it does not exist yet.
    Value& operator[](const std::string& name) {
        const auto [position, added] = positions_.try_emplace(name, items_.size());
        if (added) items_.emplace_back(name, Value());
        return items_[position->second].second;
    }
    /// Throws std::out_of_range if there is no such property.
    const Value& at(const std::string& name) const { return items_[positions_.at(name)].second; }
    std::size_t size() const noexcept { return items_.size(); }
    bool empty() const noexcept { return items_.empty(); }
    auto begin() const noexcept { return items_.begin(); }
    auto end() const noexcept { return items_.end(); }

private:
    std::vector<std::pair<std::string, Value>> items_;
    std::unordered_map<std::string, std::size_t> positions_;
};

class DocumentProperties {
public:
    using CustomValue = CustomProperties::Value;

    DocumentProperties& setCreator(std::string v) {
        creator = std::move(v);
        return *this;
    }
    DocumentProperties& setLastModifiedBy(std::string v) {
        lastModifiedBy = std::move(v);
        return *this;
    }
    DocumentProperties& setTitle(std::string v) {
        title = std::move(v);
        return *this;
    }
    DocumentProperties& setSubject(std::string v) {
        subject = std::move(v);
        return *this;
    }
    DocumentProperties& setDescription(std::string v) {
        description = std::move(v);
        return *this;
    }
    DocumentProperties& setKeywords(std::string v) {
        keywords = std::move(v);
        return *this;
    }
    DocumentProperties& setCategory(std::string v) {
        category = std::move(v);
        return *this;
    }
    DocumentProperties& setCompany(std::string v) {
        company = std::move(v);
        return *this;
    }
    DocumentProperties& setManager(std::string v) {
        manager = std::move(v);
        return *this;
    }
    DocumentProperties& setCustomProperty(const std::string& name, CustomValue value) {
        custom[name] = std::move(value);
        return *this;
    }

    std::string creator, lastModifiedBy, title, subject, description, keywords, category, company, manager;
    std::time_t created = std::time(nullptr);
    std::time_t modified = std::time(nullptr);
    CustomProperties custom;
};

/// Defined name: can be a single cell, a range, a constant or a formula.
struct DefinedName {
    std::string name;
    std::string formula;               ///< "Data!$A$1:$A$10" or "0.2" (without "=")
    const Worksheet* scope = nullptr;  ///< nullptr: valid in the whole workbook
    bool hidden = false;
    std::string comment = {};
};

struct WorkbookSecurity {
    bool lockStructure = false;
    bool lockWindows = false;
    std::string passwordHash;

    WorkbookSecurity& setPassword(std::string_view password) {
        passwordHash = hashPassword(password);
        return *this;
    }
};

/// Theme read from the file. If xml is empty, the default Office colors are written.
struct Theme {
    std::string xml;
    std::array<std::uint32_t, 12> colors;
    Theme();
};

namespace detail {
/// Link to another workbook (xl/externalLinks). Its content is not interpreted; it is written back to xlsx
/// unchanged.
struct ExternalLink {
    std::string xml, relations;
};
}  // namespace detail

class Workbook {
public:
    /// Starts with one empty sheet ("Sheet1").
    Workbook();
    ~Workbook();
    Workbook(const Workbook&) = delete;
    Workbook& operator=(const Workbook&) = delete;

    // Sheets (indexes start at 0)
    Worksheet& getActiveSheet();
    std::size_t getActiveSheetIndex() const noexcept { return active_; }
    Worksheet& setActiveSheetIndex(std::size_t index);
    Worksheet& setActiveSheetIndexByName(std::string_view title);
    /// If title is empty the next "SheetN" name is used; if index is -1 the sheet goes to the end.
    Worksheet& createSheet(std::string title = {}, int index = -1);
    /// Copies a sheet within the workbook or from another one, styles included.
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

    /// addNamedRange("VAT", sheet, "B1"): used in formulas as =A1*VAT.
    void addNamedRange(
        const std::string& name, const Worksheet& sheet, std::string_view range, bool sheetScope = false);
    void addDefinedName(DefinedName name);
    /// If scope is given, names local to that sheet are searched first, then the global ones.
    const DefinedName* getDefinedName(std::string_view name, const Worksheet* scope = nullptr) const;
    void removeDefinedName(std::string_view name, const Worksheet* scope = nullptr);
    const std::vector<DefinedName>& getDefinedNames() const noexcept { return names_; }

    /// Affects every cell without a style of its own: getDefaultStyle().getFont().setName("Arial")
    StyleEditor getDefaultStyle();
    /// Adds the style to the pool; if the same style exists, returns its number.
    std::uint32_t addStyle(const Style& style);
    const Style& getStyleByIndex(std::uint32_t index) const;
    std::size_t getStyleCount() const noexcept { return styles_.size(); }

    Calculation& getCalculation() noexcept { return *calculation_; }

    /// Separators, month names, TRUE/FALSE and error names used by getFormattedValue, TEXT(), CSV and HTML
    /// output: "en", "de", "fr", "es", "it", "tr". Values stored in files do not change.
    Workbook& setLocale(std::string_view language);
    FormatOptions& getFormatOptions() noexcept { return formatOptions_; }
    const FormatOptions& getFormatOptions() const noexcept { return formatOptions_; }
    bool isDate1904() const noexcept { return formatOptions_.date1904; }
    Workbook& setDate1904(bool on);

    Workbook& setValueBinder(std::shared_ptr<const ValueBinder> binder);
    const ValueBinder& getValueBinder() const noexcept { return *binder_; }

    Theme theme;

    /// Grows with every change; decides whether the calculation cache is still valid.
    std::uint64_t revision() const noexcept { return revision_; }
    void touch() noexcept { ++revision_; }
    /// The value of this cell has changed: results that cannot depend on it stay valid.
    void touch(const Cell& cell) noexcept;
    /// Rows may be hidden or shown, or the filter may change: results that leave out hidden rows are not valid any
    /// more.
    void touchRows() noexcept;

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
    std::map<std::string, Worksheet*> titles_;  ///< case-insensitive name → sheet
    std::size_t active_ = 0;
    std::deque<Style> styles_;
    std::unordered_multimap<std::size_t, std::uint32_t> styleIndex_;
    std::vector<DefinedName> names_;
    std::multimap<std::string, std::size_t> nameIndex_;  ///< lowercase name → position in names_
    std::vector<detail::ExternalLink> externalLinks_;
    DocumentProperties properties_;
    WorkbookSecurity security_;
    FormatOptions formatOptions_;
    std::shared_ptr<const ValueBinder> binder_;
    std::uint64_t revision_ = 1;
    std::unique_ptr<Calculation> calculation_;
};

}  // namespace sharpexcel
