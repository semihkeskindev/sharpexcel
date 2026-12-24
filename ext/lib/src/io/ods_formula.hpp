// OpenFormula (ODF) ↔ Excel formula syntax: of:=SUM([.A1:.B2];1) ↔ SUM(A1:B2,1)
#pragma once

#include <string>
#include <string_view>

namespace sharpexcel::ods {

/// Returns empty text for a formula that cannot be parsed or refers to another file.
std::string toOpenFormula(std::string_view formula);
std::string fromOpenFormula(std::string_view formula);

/// The condition that LibreOffice writes for a number format with one section for numbers and one for text.
inline constexpr std::string_view kEveryNumber = "value()<=1.7976931348623157E+308";

}  // namespace sharpexcel::ods
