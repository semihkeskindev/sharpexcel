#include "sharpexcel/workbook.hpp"

#include <algorithm>

#include "core/palette.hpp"
#include "formula/lexer.hpp"
#include "formula/rewrite.hpp"
#include "sharpexcel/calculation.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel {

Theme::Theme() { std::copy(std::begin(detail::kOfficeTheme), std::end(detail::kOfficeTheme), colors.begin()); }

Workbook::Workbook() : binder_(std::make_shared<ValueBinder>()), calculation_(std::make_unique<Calculation>(*this)) {
    addStyle(Style());
    createSheet();
}

Workbook::~Workbook() = default;

// --- Sheets ----------------------------------------------------------------------------

Worksheet& Workbook::getActiveSheet() {
    if (sheets_.empty()) throw Exception("Workbook has no sheets");
    return *sheets_[active_];
}

Worksheet& Workbook::setActiveSheetIndex(std::size_t index) {
    getSheet(index);
    active_ = index;
    return *sheets_[index];
}

Worksheet& Workbook::setActiveSheetIndexByName(std::string_view title) {
    const Worksheet* sheet = getSheetByName(title);
    if (!sheet) throw Exception("Sheet not found: '" + std::string(title) + "'");
    return setActiveSheetIndex(getIndex(*sheet));
}

std::string Workbook::uniqueTitle(std::string title) const {
    if (!getSheetByName(title)) return title;
    for (int n = 2;; ++n) {
        const std::string suffix = " (" + std::to_string(n) + ")";
        std::u32string base = text::toUtf32(title);
        if (base.size() + suffix.size() > 31) base.resize(31 - suffix.size());
        const std::string candidate = text::fromUtf32(base) + suffix;
        if (!getSheetByName(candidate)) return candidate;
    }
}

Worksheet& Workbook::createSheet(std::string title, int index) {
    if (title.empty()) {
        std::size_t n = sheets_.size() + 1;
        do title = "Sheet" + std::to_string(n++);
        while (getSheetByName(title));
    }
    auto sheet = std::make_unique<Worksheet>(*this, "");
    sheet->setTitle(title);
    Worksheet& result = *sheet;
    const std::size_t at = index < 0 ? sheets_.size() : std::min(static_cast<std::size_t>(index), sheets_.size());
    sheets_.reserve(sheets_.size() + 1);
    titles_.emplace(titleKey(title), &result);
    sheets_.insert(
        sheets_.begin() + static_cast<std::ptrdiff_t>(at), std::move(sheet));  // space is reserved, does not throw
    if (sheets_.size() > 1 && at <= active_) ++active_;
    touch();
    return result;
}

Worksheet& Workbook::copySheet(const Worksheet& source, std::string title, int index) {
    if (title.empty()) title = uniqueTitle(source.getTitle());
    const std::size_t active = active_;
    Worksheet& copy = createSheet(std::move(title), index);
    try {
        copy.copyFrom(source);
    } catch (...) {
        for (auto it = titles_.begin(); it != titles_.end(); ++it) {
            if (it->second != &copy) continue;
            titles_.erase(it);
            break;
        }
        sheets_.erase(
            sheets_.begin() + static_cast<std::ptrdiff_t>(getIndex(copy)));  // do not leave a partial copy behind
        active_ = active;
        throw;
    }
    return copy;
}

void Workbook::removeSheetByIndex(std::size_t index) {
    const Worksheet& sheet = getSheet(index);
    if (sheets_.size() == 1) throw Exception("A workbook must contain at least one sheet");
    const std::string title = sheet.getTitle();
    eraseNames([&](const DefinedName& n) { return n.scope == &sheet; });
    titles_.erase(titleKey(title));
    sheets_.erase(sheets_.begin() + static_cast<std::ptrdiff_t>(index));
    if (active_ > index || active_ >= sheets_.size()) --active_;
    rewriteFormulas([&](const std::string& formula, const Worksheet*) { return formula::removeSheet(formula, title); });
    touch();
}

void Workbook::moveSheet(std::size_t from, std::size_t to) {
    getSheet(from);
    getSheet(to);
    const Worksheet* active = sheets_[active_].get();
    auto sheet = std::move(sheets_[from]);
    sheets_.erase(sheets_.begin() + static_cast<std::ptrdiff_t>(from));
    sheets_.insert(sheets_.begin() + static_cast<std::ptrdiff_t>(to), std::move(sheet));
    active_ = getIndex(*active);
    touch();
}

