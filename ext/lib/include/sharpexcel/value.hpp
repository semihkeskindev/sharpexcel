// Values that can be stored in a cell.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/style.hpp"

namespace sharpexcel {

enum class ErrorCode : std::uint8_t { Null, Div0, Value, Ref, Name, Num, NA };

/// ErrorCode::Div0 → "#DIV/0!"
std::string_view errorText(ErrorCode code) noexcept;
std::optional<ErrorCode> parseErrorText(std::string_view text) noexcept;

enum class DataType : std::uint8_t { Null, Number, Boolean, String, Error, RichText, Formula };

/// Text whose parts can have different fonts.
class RichText {
public:
    struct Run {
        std::string text;
        std::optional<Font> font;  ///< the cell's font is used if empty
    };

    RichText() = default;
    explicit RichText(std::string text) { addText(std::move(text)); }

    RichText& addText(std::string text);
    /// Appends a formatted run; the returned font can be changed later:
    /// rt.addRun("important").bold = true;
    Font& addRun(std::string text, Font font = {});

    const std::deque<Run>& runs() const noexcept { return runs_; }
    std::string plainText() const;
    bool empty() const noexcept { return runs_.empty(); }

    friend bool operator==(const RichText& a, const RichText& b) noexcept;

private:
    std::deque<Run> runs_;
};

class CellValue;

/// Immutable, shared text: thousands of cells showing the same text use a single copy.
using SharedText = std::shared_ptr<const std::string>;

/// Formula text (without "=") and the last result, read from the file or calculated.
struct Formula {
    using Result = std::variant<std::monostate, double, bool, std::string, ErrorCode>;

    Formula() = default;
    explicit Formula(std::string expression) : text(std::move(expression)) {
        if (!text.empty() && text.front() == '=') text.erase(0, 1);
    }

    std::string text;
    Result cached;
    std::optional<CellRange> arrayRange;  ///< the area covered, if it is an array formula {=...}
};

class CellValue {
public:
    CellValue() noexcept = default;
    CellValue(std::nullptr_t) noexcept {}
    template <class T, std::enable_if_t<std::is_arithmetic_v<T> && !std::is_same_v<T, bool>, int> = 0>
    CellValue(T number) : CellValue(static_cast<double>(number), NumberTag{}) {}
    CellValue(bool value) noexcept : data_(value) {}
    CellValue(const char* text) : CellValue(std::string(text ? text : "")) {}
    CellValue(std::string text) : data_(std::make_shared<const std::string>(std::move(text))) {}
    CellValue(std::string_view text) : CellValue(std::string(text)) {}
    CellValue(SharedText text) noexcept : data_(std::move(text)) {}
    CellValue(ErrorCode code) noexcept : data_(code) {}
    CellValue(RichText text) : data_(std::make_shared<const RichText>(std::move(text))) {}
    CellValue(Formula formula) : data_(std::make_shared<const Formula>(std::move(formula))) {}
    CellValue(const Formula::Result& result);

    DataType type() const noexcept { return static_cast<DataType>(data_.index()); }
    bool isNull() const noexcept { return type() == DataType::Null; }
    bool isNumber() const noexcept { return type() == DataType::Number; }
    bool isBoolean() const noexcept { return type() == DataType::Boolean; }
    bool isString() const noexcept { return type() == DataType::String; }
    bool isError() const noexcept { return type() == DataType::Error; }
    bool isRichText() const noexcept { return type() == DataType::RichText; }
    bool isFormula() const noexcept { return type() == DataType::Formula; }

    // Throws Exception if the type does not match; use toNumber()/toString() to convert.
    double number() const;
    bool boolean() const;
    const std::string& string() const;
    const SharedText& sharedText() const;
    ErrorCode error() const;
    const RichText& richText() const;
    const Formula& formula() const;

    /// Number, boolean or text containing a number; otherwise fallback.
    double toNumber(double fallback = 0) const noexcept;
    /// Unformatted text. "=..." for a formula.
    std::string toString() const;

    friend bool operator==(const CellValue& a, const CellValue& b) noexcept;
    friend bool operator!=(const CellValue& a, const CellValue& b) noexcept { return !(a == b); }

private:
    struct NumberTag {};
    CellValue(double number, NumberTag);

    std::variant<std::monostate, double, bool, SharedText, ErrorCode, std::shared_ptr<const RichText>,
                 std::shared_ptr<const Formula>>
        data_;
};

/// Two-dimensional array of values in row-major order (result of toArray, input of custom functions).
struct CellArray {
    std::uint32_t rows = 0;
    std::uint32_t columns = 0;
    std::vector<CellValue> values;

    CellArray() = default;
    CellArray(std::uint32_t r, std::uint32_t c)
        : rows(r), columns(c), values(static_cast<std::size_t>(r) * c) {}

    /// Indexes start at 0.
    CellValue& at(std::uint32_t row, std::uint32_t column) {
        return values.at(static_cast<std::size_t>(row) * columns + column);
    }
    const CellValue& at(std::uint32_t row, std::uint32_t column) const {
        return values.at(static_cast<std::size_t>(row) * columns + column);
    }
};

}  // namespace sharpexcel
