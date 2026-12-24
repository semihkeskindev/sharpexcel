// Otomatik sütun genişliği için yaklaşık metin ölçümü (96 DPI piksel).
#pragma once

#include <string_view>

#include "sharpexcel/value.hpp"

namespace sharpexcel::detail {

/// Birden çok satır varsa en genişi.
double textWidth(std::string_view text, const Font& font);
double richTextWidth(const RichText& text, const Font& base);
/// Sütun genişliği biriminin temeli olan "0" karakterinin genişliği.
double maxDigitWidth(const Font& font);

}  // namespace sharpexcel::detail