const Worksheet& Workbook::getSheet(std::size_t index) const {
    if (index >= sheets_.size())
        throw Exception("Sheet index out of range: " + std::to_string(index) + " (workbook has " +
            std::to_string(sheets_.size()) + " sheets)");
    return *sheets_[index];
}

Worksheet& Workbook::getSheet(std::size_t index) {
    return const_cast<Worksheet&>(static_cast<const Workbook*>(this)->getSheet(index));
}

const Worksheet* Workbook::getSheetByName(std::string_view title) const {
    const auto it = titles_.find(titleKey(title));
    return it == titles_.end() ? nullptr : it->second;
}

/// The length is part of the key too: "İ" becomes "i" in lower case, yet the two are different names.
std::string Workbook::titleKey(std::string_view title) {
    return text::lower(title) + '/' + std::to_string(title.size());
}

Worksheet* Workbook::getSheetByName(std::string_view title) {
    return const_cast<Worksheet*>(static_cast<const Workbook*>(this)->getSheetByName(title));
}

std::size_t Workbook::getIndex(const Worksheet& sheet) const {
    for (std::size_t i = 0; i < sheets_.size(); ++i) {
        if (sheets_[i].get() == &sheet) return i;
    }
    throw Exception("Sheet does not belong to this workbook");
}

std::vector<std::string> Workbook::getSheetNames() const {
    std::vector<std::string> names;
    for (const auto& sheet : sheets_) names.push_back(sheet->getTitle());
    return names;
}

// --- Defined names -------------------------------------------------------------------------

namespace {

void checkName(const std::string& name) {
    bool valid = !name.empty() && name.size() <= 255;
    for (std::size_t i = 0; i < name.size() && valid; ++i) {
        const char c = name[i];
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '\\' ||
            static_cast<unsigned char>(c) >= 0x80;
        valid = letter || (i > 0 && (text::isDigit(c) || c == '.' || c == '?'));
    }
    formula::CellRef ref;
    if (valid && formula::parseCellRef(name, ref) && ref.row != 0) valid = false;  // "A1" cannot be a name
    if (text::startsWith(name, "_xlnm.")) valid = false;  // reserved for built-in names such as the print area
    if (valid && name.size() == 1 && std::string_view("RrCc").find(name[0]) != std::string_view::npos) valid = false;
    if (!valid) throw Exception("Invalid defined name: '" + name + "'");
}

}  // namespace

void Workbook::addNamedRange(const std::string& name, const Worksheet& sheet, std::string_view range, bool sheetScope) {
    getIndex(sheet);
    std::string formula;
    for (const CellRange& part : parseRangeList(range)) {
        if (!formula.empty()) formula += ',';
        formula += quoteSheetName(sheet.getTitle()) + "!" + part.toAbsolute();
    }
    addDefinedName({name, formula, sheetScope ? &sheet : nullptr});
}

void Workbook::addDefinedName(DefinedName name) {
    checkName(name.name);
    if (!name.formula.empty() && name.formula.front() == '=') name.formula.erase(0, 1);
    if (name.scope) getIndex(*name.scope);
    const std::string key = text::lower(name.name);
    if (const auto it = findName(key, name.scope); it != nameIndex_.end()) {
        names_[it->second] = std::move(name);
    } else {
        const auto added = nameIndex_.emplace(key, names_.size());
        try {
            names_.push_back(std::move(name));
        } catch (...) {
            nameIndex_.erase(added);
            throw;
        }
    }
    touch();
}

Workbook::NameIndex::iterator Workbook::findName(const std::string& key, const Worksheet* scope) {
    const auto [first, last] = nameIndex_.equal_range(key);
    const auto it = std::find_if(first, last, [&](const auto& entry) { return names_[entry.second].scope == scope; });
    return it == last ? nameIndex_.end() : it;
}

template <class F>
void Workbook::eraseNames(F&& unwanted) {
    std::vector<DefinedName> rest;
    NameIndex index;
    rest.reserve(names_.size());
    for (const DefinedName& name : names_) {
        if (unwanted(name)) continue;
        index.emplace(text::lower(name.name), rest.size());
        rest.push_back(name);
    }
    names_.swap(rest);
    nameIndex_.swap(index);
}

void Workbook::touch(const Cell& cell) noexcept {
    if (!calculation_->forget(cell)) ++revision_;
}

void Workbook::touchRows() noexcept {
    if (calculation_->dependsOnRows()) ++revision_;
}

const DefinedName* Workbook::getDefinedName(std::string_view name, const Worksheet* scope) const {
    const DefinedName* global = nullptr;
    const auto [first, last] = nameIndex_.equal_range(text::lower(name));
    for (auto it = first; it != last; ++it) {
        const DefinedName& n = names_[it->second];
        if (n.scope && n.scope == scope) return &n;
        if (!n.scope) global = &n;
    }
    return global;
}

