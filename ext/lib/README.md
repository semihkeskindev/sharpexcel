# SharpExcel C++ library

A spreadsheet library that does the work of PHPExcel in C++: it creates, reads and formats Excel files and calculates their formulas. It was written from scratch in C++17; no source code of PHPExcel was used, and no external libraries are needed. Method names were kept close to PHPExcel's so that old code can be ported line by line.

```cpp
#include <sharpexcel/sharpexcel.hpp>
using namespace sharpexcel;

int main() {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle("Sales");
    s.fromArray({{"Product", "Quantity", "Price", "Amount"},
                 {"Tea", 120, 45.5, "=B2*C2"},
                 {"Hazelnuts", 80, 310, "=B3*C3"},
                 {"Total", nullptr, nullptr, "=SUM(D2:D3)"}});
    s.getStyle("A1:D1").getFont().setBold().setColor("FFFFFF");
    s.getStyle("A1:D1").getFill().setSolid("1F4E78");
    s.getStyle("C2:D4").getNumberFormat().setFormatCode(NumberFormat::CurrencyUsd);
    s.getColumnDimension("A").setAutoSize();
    IOFactory::save(wb, "sales.xlsx");

    double total = s.getCell("D4").getCalculatedValue().number();  // 30260
    return total > 0 ? 0 : 1;
}
```

This directory is the engine of the PHP package in the [root of the repository](../../README.md); it can also be used on its own, without PHP.

## Building

All you need is CMake 3.15+, a C++17 compiler and a 64-bit target (tested with GCC 9 – 15 and Clang 17, 18 on Linux, Apple Clang on macOS and MSVC on Windows).

```sh
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

To add it to your project, put the repository in a subdirectory:

```cmake
add_subdirectory(sharpexcel/ext/lib)
target_link_libraries(my_app PRIVATE sharpexcel::sharpexcel)
```

Or install it with `cmake --install build --prefix ...` and use `find_package(sharpexcel)`. The `examples/` directory shows how to create a report, read a file, convert between formats and measure the speed.

## File formats

| | xlsx | xls | ods | csv | html |
|---|:-:|:-:|:-:|:-:|:-:|
| Read / write | ✓ / ✓ | ✓ / ✓ | ✓ / ✓ | ✓ / ✓ | – / ✓ |
| Values, formulas, array formulas | ✓ | ✓ | ✓ | values only | values only |
| Font, fill, borders, number format, alignment | ✓ | ✓ | ✓ | – | ✓ |
| Merges, row/column size, hiding | ✓ | ✓ | ✓ | – | ✓ |
| Rich text, comments, hyperlinks, pictures | ✓ | ✓ | ✓ | – | ✓ |
| Frozen panes, filter range, defined names, document properties | ✓ | ✓ | ✓ | – | – |
| Data validation, conditional formatting | ✓ | ✓ ¹ | – | – | – |
| Sheet protection, print settings, outlines | ✓ | ✓ | – ² | – | – |
| Charts (20 types, including combinations such as column + line), data bars, color scales, icons | ✓ | – | – | – | – |

¹ At most 3 rules per range (a limit of the format).  ² Print area only.

xls holds at most 65,536 rows and 256 columns; if there are more, `WriterException` is thrown and no data is cut off silently.

## Coming from PHPExcel

| PHPExcel | SharpExcel |
|---|---|
| `new PHPExcel()` | `Workbook wb;` |
| `PHPExcel_IOFactory::load('a.xls')` | `IOFactory::load("a.xls")` |
| `PHPExcel_IOFactory::createWriter($x, 'Excel2007')->save('a.xlsx')` | `IOFactory::createWriter(wb, "Excel2007")->save("a.xlsx")` or `IOFactory::save(wb, "a.xlsx")` |
| `$s->setCellValueByColumnAndRow(0, 1, $v)` | `s.setCellValue(1, 1, v)` |
| `$s->setCellValueExplicit('A1', $v, PHPExcel_Cell_DataType::TYPE_STRING)` | `s.setCellValueExplicit("A1", v, DataType::String)` |
| `$s->getStyle('A1')->applyFromArray([...])` | `s.getStyle("A1").modify([](Style& st) { st.font.bold = true; })` |
| `$s->getCell('A1')->getHyperlink()->setUrl($u)` | `s.setHyperlink("A1", {u})` |
| `$s->getComment('A1')->getText()->createTextRun($t)` | `s.getComment("A1") = Comment(t, "Author")` |
| `PHPExcel_Worksheet_Drawing` | `s.addDrawing(Drawing::fromFile("logo.png")).setCoordinates("A1").setHeight(50)` |
| `PHPExcel_Shared_Date::PHPToExcel(...)` | `Date::toSerial(2026, 12, 23)`, `Date::fromTimestamp(t)` |
| `new PHPExcel_Cell_AdvancedValueBinder()` | `wb.setValueBinder(std::make_shared<AdvancedValueBinder>())` |

Calls such as `setCellValue`, `getCell`, `getCalculatedValue`, `getFormattedValue`, `getStyle()->getFont()->setBold()`, `mergeCells`, `freezePane`, `getColumnDimension`, `insertNewRowBefore`, `setAutoFilter`, `getPageSetup`, `setReadDataOnly` and `setReadFilter` keep their names; writing `.` instead of `->` is often enough.

Differences in behavior:

- **Column numbers start at 1** (at 0 in PHPExcel 1.8).
- **Text stays text.** `setCellValue("A1", "12")` writes text, not a number. Use `AdvancedValueBinder` if you want input such as `"1,250.50"`, `"18%"` and `"2026-12-23"` to be converted.
- Like Excel, `mergeCells` deletes the values of all cells but the top left one.
- Excel errors such as `#DIV/0!` are returned as values; syntax errors and circular references throw `CalculationException`.

