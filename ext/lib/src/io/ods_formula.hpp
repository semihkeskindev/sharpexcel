// OpenFormula (ODF) ↔ Excel formül sözdizimi: of:=SUM([.A1:.B2];1) ↔ SUM(A1:B2,1)
#pragma once

#include <string>
#include <string_view>

namespace sharpexcel::ods {

/// Sözdizimi çözülemeyen ya da başka dosyaya başvuran formülde boş metin döner.
std::string toOpenFormula(std::string_view formula);
std::string fromOpenFormula(std::string_view formula);

}  // namespace sharpexcel::ods
