// Sayı biçimi kodunun ayrıştırılmış hali. Görüntüleme ve ODF dönüşümü ortak kullanır.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/style.hpp"

namespace sharpexcel::format {

enum class T : std::uint8_t {
    Literal, Zero, Hash, Question, Point, Group, Exponent, Slash, General, TextPlaceholder,
    Year, Month, Day, Hour, Minute, Second, Fraction, AmPm, ElapsedHour, ElapsedMinute, ElapsedSecond
};

struct Token {
    T type;
    std::string text;  ///< Literal ve AmPm için içerik
    int count = 1;     ///< "yyyy" → 4
};

enum class Kind : std::uint8_t { Literal, General, Number, Scientific, Fraction, Date, Text };

struct Section {
    std::vector<Token> tokens;
    Kind kind = Kind::Literal;
    std::optional<Color> color;
    std::string condition;  ///< "<", ">=", ... ; koşul yoksa boş
    double limit = 0;
    int percent = 0;
    int thousandScale = 0;
    bool grouping = false;
    bool twelveHour = false;
    std::string language;

    bool matches(double v) const {
        if (condition == "<") return v < limit;
        if (condition == "<=") return v <= limit;
        if (condition == ">") return v > limit;
        if (condition == ">=") return v >= limit;
        if (condition == "=") return v == limit;
        if (condition == "<>") return v != limit;
        return false;
    }
    /// Koşul yalnızca negatif sayıları mı seçiyor? O zaman eksi işareti yazılmaz.
    bool onlyNegative() const {
        return (condition == "<" && limit <= 0) || (condition == "<=" && limit < 0);
    }
};

struct Format {
    std::vector<Section> sections;
};

/// Sonuç önbelleğe alınır; aynı kod tekrar ayrıştırılmaz.
std::shared_ptr<const Format> parseFormat(std::string_view code);

inline bool isDigitToken(T t) noexcept { return t == T::Zero || t == T::Hash || t == T::Question; }

}  // namespace sharpexcel::format
