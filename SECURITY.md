# Security

## Reporting a vulnerability

Please do not publish the details in an issue. Open an issue that only asks for a private way to get in touch.

## What was tested

This document describes what was tested, what was found and what is left to your application. The tests were done during development on Linux; the package has not been audited independently.

The assumption is that Excel files, cell text, formulas and file paths may come from an attacker. Your own PHP code, and the functions you pass to `registerFunction()`, are trusted.

## Behavior by type of attack

| Attack | In this package |
|---|---|
| Zip bomb | A file that expands to more than 2 GB is not read. Lower the limit with `setMaxExpandedSize()`. |
| Exhausting memory | PHP's `memory_limit` also applies to the memory allocated by the C++ side of the extension; an operation that exceeds it throws an exception you can catch. |
| Slow formulas or files | `max_execution_time` interrupts calculating and reading too. Text is limited to 32,767 characters, arrays to 16 million elements and nested parentheses to 200. On the command line this setting is 0 (unlimited) by default. |
| XXE, entity bombs | xlsx and ods are read with the engine's own XML reader, which skips document type definitions (DOCTYPE) and knows no entities. A 2003 XML file with a DOCTYPE is refused. |
| SSRF, leaking files | Linked pictures, external workbooks and `WEBSERVICE`/`IMAGE` formulas in a file never send a request anywhere or read a file on the server. |
| `phar://`, `http://`, `php://filter` paths | `load()`, `save()` and `setPath()` accept only local files and `php://output`, `input`, `memory`, `temp`, `stdin`, `stdout`. You can allow others with `PHPExcel_Settings::allowStreamWrapper()`. |
| XSS in HTML output | Cells, sheet names, comments, fonts, format codes, document properties, headers and footers are escaped; hyperlinks keep only `http`, `https`, `mailto`, `ftp`, `tel` and addresses within the page. |
| Formulas smuggled in through CSV/HTML | Cells that start with `=` stay text on reading. Protection on writing is optional: `setEscapeFormulas(true)`. |
| Object injection | Workbooks, sheets and cells cannot be created with `unserialize()`, and no class in the package has a destructor (`__destruct`). |
| Crashing with damaged files | See the fuzzing described below. |

## What was done

Unless stated otherwise, the tests ran on builds with sanitizers that detect memory errors and undefined behavior (AddressSanitizer, UBSan, LeakSanitizer). None of them reports anything for the final version.

- **Damaged files:** more than 3 hours of libFuzzer in total; xlsx and ods parts, xls records, csv, zip, number formats and formulas were damaged, read, calculated and written again.
- **Formula functions:** each of the 456 functions was tried with more than a hundred kinds of values and nested 199 levels deep: 40 million calculations, 1.7 million of them under the sanitizers. The same functions were also run on ranges of tens of thousands of rows.
- **Dependencies:** 800,000 random tables with loops, broken cells and `INDIRECT` were compared with a plain calculator that stores nothing.
- **Readers and classes written in PHP:** `make fuzz-package` reads random HTML and Excel 2003 XML documents and calls the methods of all classes with random values. 1.7 million documents and 2.9 million calls ended with a result or a `PHPExcel_Exception`; no crash, no endless loop, no PHP warning.
- **Interface of the extension:** all methods were called 840,000 times with random and invalid values, also from callbacks and with arrays that contain themselves (PHP 8.4 and thread-safe 8.6).
- **Running out of memory:** 159 different memory limits in the extension, and every single allocation in the library made to fail in turn; each time there was an error that could be caught, and nothing leaked.
- **PHP-FPM:** 450 mixed requests to a single worker (fatal errors, timeouts, `exit`, damaged files); the worker survived, and no state or memory was carried over between requests.
- **Real files:** 268 xlsx, xls and ods files from open source projects were opened, and their 60,553 formulas recalculated.
- **Known attacks:** `tests/SecurityTest.php` (19 tests) and `ext/tests` (24 tests), on PHP 7.4 – 8.6. GitHub runs them again on every change, along with two minutes of fuzzing for the engine, one minute for the classes on every version of PHP, and the engine's tests under the sanitizers.
- **Static analysis:** cppcheck and clang-tidy.

The compiled `sharpexcel.so` is hardened (full RELRO, stack protection, non-executable stack, `_FORTIFY_SOURCE`). The bounds checks of the standard library are on as well: an overflow that was missed stops the request instead of reading memory.

## Published vulnerabilities of PHPExcel

`composer audit` lists 20 entries for PHPExcel 1.8.2, which is no longer maintained. `tests/SecurityTest.php` tries their counterparts here:

