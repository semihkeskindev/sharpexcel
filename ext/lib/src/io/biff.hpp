// Building blocks shared by the BIFF8 (xls) code: writing/reading bytes, function table, formula tokens.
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

// --- Byte helpers ------------------------------------------------------------------

class Bytes {
public:
    Bytes& u8(unsigned v) {
        data_ += static_cast<char>(v & 0xFF);
        return *this;
    }
    Bytes& u16(unsigned v) { return u8(v).u8(v >> 8); }
    Bytes& u32(std::uint32_t v) { return u16(v & 0xFFFF).u16(v >> 16); }
    Bytes& f64(double v) {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        return u32(static_cast<std::uint32_t>(bits)).u32(static_cast<std::uint32_t>(bits >> 32));
    }
    Bytes& raw(std::string_view s) {
        data_ += s;
        return *this;
    }
    Bytes& zeros(std::size_t n) {
        data_.append(n, '\0');
        return *this;
    }
    /// BIFF8 string whose length is written in 1 or 2 bytes.
    Bytes& string(std::string_view utf8, int lengthBytes);
    /// Without a length: flags + characters
    Bytes& stringBody(std::string_view utf8);
    std::size_t size() const noexcept { return data_.size(); }
    const std::string& str() const noexcept { return data_; }
    std::string& str() noexcept { return data_; }

private:
    std::string data_;
};

/// Bounds-checked reader. The points where CONTINUE records were joined (breaks) matter when reading strings.
class Cursor {
public:
    explicit Cursor(std::string_view data, const std::vector<std::size_t>* breaks = nullptr)
        : data_(data), breaks_(breaks) {}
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
    /// BIFF8 string with a length of 1 or 2 bytes; rich text runs go to runs.
    std::string string(int lengthBytes, std::vector<std::pair<unsigned, unsigned>>* runs = nullptr);
    /// String of known length (preceded by a flag byte).
    std::string stringBody(std::size_t characters);

private:
    [[noreturn]] static void fail() { throw ReaderException("Corrupt XLS file: truncated record"); }
    std::string characters(std::size_t count, bool wide);
    std::string_view data_;
    const std::vector<std::size_t>* breaks_;
    std::size_t at_ = 0;
};

// --- Function table ------------------------------------------------------------------------

struct Function {
    const char* name;
    std::uint16_t id;
    std::int8_t minimum;
    std::int8_t maximum;
    bool fixed() const noexcept { return minimum == maximum; }
};
const Function* functionByName(std::string_view upperName);
const Function* functionById(unsigned id) noexcept;
/// Is it a function of the Analysis ToolPak (ATP) add-in? Stored in xls as an external name.
bool isAddInFunction(std::string_view upperName) noexcept;

unsigned errorToByte(ErrorCode code) noexcept;
ErrorCode errorFromByte(unsigned value) noexcept;

// --- Formulas -----------------------------------------------------------------------------------

/// Connects the sheets, names and add-in functions a formula refers to with the indexes in the file.
struct CompileContext {
    std::function<int(const std::string& first, const std::string& last)>
        sheetIndex;  ///< EXTERNSHEET index; -1 if there is none
    std::function<int(const std::string& name, const std::string& sheet)>
        nameIndex;                                                          ///< starts at 1; -1 if there is none
    std::function<int(const std::string& function)> futureName;             ///< _xlfn. name (starts at 1)
    std::function<std::pair<int, int>(const std::string& function)> addIn;  ///< {EXTERNSHEET, EXTERNNAME}
};

struct Compiled {
    std::string tokens;
    std::string extra;  ///< values of the array constants
};

enum class FormulaKind { Cell, Array, Name, Rule };

/// Compiles a formula into tokens. Throws WriterException for constructs that xls cannot express.
/// base: the cell from which relative references in conditional formats and validation are measured.
Compiled compile(std::string_view formula, const CompileContext& context, FormulaKind kind, CellAddress base = {});

struct DecompileContext {
    std::function<std::string(unsigned index)> sheetPrefix;                 ///< EXTERNSHEET index → "Sheet1!"
    std::function<std::string(unsigned index)> name;                        ///< index of the name, starting at 1
    std::function<std::string(unsigned sheet, unsigned index)> externName;  ///< tNameX
};

/// Turns tokens into formula text. base: the cell used to resolve relative tokens (tRefN).
std::string decompile(
    std::string_view tokens, std::string_view extra, const DecompileContext& context, CellAddress base);

}  // namespace sharpexcel::biff
