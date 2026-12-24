// DrawingML grafik parçası (xl/charts/chartN.xml).
#pragma once

#include <string>
#include <string_view>

#include "sharpexcel/drawing.hpp"
#include "sharpexcel/workbook.hpp"

namespace sharpexcel::io {

std::string writeChart(const Chart& chart, Workbook& workbook);
/// Yalnızca kitaplığın desteklediği türleri çözer; desteklenmeyende false.
bool readChart(std::string_view xml, Chart& chart);

}  // namespace sharpexcel::io
