// Approximate text measurement for automatic column widths (pixels at 96 DPI).
#pragma once

#include <string_view>

#include "sharpexcel/value.hpp"

namespace sharpexcel::detail {

/// The widest line if there are several.
double textWidth(std::string_view text, const Font& font);
double richTextWidth(const RichText& text, const Font& base);
/// Width of the "0" character, on which the column width unit is based.
double maxDigitWidth(const Font& font);

}  // namespace sharpexcel::detail
