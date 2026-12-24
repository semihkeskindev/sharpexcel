// The narrow door through which file readers can write to a sheet without the checks of the public interface.
#pragma once

#include "sharpexcel/workbook.hpp"
#include "sharpexcel/worksheet.hpp"

namespace sharpexcel::detail {

struct Access {
    static void setMerges(Worksheet& sheet, std::vector<CellRange> ranges) {
        sheet.merges_ = std::move(ranges);
        sheet.mergeIndexReady_ = false;
    }
    static void setArrays(Worksheet& sheet, std::vector<CellRange> ranges) {
        sheet.arrayRanges_.assign(std::move(ranges));
    }
    static std::vector<ExternalLink>& externalLinks(Workbook& workbook) { return workbook.externalLinks_; }
    static void setState(Worksheet& sheet, SheetState state) { sheet.state_ = state; }
};

}  // namespace sharpexcel::detail
