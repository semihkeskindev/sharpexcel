// Formül metnini sözcüklere ayırır. Hesaplama, dosya biçimleri ve başvuru güncelleme
// (satır ekleme, sayfa adı değiştirme) hep bu tek çözümleyiciyi kullanır.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/coordinate.hpp"
#include "sharpexcel/value.hpp"

namespace sharpexcel::formula {

struct CellRef {
    std::uint32_t column = 0;  ///< 0: tam satır başvurusu (2:5)
    std::uint32_t row = 0;     ///< 0: tam sütun başvurusu (A:C)
    bool absoluteColumn = false;
    bool absoluteRow = false;
};

struct Reference {
    std::string sheet;      ///< boşsa formülün bulunduğu sayfa
    std::string lastSheet;  ///< 3B başvuruda son sayfa (Ocak:Mart!A1)
    bool external = false;  ///< [1]Sayfa1!A1 gibi başka dosyaya başvuru
    bool isRange = false;
    CellRef first;
    CellRef last;

    CellRange range() const;
    std::string toString() const;
};

enum class TokenType : std::uint8_t {
    Number, String, Error, Reference, Name, Function, Operator, OpenParen, CloseParen,
    OpenBrace, CloseBrace, Comma, Semicolon, Intersection,
    Unsupported  ///< yapılandırılmış başvuru (SharpExcel1[Sütun]) ya da taşma (A1#)
};

struct Token {
    TokenType type;
    std::size_t begin = 0;  ///< kaynak metindeki yeri
    std::size_t end = 0;
    double number = 0;
    ErrorCode error = ErrorCode::Null;
    std::string text;  ///< çözülmüş metin sabiti, ad, fonksiyon adı ya da işleç
    Reference reference;
};

/// Baştaki "=" isteğe bağlıdır. Sözdizimi hatasında CalculationException fırlatır.
std::vector<Token> tokenize(std::string_view formula);

/// "$B$7", "B7", "$B" ya da "7" parçasını çözer.
bool parseCellRef(std::string_view text, CellRef& out) noexcept;
std::string cellRefToString(const CellRef& ref);

}  // namespace sharpexcel::formula
