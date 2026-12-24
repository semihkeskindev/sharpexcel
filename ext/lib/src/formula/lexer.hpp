// Splits formula text into tokens. Calculation, the file formats and reference updates (inserting rows,
// renaming sheets) all use this one lexer.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel::formula {

struct CellRef {
    std::uint32_t column = 0;  ///< 0: whole row reference (2:5)
    std::uint32_t row = 0;     ///< 0: whole column reference (A:C)
    bool absoluteColumn = false;
    bool absoluteRow = false;
};

struct Reference {
    std::string sheet;      ///< if empty, the sheet the formula is on
    std::string lastSheet;  ///< last sheet of a 3D reference (Jan:Mar!A1)
    bool external = false;  ///< reference to another file, such as [1]Sheet1!A1
    bool isRange = false;
    CellRef first;
    CellRef last;

    CellRange range() const;
    std::string toString() const;
};

enum class TokenType : std::uint8_t {
    Number,
    String,
    Error,
    Reference,
    Name,
    Function,
    Operator,
    OpenParen,
    CloseParen,
    OpenBrace,
    CloseBrace,
    Comma,
    Semicolon,
    Intersection,
    Unsupported  ///< structured reference (Table1[Column]) or spill reference (A1#)
};

struct Token {
    TokenType type;
    std::size_t begin = 0;  ///< its position in the source text
    std::size_t end = 0;
    double number = 0;
    ErrorCode error = ErrorCode::Null;
    std::string text;  ///< unescaped text constant, name, function name or operator
    Reference reference;
};

/// The leading "=" is optional. Throws CalculationException on a syntax error.
std::vector<Token> tokenize(std::string_view formula);

/// Parses "$B$7", "B7", "$B" or "7".
bool parseCellRef(std::string_view text, CellRef& out) noexcept;
std::string cellRefToString(const CellRef& ref);

}  // namespace sharpexcel::formula
