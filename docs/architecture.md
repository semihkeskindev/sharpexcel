# How SharpExcel is put together

```
your code
   │  new PHPExcel(), PHPExcel_IOFactory::load() ...
   ▼
src/PHPExcel, src/Compat         PHP      the names and behavior of PHPExcel
   │  SharpExcel\Workbook, SharpExcel\Worksheet
   ▼
ext/*.cpp                        C++      the extension: PHP values ↔ C++ values, limits, exceptions
   │  sharpexcel::Workbook, sharpexcel::Worksheet
   ▼
ext/lib                          C++17    the engine: cells, styles, formulas, file formats
```

Each layer only knows the one below it. The engine can be built and tested without PHP, and the extension has no idea of PHPExcel's class names.

## The PHP layer

Objects of PHPExcel hold no cell data. `PHPExcel` and `PHPExcel_Worksheet` hold a handle to the engine, `PHPExcel_Cell` only knows its address, and a style object such as `PHPExcel_Style_Font` knows which part of which style it looks at (`Compat\StyleStore`). They can be created and thrown away freely, and looking at a cell never creates one.

- `Compat\Book` is a workbook in the engine. A sheet that has not been added to a workbook yet has one of its own.
- `Compat\Values` keeps a group of settings (such as those of the page) on the PHP side, so that reading them one by one does not cross into C++ each time.
- `Compat\Files` is the only place that opens files for reading or writing workbooks. The engine and the extension get and return bytes.

Each class is in the file its name says (`PHPExcel_Cell_DataType` is `src/PHPExcel/Cell/DataType.php`), as in PHPExcel.

## The extension

`sharpexcel.cpp` registers the classes, `workbook.cpp` and `worksheet.cpp` contain their methods, `convert.cpp` translates arrays and options, and `runtime.cpp` guards the border between C++ and PHP:

- **Exceptions and jumps.** PHP leaves a function with `longjmp` when memory runs out or the script ends, and that would skip C++ destructors. The body of a method therefore runs inside `run()`, each step that uses PHP's memory inside `protect()`, and PHP functions are only called through `call()`. The comment at the top of `runtime.hpp` has the rules.
- **Memory.** `operator new` is replaced inside the extension: it counts what the engine uses, and refuses what would exceed PHP's `memory_limit`. The result is an exception you can catch.
- **Time.** Long loops of the engine call `poll()`, which is where `max_execution_time` takes effect.
- **Handles.** A `SharpExcel\Worksheet` keeps its workbook alive. If the sheet is deleted, using the handle throws an exception.

The interface is declared in `sharpexcel.stub.php`; `make arginfo` generates `sharpexcel_arginfo.h` (PHP 8) and `sharpexcel_legacy_arginfo.h` (PHP 7) from it.

## The engine

| Directory | Content |
|---|---|
| `core` | Workbook, sheets, cells, styles, dates, number formats |
| `formula` | Splitting a formula into tokens, building a tree, and rewriting references without touching the rest of the text |
| `calc` | The calculation engine and the functions, grouped by subject |
| `io` | One reader and one writer for each file format |
| `locale` | What differs between languages, one file for each |
| `util` | Zip, XML, OLE and text encodings, and the protection against malicious input |

**Cells and styles.** A sheet keeps its cells in row order, and their addresses in memory do not change, not even when rows are inserted. Each distinct style is stored once in the workbook; a cell holds its number.

**Formulas** are stored as text, always with English names and commas. Other languages exist only at the edges: when a formula is translated, when a value is displayed, and when text is read from a CSV file or from a user. Inserting or deleting rows rewrites the references in all formulas of the workbook.

**Calculation.** `calc::Engine` first finds the cells a formula depends on and calculates them in order, one after the other. Long chains of cells therefore do not use up the stack. Results are kept until something in the workbook changes; any change raises `Workbook::revision()`. The exception is a cell further down than anything the results have used: it cannot affect them (`Engine::forget()`), so that filling a sheet row by row and reading each result at once stays fast. This is why code that reads cells in a new way has to call `Engine::noteRead()`. A function is a line in a table with its name, number of arguments, the kind of each argument and a function that calculates it (`calc/function.hpp`).

**Files.** xlsx is XML in a zip file (`xlsx_reader.cpp`, `xlsx_writer.cpp`, `ooxml.hpp`), ods is a different XML in a zip file, and xls is a series of binary records (`biff.hpp`) in an OLE container. The type of a file is recognized from its content. Zip, XML and OLE were written for this project, so that there are no dependencies, and limits could be built in from the start.

**Untrusted input.** Whatever a file says about sizes and positions is checked before it is used. `util/guard.hpp` has the tools: `Budget` limits how much a file may expand, `Poll` makes loops interruptible, and `TextHash` cannot be slowed down with chosen keys. [SECURITY.md](../SECURITY.md) lists the attacks this covers.

## Tests

| Where | What |
|---|---|
| `ext/lib/tests` | The engine. `data/formulas.tsv` has formulas with verified results; `xls_test.cpp`, `xlsx_test.cpp` and `ods_test.cpp` build files as other programs write them; `security_test.cpp` and `robustness_test.cpp` have malicious input, `oom_test.cpp` makes every single allocation fail once, `readme/` is a project that uses the installed library with the code of its README, and `fuzz/` damages files at random. The programs in `examples/` run as tests too |
| `ext/tests` | The extension: conversions, limits, exceptions, garbage collection, callbacks, and whether it has the interface that `sharpexcel.stub.php` describes |
| `tests/Compatibility` | What PHPExcel does. These tests run with this package and with PHPExcel 1.8.2 itself |
| `tests` | Intentional differences, additions, wrong input, the installer, PDF output, the examples of the README, the published vulnerabilities of PHPExcel, and the speed of calls that are made for every row. `fuzz.php` tries random documents and values |

`make coverage` lists the lines that no test reaches. What remains are safeguards that cannot be triggered from a test, such as running out of disk space or a file of more than 4 GB.

The workflows in `.github/workflows` run all of them on every change, and `install.yml` follows the installation steps of the README on the systems it names.
