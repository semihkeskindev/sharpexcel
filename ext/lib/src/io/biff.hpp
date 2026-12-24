// BIFF8 (xls) için ortak yapı taşları: bayt yazma/okuma, fonksiyon tablosu, formül token'ları.
#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "formula/parser.hpp"
#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/error.hpp"

namespace sharpexcel::biff {

inline constexpr std::uint32_t kXlsRows = 65536;
inline constexpr std::uint32_t kXlsColumns = 256;
inline constexpr std::size_t kMaxRecord = 8224;

// --- Bayt yardımcıları -------------------------------------------------------------

class Bytes {
public:
    Bytes& u8(unsigned v) { data_ += static_cast<char>(v & 0xFF); return *this; }
    Bytes& u16(unsigned v) { return u8(v).u8(v >> 8); }
    Bytes& u32(std::uint32_t v) { return u16(v & 0xFFFF).u16(v >> 16); }
    Bytes& f64(double v) {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        return u32(static_cast<std::uint32_t>(bits)).u32(static_cast<std::uint32_t>(bits >> 32));
    }
    Bytes& raw(std::string_view s) { data_ += s; return *this; }
    Bytes& zeros(std::size_t n) { data_.append(n, '\0'); return *this; }
    /// Uzunluğu 1 ya da 2 baytla yazılan BIFF8 metni.
    Bytes& string(std::string_view utf8, int lengthBytes);
    /// Uzunluksuz: bayrak + karakterler
    Bytes& stringBody(std::string_view utf8);
    std::size_t size() const noexcept { return data_.size(); }
    const std::string& str() const noexcept { return data_; }
    std::string& str() noexcept { return data_; }

private:
    std::string data_;
};

/// Sınır denetimli okuyucu. CONTINUE kayıtlarının birleştiği yerler (breaks) metin okurken önemlidir.
class Cursor {
public:
    explicit Cursor(std::string_view data, const std::vector<std::size_t>* breaks = nullptr) : data_(data), breaks_(breaks) {}
    std::size_t at() const noexcept { return at_; }
    std::size_t left() const noexcept { return data_.size() - at_; }
    void seek(std::size_t at) {
        if (at > data_.size()) fail();
        at_ = at;
    }
    void skip(std::size_t n) {
        if (n > left()) fail();
        at_ += n;
    }
    unsigned u8() {
        skip(1);
        return static_cast<unsigned char>(data_[at_ - 1]);
    }
    unsigned u16() {
        const unsigned low = u8();
        return low | u8() << 8;
    }
    std::uint32_t u32() {
        const std::uint32_t low = u16();
        return low | static_cast<std::uint32_t>(u16()) << 16;
    }
    double f64() {
        const std::uint64_t low = u32();
        const std::uint64_t bits = low | static_cast<std::uint64_t>(u32()) << 32;
        double v = 0;
        std::memcpy(&v, &bits, sizeof v);
        return v;
    }
    std::string_view raw(std::size_t n) {
        skip(n);
        return data_.substr(at_ - n, n);
    }
    /// Uzunluğu 1 ya da 2 bayt olan BIFF8 metni; zengin metin parçaları runs'a yazılır.
    std::string string(int lengthBytes, std::vector<std::pair<unsigned, unsigned>>* runs = nullptr);
    /// Uzunluğu bilinen metin (önünde bayrak baytı).
    std::string stringBody(std::size_t characters);

private:
    [[noreturn]] static void fail() { throw ReaderException("Corrupt XLS file: truncated record"); }
    std::string characters(std::size_t count, bool wide);
    std::string_view data_;
    const std::vector<std::size_t>* breaks_;
    std::size_t at_ = 0;
};

// --- Fonksiyon tablosu ---------------------------------------------------------------------

struct Function {
    const char* name;
    std::uint16_t id;
    std::int8_t minimum;
    std::int8_t maximum;
    bool fixed() const noexcept { return minimum == maximum; }
};
const Function* functionByName(std::string_view upperName);
const Function* functionById(unsigned id) noexcept;
/// Çözümleme Araç Takımı (ATP) eklentisinin fonksiyonu mu? xls'de dış ad olarak saklanır.
bool isAddInFunction(std::string_view upperName) noexcept;

unsigned errorToByte(ErrorCode code) noexcept;
ErrorCode errorFromByte(unsigned value) noexcept;

// --- Formüller ----------------------------------------------------------------------------------

/// Formülün başvurduğu sayfa, ad ve eklenti fonksiyonlarını dosyadaki dizinlere bağlar.
struct CompileContext {
    std::function<int(const std::string& first, const std::string& last)> sheetIndex;  ///< EXTERNSHEET dizini; yoksa -1
    std::function<int(const std::string& name, const std::string& sheet)> nameIndex;   ///< 1'den başlar; yoksa -1
    std::function<int(const std::string& function)> futureName;                        ///< _xlfn. adı (1'den başlar)
    std::function<std::pair<int, int>(const std::string& function)> addIn;             ///< {EXTERNSHEET, EXTERNNAME}
};

struct Compiled {
    std::string tokens;
    std::string extra;  ///< dizi sabitlerinin değerleri
};

enum class FormulaKind { Cell, Array, Name, Rule };

/// Formülü token'lara çevirir. xls'de karşılığı olmayan yapıda WriterException fırlatır.
/// base: koşullu biçim ve doğrulamada göreli başvuruların ölçüldüğü hücre.
Compiled compile(std::string_view formula, const CompileContext& context, FormulaKind kind, CellAddress base = {});

struct DecompileContext {
    std::function<std::string(unsigned index)> sheetPrefix;                ///< EXTERNSHEET dizini → "Sayfa1!"
    std::function<std::string(unsigned index)> name;                       ///< 1'den başlayan ad dizini
    std::function<std::string(unsigned sheet, unsigned index)> externName;  ///< tNameX
};

/// Token'ları formül metnine çevirir. base: göreli token'ların (tRefN) çözüleceği hücre.
std::string decompile(std::string_view tokens, std::string_view extra, const DecompileContext& context, CellAddress base);

}  // namespace sharpexcel::biff
