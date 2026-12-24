// Hesaplama sırasında dolaşan değerler.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel {
class Worksheet;
}

namespace sharpexcel::calc {

/// Fonksiyonların Excel hatası döndürmek için fırlattığı iç istisna.
struct FormulaError {
    ErrorCode code;
};
[[noreturn]] inline void fail(ErrorCode code) { throw FormulaError{code}; }

struct Area {
    const Worksheet* sheet;
    CellRange range;
};
using Areas = std::vector<Area>;

struct Array;
struct Missing {};

class Value {
public:
    enum class Type : std::uint8_t { Empty, Number, Boolean, String, Error, Array, Reference, Missing };

    Value() noexcept = default;
    Value(double v) noexcept : data_(v) {}
    Value(int v) noexcept : data_(static_cast<double>(v)) {}
    Value(std::size_t v) noexcept : data_(static_cast<double>(v)) {}
    Value(bool v) noexcept : data_(v) {}
    Value(const char* v) : Value(std::string(v)) {}
    Value(std::string v) : data_(std::make_shared<const std::string>(std::move(v))) {}
    Value(SharedText v) noexcept : data_(std::move(v)) {}
    Value(ErrorCode v) noexcept : data_(v) {}
    Value(Array v);
    Value(std::shared_ptr<Array> v) noexcept : data_(std::move(v)) {}
    Value(Areas v) : data_(std::make_shared<const Areas>(std::move(v))) {}
    Value(Missing) noexcept : data_(Missing{}) {}

    Type type() const noexcept { return static_cast<Type>(data_.index()); }
    bool isEmpty() const noexcept { return type() == Type::Empty; }
    bool isNumber() const noexcept { return type() == Type::Number; }
    bool isBoolean() const noexcept { return type() == Type::Boolean; }
    bool isString() const noexcept { return type() == Type::String; }
    bool isError() const noexcept { return type() == Type::Error; }
    bool isArray() const noexcept { return type() == Type::Array; }
    bool isReference() const noexcept { return type() == Type::Reference; }
    bool isMissing() const noexcept { return type() == Type::Missing; }

    double number() const { return std::get<double>(data_); }
    bool boolean() const { return std::get<bool>(data_); }
    const std::string& string() const { return *std::get<SharedText>(data_); }
    const SharedText& sharedText() const { return std::get<SharedText>(data_); }
    ErrorCode error() const { return std::get<ErrorCode>(data_); }
    const Array& array() const { return *std::get<std::shared_ptr<Array>>(data_); }
    const Areas& areas() const { return *std::get<std::shared_ptr<const Areas>>(data_); }

private:
    std::variant<std::monostate, double, bool, SharedText, ErrorCode, std::shared_ptr<Array>,
                 std::shared_ptr<const Areas>, Missing>
        data_;
};

/// Satır öncelikli matris; öğeleri her zaman tek değerdir.
struct Array {
    std::uint32_t rows = 0;
    std::uint32_t columns = 0;
    std::vector<Value> items;

    Array() = default;
    Array(std::uint32_t r, std::uint32_t c) : rows(r), columns(c), items(checkedSize(r, c)) {}
    /// Birkaç baytlık formül (=SEQUENCE(1048576;16384)) milyarlarca öğe isteyemesin.
    static std::size_t checkedSize(std::uint64_t r, std::uint64_t c) {
        if (r > kMaxItems || c > kMaxItems || r * c > kMaxItems) fail(ErrorCode::Num);
        return static_cast<std::size_t>(r * c);
    }
    static constexpr std::uint64_t kMaxItems = 16u << 20;
    Value& at(std::uint32_t r, std::uint32_t c) { return items[static_cast<std::size_t>(r) * columns + c]; }
    const Value& at(std::uint32_t r, std::uint32_t c) const { return items[static_cast<std::size_t>(r) * columns + c]; }
};

inline Value::Value(Array v) : data_(std::make_shared<Array>(std::move(v))) {}

// Tek değerler için Excel dönüşüm kuralları. Dönüştürülemeyen değerde FormulaError fırlatır.
double toNumber(const Value& v);
bool toBoolean(const Value& v);
std::string toText(const Value& v);

/// Türler arası sıra: sayı < metin < mantıksal. Boş hücre karşı tarafın türüne uyar.
int compare(const Value& a, const Value& b);
bool approximatelyEqual(double a, double b) noexcept;

/// Excel'de bir metin en çok 32.767 UTF-16 birimidir. Sınır olmasa =A1&A1 zinciri her hücrede
/// ikiye katlanarak belleği birkaç adımda doldururdu.
constexpr std::size_t kMaxText = 32767;
bool isTooLong(const std::string& s) noexcept;
/// Sınırı aşan metin yerine #VALUE!
Value limitedText(std::string s);

Value fromCellValue(const CellValue& v);
CellValue toCellValue(const Value& v);

}  // namespace sharpexcel::calc