| Entries | Subject |
|---|---|
| CVE-2019-12331, 2024-45048, 2024-45293, 2024-47873, 2024-48917 | XXE with various encodings |
| CVE-2024-45290, 2024-45291 | SSRF and reading files through picture paths in a file |
| CVE-2020-7776, 2024-45046, 2024-45292, 2024-56410, 2024-56411, 2024-56412, 2025-22131, 2025-23210 | XSS in HTML output (comments, styles, hyperlinks, document properties, sheet names) |
| CVE-2024-45060, 2024-56365, 2024-56366, 2024-56408, 2024-56409 | Example files reachable from the web; this package has none |

Because of the `replace` entry, `composer audit` does not show the entries of PHPExcel for this package. Keeping PHP and the PDF libraries up to date is up to you.

## Found by the tests and fixed

The tests brought the following to light during development. All of it was fixed before the first published version and is covered by permanent tests.

- **Formulas that read past the end of an array:** a call without its fourth value, such as `=AGGREGATE(14,1,A1:A5)`, read outside the allocated memory. All values passed to functions now go through a bounds check.
- **Formulas that crashed the process:** `=1+1+...` with 20,000 terms, 100 `INDIRECT` cells calling each other, or nested names in a thread with a small stack overflowed the stack.
- **An address that used up the memory:** `getCell('A0')` called itself forever. Rows start at 1; now there is an exception.
- **Files that used up memory:** a chain of `=A1&A1` in which every cell doubles the previous one, shared formulas and strings copied for every cell, the same zip part expanded many times, a repeated column definition with `max="16384"`, an HTML table of 200 bytes whose cells span 65,535 rows.
- **Input that kept the CPU busy:** functions that went into an endless loop with a single-cell formula (`ACCRINTM`, `PRICEMAT`, `CUMIPMT`, `VDB`, `LCM`, `BINOM.INV`...), long columns with a broken first cell (22 seconds for 8,000 rows), quadratic wildcard searches and lists of merges, names and comments, hash collisions. In the parts written in PHP: huge column numbers in an Excel 2003 XML file and ranges such as `1:9223372036854775807` (an endless loop), and 300 KB of digits passed to `AdvancedValueBinder` (14 seconds).
- **A workbook changed from inside its own calculation:** in the C++ library, a custom function that deleted cells left the engine working with freed memory. The calculation is now given up. (In PHP, such changes were always refused with an exception.)
- **Injection into HTML and XML:** HTML injection through picture extensions, font names and the language attribute; the DOCTYPE of a theme copied into the new file.

The same tests also found bugs unrelated to security, which were fixed as well:

- Lookups with an empty last argument, such as `=VLOOKUP(x,A:B,2,)` and `=MATCH(x,A:A,)`, did an approximate search instead of an exact one and **could return the wrong row**.
- `VLOOKUP`, `HLOOKUP`, `MATCH` and `XLOOKUP` in ranges of more than 16 cells gave `#VALUE!` instead of `#N/A` when the value was missing, so that `IFNA` did not catch it.
- `SUBTOTAL(109,...)` did not change when a row was hidden or shown after the first calculation.
- `setBreak('A10', ...)` for a row was undone by `setBreak('D10', ...)` for a column.
- 10,000 hyperlinks took half a minute or more, as did asking 10,000 cells whether they are merged, and filling a column with a running balance and reading each result at once. Every call went through the whole list; now they take a few hundredths of a second.
- Files written as ods lost repeated spaces, and some number formats came back differently (`# ?/8`, `000-00-0000`, `0.##`).
- In files with the 1904 calendar (old Mac files), date functions such as `WORKDAY`, `WEEKNUM` and `EDATE` gave the wrong day.
- A `toArray()` call for 17 billion cells killed the PHP process; now it throws an exception that can be caught.
- A PHP-FPM worker that opened a large file did not give back hundreds of MB of memory after the request.

## What is left to your application

- Limit the size of uploaded files, and do not turn off `memory_limit` and `max_execution_time`. On a page that reads files from users, `setMaxExpandedSize(100 << 20)` is a good start.
- Do not put a file name that comes from a user directly into the path given to `load()` or `save()`; the package blocks stream wrappers, but `../../other.xlsx` is a valid local path.
- Use `setEscapeFormulas(true)` if you offer other people's data for download as CSV.
- After catching `SharpExcel\MemoryException` or `PHPExcel_Exception`, do not go on using the unfinished workbook; open it again.
- A sheet password makes editing harder; it does not hide the content.
- Do not expose the `vendor/` directory to the web.
