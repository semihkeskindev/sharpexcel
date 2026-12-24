// Converting GIF pictures to PNG, for file formats that do not know GIF.
#pragma once

#include <string>
#include <string_view>

namespace sharpexcel::detail {

/// The first frame as a PNG with the same palette and transparency. Empty if the picture is damaged or has more
/// than 64 million pixels.
std::string gifToPng(std::string_view gif);

}  // namespace sharpexcel::detail
