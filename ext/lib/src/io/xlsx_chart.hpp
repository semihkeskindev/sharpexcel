// DrawingML chart part (xl/charts/chartN.xml).
#pragma once

#include <string>
#include <string_view>

#include "sharpexcel/drawing.hpp"
#include "sharpexcel/workbook.hpp"

namespace sharpexcel::io {

std::string writeChart(const Chart& chart, Workbook& workbook);
/// Only decodes the types the library supports; false for the others.
bool readChart(std::string_view xml, Chart& chart);

}  // namespace sharpexcel::io
