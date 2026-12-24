// Turns a formula into a syntax tree. Both the calculation engine and the xls writer use the tree.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "formula/lexer.hpp"

namespace sharpexcel::calc { struct FunctionInfo; }

namespace sharpexcel::formula {

/// The order matches the BIFF8 operator codes (0x03-0x0E).
enum class BinaryOp : std::uint8_t {
    Add,
    Subtract,
    Multiply,
    Divide,
    Power,
    Concat,
    Less,
    LessEqual,
    Equal,
    GreaterEqual,
    Greater,
    NotEqual
};

struct Node {
    enum class Kind : std::uint8_t {
        Number,
        String,
        Boolean,
        Error,
        Missing,
        Reference,
        Name,
        Function,
        Negate,
        Plus,
        Percent,
        Binary,
        Array,
        Group,
        Union,
        Intersection,
        Range,
        Unsupported
    };

    Kind kind = Kind::Missing;
    /// A Binary node is a left-associative chain: 1+2-3 → [1, 2, 3]. The operator is kept in the operand to its
    /// right, so a sum of thousands of terms does not create a deep tree.
    BinaryOp op = BinaryOp::Add;
    bool boolean = false;
    ErrorCode error = ErrorCode::Null;
    std::uint32_t rows = 0;  ///< Array: {1,2;3,4} → 2×2, children in row-major order
    std::uint32_t columns = 0;
    double number = 0;
    std::string text;  ///< text constant, name or function name in upper case
    std::unique_ptr<Reference> reference;
    const calc::FunctionInfo* function = nullptr;  ///< nullptr for an unknown function
    std::vector<Node> children;
};

/// Throws CalculationException on a syntax error.
Node parse(std::string_view formula);

}  // namespace sharpexcel::formula
