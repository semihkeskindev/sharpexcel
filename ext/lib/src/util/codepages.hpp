// Single-byte code pages of Windows, DOS, the Mac and ISO 8859.
#pragma once

namespace sharpexcel::text {

/// The 128 characters of the bytes 0x80-0xFF; nullptr if the code page is not known.
const char16_t* codepageCharacters(int number) noexcept;

}  // namespace sharpexcel::text