## Common tasks

Reading a file. The type is detected from the content, so a wrong extension does not matter:

```cpp
auto wb = IOFactory::load("input.xls");
for (const auto& row : wb->getActiveSheet().rows()) {
    for (const Cell& cell : row) {
        std::cout << cell.getCoordinate() << " = " << cell.getFormattedValue() << "\n";
    }
}
```

Reading only the part you need of a large file:

```cpp
XlsxReader reader;
reader.setReadDataOnly().setLoadSheetsOnly({"Data"});
reader.setReadFilter([](std::uint32_t column, std::uint32_t row, const std::string&) { return column <= 5 && row <= 1000; });
auto wb = reader.load("large.xlsx");
```

Your own function:

```cpp
wb.getCalculation().registerFunction("WITHVAT", 2, 2, [](const std::vector<CellArray>& a) -> CellValue {
    return a[0].at(0, 0).toNumber() * (1 + a[1].at(0, 0).toNumber());
});
s.setCellValue("C1", "=WITHVAT(A1,0.2)");
```

Without ever writing to disk, for a download from the web or a database field:

```cpp
std::string bytes = XlsxWriter(wb).saveToMemory();
auto copy = XlsxReader().loadFromMemory(bytes);
```

When processing untrusted files or formulas:

```cpp
XlsxReader reader;
reader.setMaxExpandedSize(100u << 20);  // zip bomb: ReaderException if the file expands to more than 100 MB
auto wb = reader.load("uploaded.xlsx");
CsvWriter(*wb).setEscapeFormulas().save("report.csv");  // text starting with "=..." must not run in Excel
```

The function you pass to `setInterruptHandler()` is called regularly during long calculations and reads; you can stop the work by throwing an exception. If memory runs out you get `std::bad_alloc`; let go of that workbook, it may be left half finished.

## Formulas

456 Excel functions are supported: math, statistics, distributions, text, dates, lookup (including `XLOOKUP`), finance, engineering, databases. `Calculation::getFunctionNames()` returns the full list.

Not supported: dynamic array functions such as `FILTER`, `SORT`, `UNIQUE`, `LET` and `LAMBDA`, `ODDF*`/`ODDL*`, cube and web functions, references to other files. Such a formula is preserved in xlsx files and its last stored result is used; it just cannot be recalculated.

