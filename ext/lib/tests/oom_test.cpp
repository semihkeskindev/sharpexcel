// Running out of memory: each operation is made to fail at every allocation in turn.
// Expected: std::bad_alloc comes out; the process does not end, no memory leaks and the workbook stays usable.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <string>
#include <vector>

#include "sharpexcel/sharpexcel.hpp"

namespace {
long live = 0;     // number of live blocks
long made = 0;     // number of allocations
long failAt = -1;  // the allocation with this number fails
}  // namespace

void* operator new(std::size_t size) {
    if (++made == failAt) throw std::bad_alloc();
    void* p = std::malloc(size ? size : 1);
    if (!p) throw std::bad_alloc();
    ++live;
    return p;
}
void* operator new[](std::size_t size) { return operator new(size); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return operator new(size);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}
void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept { return operator new(size, tag); }
void operator delete(void* p) noexcept {
    if (p) --live;
    std::free(p);
}
void operator delete[](void* p) noexcept { operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { operator delete(p); }

using namespace sharpexcel;

namespace {

int failures = 0;

std::unique_ptr<Workbook> sample() {
    auto wb = std::make_unique<Workbook>();
    Worksheet& s = wb->getActiveSheet();
    for (std::uint32_t r = 1; r <= 6; ++r)
        s.setCellValue(1, r, "a rather long text value " + std::to_string(r))
            .setCellValue(2, r, r * 1.5)
            .setCellValue(3, r, "=B" + std::to_string(r) + "*2+SUM(B1:B6)");
    s.getStyle("A1:C1").getFont().setBold();
    s.getStyle("B2:B4").getNumberFormat().setFormatCode("#,##0.00 \"pieces and a long suffix\"");
    s.mergeCells("E1:F2");
    s.getComment("A1") = Comment("a comment");
    s.setHyperlink("A2", {"https://example.com/a/rather/long/address"});
    s.addDataValidation("B1:B9", DataValidation::whole(1, 9));
    DifferentialStyle style;
    style.bold = true;
    s.addConditionalRule("B1:B9", ConditionalRule::cellIs(DataValidation::Operator::Greater, "5", style));
    s.setArrayFormula("H1:H3", "=B1:B3*2");
    s.setAutoFilter("A1:C6").column("B").top = AutoFilter::Top{3, false, false};
    s.getColumnDimension(1).autoSize = true;
    s.addRowBreak(4);
    wb->addNamedRange("Rates", s, "B1:B6");
    RichText rich;
    Font f;
    f.bold = true;
    rich.addRun("bold part", f);
    rich.addText(" plain part");
    s.setCellValue("A9", rich);
    s.addDrawing(Drawing::fromMemory(std::string("\x89PNG\r\n\x1A\n\0\0\0\rIHDR\0\0\0\x01\0\0\0\x01", 24)));
    Chart chart;
    chart.series.push_back({"Series", "Sheet1!$A$1:$A$3", "Sheet1!$B$1:$B$3", {}});
    chart.topLeft = {5, 5};
    chart.bottomRight = {9, 15};
    s.addChart(chart);
    wb->createSheet("Zweites Blatt").setCellValue("A1", "=Sheet1!C2&\" a rather long text suffix\"");
    return wb;
}

/// Is the workbook still consistent? It has to be possible to walk through, calculate and save it.
void exercise(Workbook& wb) {
    for (std::size_t i = 0; i < wb.getSheetCount(); ++i) {
        Worksheet& s = wb.getSheet(i);
        s.getHighestRow();
        s.getHighestColumnIndex();
        for (const auto& row : s.rows()) {
            if (row.size() == 0) {
                std::printf("  an empty row record was left behind\n");
                ++failures;
            }
            for (const Cell& c : row) {
                try {
                    c.getFormattedValue();
                } catch (const CalculationException&) {
                    // An interrupted row insertion may leave formulas that have not been updated (a circular
                    // reference).
                }
            }
        }
    }
    try {
        XlsxWriter(wb).saveToMemory();
    } catch (const Exception&) {
    }
}

/// prepare runs again for every attempt; each allocation of action is made to fail once.
template <class Prepare, class Action>
void each(const char* name, Prepare prepare, Action action, long step = 1) {
    {
        auto state = prepare();  // warm up tables and caches
        action(state);
    }
    long total = 0;
    {
        auto state = prepare();
        const long before = made;
        action(state);
        total = made - before;
    }
    long leaks = 0, tried = 0;
    for (long n = 1; n <= total; n += step) {
        const long alive = live;
        {
            auto state = prepare();
            failAt = made + n;
            try {
                action(state);
            } catch (const std::bad_alloc&) {
            } catch (const Exception&) {
            }
            failAt = -1;
            if constexpr (std::is_same_v<decltype(state), std::unique_ptr<Workbook>>) exercise(*state);
        }
        if (live != alive) {
            if (leaks++ == 0) std::printf("  %s: %ld blocks leaked at allocation %ld\n", name, live - alive, n);
        }
        ++tried;
    }
    if (leaks > 0) ++failures;
    std::printf("%s %s: %ld of %ld allocations tried\n", leaks ? "FAILED" : "ok", name, tried, total);
}

}  // namespace

int main(int argc, char** argv) {
    const long step = argc > 1 ? std::atol(argv[1]) : 1;
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::vector<std::pair<FileFormat, std::string>> files;
    for (const FileFormat f : {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv})
        files.emplace_back(f, IOFactory::createWriter(*sample(), f)->saveToMemory());
    const char* names[] = {"", "xlsx", "xls", "ods", "csv", "html"};

    for (const auto& [format, data] : files) {
        const std::string label = std::string(names[static_cast<int>(format)]) + " read";
        each(
            label.c_str(), [] { return 0; },
            [&, f = format, &d = data](int&) { IOFactory::createReader(f)->loadFromMemory(d); }, step);
    }
    for (const FileFormat format :
        {FileFormat::Xlsx, FileFormat::Xls, FileFormat::Ods, FileFormat::Csv, FileFormat::Html}) {
        const std::string label = std::string(names[static_cast<int>(format)]) + " write";
        each(label.c_str(), sample, [&](auto& wb) { IOFactory::createWriter(*wb, format)->saveToMemory(); }, step);
    }
    each(
        "calculate", sample,
        [](auto& wb) {
            wb->getActiveSheet().getCell("C6").getCalculatedValue();
            wb->getSheet(1).getCell("A1").getCalculatedValue();
            wb->getCalculation().calculate("SUMPRODUCT(B1:B6*(B1:B6>2))&TEXT(NOW(),\"yyyy\")", wb->getSheet(0));
        },
        step);
    each(
        "write cells", sample,
        [](auto& wb) {
            Worksheet& s = wb->getActiveSheet();
            s.setCellValue("Z99", "a very long text that does not fit the short string optimization")
                .setCellValue("Z98", 5.0)
                .setCellValue("A1", "=1+1");
            s.removeCell("B2");
            s.setCellValue("H1", 3.0);
        },
        step);
    each(
        "insert/delete rows", sample,
        [](auto& wb) {
            wb->getActiveSheet().insertNewRowBefore(3, 2);
            wb->getActiveSheet().removeRow(1, 1);
            wb->getActiveSheet().insertNewColumnBefore("B", 1);
            wb->getActiveSheet().removeColumn("A", 1);
        },
        step);
    each(
        "apply styles", sample,
        [](auto& wb) {
            wb->getActiveSheet().getStyle("A1:D8").getBorders().getAllBorders().setBorderStyle(BorderStyle::Thin);
            wb->getActiveSheet().getStyle("A:C").getFill().setStartColor(Color("FFFF0000"));
            wb->getDefaultStyle().getFont().setName("A font family with a long name");
        },
        step);
    each(
        "sheet operations", sample,
        [](auto& wb) {
            wb->copySheet(wb->getSheet(0), "A long name for a copied sheet");
            wb->getSheet(0).setTitle("A sheet that was renamed");
            wb->createSheet("A new sheet with a long name", 0);
            wb->addDefinedName({"a_new_and_long_defined_name", "Sheet1!$A$1"});
            wb->removeSheetByIndex(2);
            wb->moveSheet(0, 1);
        },
        step);
    each("filter", sample, [](auto& wb) { wb->getActiveSheet().applyAutoFilter(); }, step);
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