void Workbook::removeDefinedName(std::string_view name, const Worksheet* scope) {
    const auto it = findName(text::lower(name), scope);
    if (it == nameIndex_.end()) return;
    const std::size_t position = it->second;
    eraseNames([&](const DefinedName& n) { return &n == &names_[position]; });
    touch();
}

void Workbook::rewriteFormulas(const std::function<std::string(const std::string&, const Worksheet*)>& f) {
    const auto update = [&](std::string& formula, const Worksheet* owner) {
        if (!formula.empty()) formula = f(formula, owner);
    };
    for (const auto& sheet : sheets_) {
        for (const auto& [index, row] : sheet->cells_.rows()) {
            for (const auto& slot : row) {
                if (!slot.cell->value_.isFormula()) continue;
                const Formula& old = slot.cell->value_.formula();
                std::string changed = f(old.text, sheet.get());
                if (changed == old.text) continue;
                Formula formula = old;
                formula.text = std::move(changed);
                slot.cell->value_ = CellValue(std::move(formula));
            }
        }
        for (auto& [ranges, validation] : sheet->validations_) {
            update(validation.formula1, sheet.get());
            update(validation.formula2, sheet.get());
        }
        for (ConditionalFormat& format : sheet->conditionalFormats_) {
            for (ConditionalRule& rule : format.rules) {
                for (std::string& formula : rule.formulas) update(formula, sheet.get());
            }
        }
        for (Chart& chart : sheet->charts_) {
            for (ChartSeries& series : chart.series) {
                if (series.name.find('!') != std::string::npos) update(series.name, sheet.get());
                update(series.categories, sheet.get());
                update(series.values, sheet.get());
            }
        }
        for (auto& [cell, link] : sheet->hyperlinks_) {
            if (!link.isInternal()) continue;
            std::string target = link.url.substr(8);
            update(target, sheet.get());
            if (target.find("#REF!") == std::string::npos) link.url = "sheet://" + target;
        }
    }
    for (DefinedName& name : names_) update(name.formula, name.scope);
}

// --- Styles ---------------------------------------------------------------------------------------

std::uint32_t Workbook::addStyle(const Style& style) {
    const std::size_t hash = style.hash();
    const auto [first, last] = styleIndex_.equal_range(hash);
    for (auto it = first; it != last; ++it) {
        if (styles_[it->second] == style) return it->second;
    }
    const auto index = static_cast<std::uint32_t>(styles_.size());
    styles_.push_back(style);
    styleIndex_.emplace(hash, index);
    return index;
}

const Style& Workbook::getStyleByIndex(std::uint32_t index) const {
    if (index >= styles_.size()) throw Exception("Style index out of range: " + std::to_string(index));
    return styles_[index];
}

class Workbook::DefaultStyleTarget : public detail::StyleTarget {
public:
    explicit DefaultStyleTarget(Workbook& workbook) : workbook_(workbook) {}
    const Style& current() const override { return workbook_.styles_.front(); }
    void modify(const std::function<void(Style&, unsigned)>& change) override {
        // Style 0 is changed in place; every cell that uses it is affected.
        Style& style = workbook_.styles_.front();
        const auto [first, last] = workbook_.styleIndex_.equal_range(style.hash());
        for (auto it = first; it != last; ++it) {
            if (it->second == 0) {
                workbook_.styleIndex_.erase(it);
                break;
            }
        }
        change(style, 0);
        workbook_.styleIndex_.emplace(style.hash(), 0);
    }

private:
    Workbook& workbook_;
};

StyleEditor Workbook::getDefaultStyle() { return StyleEditor(std::make_shared<DefaultStyleTarget>(*this)); }

// --- Settings -----------------------------------------------------------------------------------------

Workbook& Workbook::setLocale(std::string_view language) {
    const FormatOptions old = std::move(formatOptions_);
    formatOptions_ = FormatOptions::forLanguage(language);
    formatOptions_.date1904 = old.date1904;
    formatOptions_.phpStyle = old.phpStyle;
    touch();
    return *this;
}

Workbook& Workbook::setDate1904(bool on) {
    formatOptions_.date1904 = on;
    touch();
    return *this;
}

Workbook& Workbook::setValueBinder(std::shared_ptr<const ValueBinder> binder) {
    binder_ = binder ? std::move(binder) : std::make_shared<ValueBinder>();
    return *this;
}

}  // namespace sharpexcel