References such as `Table1[Amount]` are converted to ordinary ranges when a file is read (`Data!$D$2:$D$20`) and are calculated.

## Languages

Formulas are kept with English names and commas, as Excel stores them in files. Other languages matter for what people type and see. These are known: Bulgarian, Czech, Danish, Dutch, Finnish, French, German, Hungarian, Italian, Norwegian, Polish, Portuguese (Portugal and Brazil), Russian, Spanish, Swedish and Turkish, plus American and British English (`Calculation::getLocales()`).

```cpp
Calculation::translateToLocale("=SUM(A1:A3,0.5)", "de");     // =SUMME(A1:A3;0,5)
Calculation::translateToEnglish("=SOMME(A1:A3;0,5)", "fr");  // =SUM(A1:A3,0.5)
wb.setLocale("de");                                          // getFormattedValue(): 1.234,50 and Dezember
CsvReader().setLocale("de").load("export.csv");              // understands 1.234,50 and 23.12.2026
CsvWriter(wb).setLocale("de").save("report.csv");            // opens correctly in a German Excel
```

## Limits worth knowing

- **Opening and saving a file drops the parts that are not recognized:** pivot tables, macros (VBA), shapes and text boxes, slicers, and the Excel table itself (its cells and formulas stay, its banded look goes). This is why saving as `.xlsm` gives an error.
- 3D charts are read as flat ones. Bubble and surface charts are skipped.
- Files that need a password to open cannot be read; the error says so. The password of sheet protection prevents editing, it does not encrypt the content.
- There is no counterpart of PHPExcel's PDF writer and its HTML, SYLK, Gnumeric and Excel 2003 XML readers (the PHP package in the root of the repository has HTML, 2003 XML and PDF).
- Excel 4.0 and earlier cannot be read; only the values of Excel 5/95 files are read.
- Automatic column widths are estimated from font metrics and may differ from Excel's by a few pixels.
- A `Workbook` cannot be shared between threads without a lock; separate `Workbook` objects can be used at the same time.

## Speed

An xlsx file with 8 values and 2 formulas in each row, on a virtual machine with a 2.1 GHz Xeon, GCC 13, a single thread. The comparison is with PhpSpreadsheet 5.13 (PHP 8.3), the successor of PHPExcel, because PHPExcel does not run on current PHP.

| | Cells | Filling | Calculating + writing | Reading | Peak memory |
|---|--:|--:|--:|--:|--:|
| SharpExcel | 200,000 | 0.04 s | 0.35 s | 0.11 s | 44 MB |
| PhpSpreadsheet | 200,000 | 2.5 s | 5.8 s | 3.2 s | 171 MB |
| SharpExcel | 1 million | 0.18 s | 1.8 s | 0.55 s | 193 MB |
| SharpExcel | 10 million | 2.1 s | 20 s | 5.2 s | 1.8 GB |

To measure on your own machine: `build/examples/benchmark 100000`

## Verification

- 183 tests (with GCC and Clang, and also under AddressSanitizer and UBSan) run with `ctest`. They reach more than 99% of the lines and every function.
- 6,672 rows of function data (tests of the PhpSpreadsheet project that were compared with Excel) were calculated, and the differences examined one by one.
- 60,553 formulas in 268 real xlsx, xls and ods files from open source projects were recalculated. Of the 23 that differ from the stored result, 9 are `TODAY`/`NOW`; the rest are cells where other programs wrote a boolean as a number or stored a different error code.
- The same files were written again and compared with the originals using openpyxl and xlrd: no value was lost in 3.3 million cells.
- The xlsx parts produced were validated against the ISO/IEC 29500 schema; the output was opened with LibreOffice, openpyxl, xlrd and PhpSpreadsheet.
- Each of the 456 functions was tried with more than a hundred kinds of values (40 million calculations, 1.7 million of them under the sanitizers), and 800,000 random dependency tables were compared with a plain calculator.
- Damaged files, formulas and format codes were fuzzed with libFuzzer for more than 3 hours; it finds nothing in the final version.

**Not tested:** Microsoft Excel itself. When you first use it, open the output in your own version of Excel and check it.
