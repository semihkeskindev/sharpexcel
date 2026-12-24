// Formülü sözdizimi ağacına çevirir. Ağacı hem hesaplama motoru hem xls yazıcısı kullanır.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "formula/lexer.hpp"

namespace sharpexcel::calc {
struct FunctionInfo;
}

namespace sharpexcel::formula {

/// Sıra, BIFF8 işleç kodlarıyla (0x03-0x0E) aynıdır.
enum class BinaryOp : std::uint8_t {
    Add, Subtract, Multiply, Divide, Power, Concat, Less, LessEqual, Equal, GreaterEqual, Greater, NotEqual
};

struct Node {
    enum class Kind : std::uint8_t {
        Number, String, Boolean, Error, Missing, Reference, Name, Function, Negate, Plus, Percent, Binary,
        Array, Group, Union, Intersection, Range, Unsupported
    };

    Kind kind = Kind::Missing;
    /// Binary düğümü, soldan birleşen bir zincirdir: 1+2-3 → [1, 2, 3]. İşleç, sağındaki
    /// operandda durur; böylece binlerce terimlik toplam derin bir ağaç oluşturmaz.
    BinaryOp op = BinaryOp::Add;
    bool boolean = false;
    ErrorCode error = ErrorCode::Null;
    std::uint32_t rows = 0;     ///< Array: {1,2;3,4} → 2×2, satır öncelikli children
    std::uint32_t columns = 0;
    double number = 0;
    std::string text;  ///< metin sabiti, ad ya da büyük harfli fonksiyon adı
    std::unique_ptr<Reference> reference;
    const calc::FunctionInfo* function = nullptr;  ///< tanınmayan fonksiyonda nullptr
    std::vector<Node> children;
};

/// Sözdizimi hatasında CalculationException fırlatır.
Node parse(std::string_view formula);

}  // namespace sharpexcel::formula
