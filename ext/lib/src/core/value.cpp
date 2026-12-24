#include "sharpexcel/value.hpp"

#include <cmath>
#include <type_traits>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel {

namespace {
constexpr std::string_view kErrorTexts[] = {"#NULL!", "#DIV/0!", "#VALUE!", "#REF!", "#NAME?", "#NUM!", "#N/A"};
}

std::string_view errorText(ErrorCode code) noexcept { return kErrorTexts[static_cast<std::size_t>(code)]; }

std::optional<ErrorCode> parseErrorText(std::string_view text) noexcept {
    for (std::size_t i = 0; i < std::size(kErrorTexts); ++i) {
        if (text::iequals(text, kErrorTexts[i])) return static_cast<ErrorCode>(i);
    }
    return std::nullopt;
}

RichText& RichText::addText(std::string text) {
    if (text.empty()) return *this;
    if (!runs_.empty() && !runs_.back().font) runs_.back().text += text;  // unformatted runs are merged
    else runs_.push_back({std::move(text), std::nullopt});
    return *this;
}

Font& RichText::addRun(std::string text, Font font) {
    runs_.push_back({std::move(text), std::move(font)});
    return *runs_.back().font;
}

std::string RichText::plainText() const {
    std::string out;
    for (const Run& run : runs_) out += run.text;
    return out;
}

bool operator==(const RichText& a, const RichText& b) noexcept {
    if (a.runs_.size() != b.runs_.size()) return false;
    for (std::size_t i = 0; i < a.runs_.size(); ++i) {
        if (a.runs_[i].text != b.runs_[i].text || a.runs_[i].font != b.runs_[i].font) return false;
    }
    return true;
}

CellValue::CellValue(double number, NumberTag) {
    // An Excel cell cannot hold NaN or infinity.
    if (std::isfinite(number)) data_ = number;
    else data_ = ErrorCode::Num;
}

CellValue::CellValue(const Formula::Result& result) {
    std::visit(
        [this](const auto& v) {
            if constexpr (std::is_same_v<std::decay_t<decltype(v)>, std::string>)
                data_ = std::make_shared<const std::string>(v);
            else data_ = v;
        },
        result);
}

double CellValue::number() const {
    if (const double* v = std::get_if<double>(&data_)) return *v;
    throw Exception("Cell value is not a number");
}

bool CellValue::boolean() const {
    if (const bool* v = std::get_if<bool>(&data_)) return *v;
    throw Exception("Cell value is not a boolean");
}

const SharedText& CellValue::sharedText() const {
    static const SharedText kEmpty = std::make_shared<const std::string>();
    if (const SharedText* v = std::get_if<SharedText>(&data_))
        return *v ? *v : kEmpty;  // empty if its content has been moved out
    throw Exception("Cell value is not a string");
}
const std::string& CellValue::string() const { return *sharedText(); }

ErrorCode CellValue::error() const {
    if (const ErrorCode* v = std::get_if<ErrorCode>(&data_)) return *v;
    throw Exception("Cell value is not an error");
}

const RichText& CellValue::richText() const {
    if (const auto* v = std::get_if<std::shared_ptr<const RichText>>(&data_)) return **v;
    throw Exception("Cell value is not rich text");
}

const Formula& CellValue::formula() const {
    if (const auto* v = std::get_if<std::shared_ptr<const Formula>>(&data_)) return **v;
    throw Exception("Cell value is not a formula");
}

double CellValue::toNumber(double fallback) const noexcept {
    switch (type()) {
        case DataType::Number: return *std::get_if<double>(&data_);
        case DataType::Boolean: return *std::get_if<bool>(&data_) ? 1 : 0;
        case DataType::String: {
            const SharedText& v = *std::get_if<SharedText>(&data_);
            return v ? text::parseNumber(text::trim(*v)).value_or(fallback) : fallback;
        }
        case DataType::Formula: {
            const Formula& f = **std::get_if<std::shared_ptr<const Formula>>(&data_);
            if (const double* v = std::get_if<double>(&f.cached)) return *v;
            return fallback;
        }
        default: return fallback;
    }
}

std::string CellValue::toString() const {
    switch (type()) {
        case DataType::Null: break;
        case DataType::Number: return text::numberToText(number());
        case DataType::Boolean: return boolean() ? "TRUE" : "FALSE";
        case DataType::String: return string();
        case DataType::Error: return std::string(errorText(error()));
        case DataType::RichText: return richText().plainText();
        case DataType::Formula: return "=" + formula().text;
    }
    return "";
}

bool operator==(const CellValue& a, const CellValue& b) noexcept {
    if (a.data_.index() != b.data_.index()) return false;
    if (a.isRichText())
        return *std::get_if<std::shared_ptr<const RichText>>(&a.data_)->get() ==
            *std::get_if<std::shared_ptr<const RichText>>(&b.data_)->get();
    if (a.isString()) {
        const SharedText& x = *std::get_if<SharedText>(&a.data_);
        const SharedText& y = *std::get_if<SharedText>(&b.data_);
        return x == y ||
            (x ? std::string_view(*x) : std::string_view()) == (y ? std::string_view(*y) : std::string_view());
    }
    if (a.isFormula()) {
        const Formula& x = **std::get_if<std::shared_ptr<const Formula>>(&a.data_);
        const Formula& y = **std::get_if<std::shared_ptr<const Formula>>(&b.data_);
        return x.text == y.text && x.arrayRange == y.arrayRange;
    }
    return a.data_ == b.data_;
}

}  // namespace sharpexcel
