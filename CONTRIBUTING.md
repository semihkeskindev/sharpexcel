# Contributing to SharpExcel

Thank you for taking the time. Bug reports with an example file are as useful as code.

## Reporting a bug

Open an [issue](https://github.com/semihkeskindev/sharpexcel/issues/new/choose) and give the shortest code that shows the problem, what you expected, and what Excel or PHPExcel does. If it is about a file, attach one without private data. Security problems do not belong in an issue; see [SECURITY.md](SECURITY.md).

## Getting started

You need what the [README](README.md#requirements) lists, and also CMake 3.15 or newer. On Windows, work inside WSL.

```sh
git clone https://github.com/semihkeskindev/sharpexcel
cd sharpexcel
make test
```

`make test` builds everything under `build/` and runs the three groups of tests. Nothing is installed, and your `php.ini` is not touched. The commands you will use:

| Command | What it does |
|---|---|
| `make` | builds the extension: `build/ext-<PHP version>/modules/sharpexcel.so` |
| `make test-lib` | tests of the engine (`ext/lib/tests`), without PHP |
| `make test-ext` | tests of the extension (`ext/tests`); one of them: `make test-ext TESTS=tests/003_formulas.phpt` |
| `make test-package` | tests of the PHPExcel classes (`tests`), with PHPUnit; one of them: `make test-package TESTS=tests/SecurityTest.php` |
| `make test-original` | runs `tests/Compatibility` with PHPExcel 1.8.2 itself (needs PHP 7.4) |
| `make coverage` | runs all tests and lists the lines that none of them reaches (needs `gcovr` and the PHP extension `pcov`); fails below 98% |
| `make format` | formats the C++ and PHP code |
| `make check` | fails if something is not formatted |
| `make sanitize` | tests of the engine with the address and undefined behavior sanitizers |
| `make fuzz` | feeds damaged files and formulas to the engine for a minute (needs `clang++`) |
| `make fuzz-package` | feeds random documents to the readers written in PHP, and random values to all methods of the classes; `FUZZ_SEED=2` tries others |

- For another version of PHP: `make test PHP_CONFIG=/usr/bin/php-config8.4`. `vendor/` is made for one version, so Composer runs again after switching.
- If your PHP already loads an installed `sharpexcel`, turn it off while you work: `make test-package` would test the installed one.
- `make format` needs clang-format 23.1.8, the version the CI uses; other versions format some lines differently. `pipx install clang-format==23.1.8` installs it.

## Where things are

| Directory | Content | Language |
|---|---|---|
| `src/PHPExcel/` | The classes of PHPExcel, one per file, with their original names | PHP |
| `src/Compat/` | What these classes share; not meant for users | PHP |
| `ext/*.cpp` | The PHP extension: converts values between PHP and the engine | C++ |
| `ext/sharpexcel.stub.php` | The interface of the extension; two header files are generated from it | PHP |
| `ext/lib/include/sharpexcel/` | The public interface of the engine | C++ |
| `ext/lib/src/` | The engine: `core` (cells, styles), `formula` (parsing), `calc` (functions), `io` (file formats), `locale` (languages), `util` | C++ |

[docs/architecture.md](docs/architecture.md) explains how these parts work together. Look for the lowest layer in which your change makes sense: a wrong result of a formula is fixed in `ext/lib`, and an option PHPExcel has and we lack usually in `src/PHPExcel`.

## Common changes

**An Excel function.** Add a line to the table of its subject in `ext/lib/src/calc/functions_*.cpp`; `function.hpp` describes the fields.

- If the function came with Excel 2010 or later, add its name to `kFutureFunctions` in `ext/lib/src/formula/rewrite.cpp` too, because files need a prefix for it. That list is sorted.
- A loop over many values has to call `c.context.engine.poll()`, so that `max_execution_time` can interrupt it.
- Add a few lines to `ext/lib/tests/data/formulas.tsv`: the formula, the type of the result (`n` number, `s` text, `b` boolean, `e` error) and the result that Excel or LibreOffice gives.

**A language.** Copy a file in `ext/lib/src/locale/`, translate it and add it to the list in `locale.cpp`. A test checks that every function name can be translated in both directions.

**A method of the extension.** Declare it in `ext/sharpexcel.stub.php`, run `make arginfo` (with PHP 8.5 or newer, because the generator of older versions gives a different result), and write the method in `ext/workbook.cpp` or `ext/worksheet.cpp`. The rules at the top of `ext/runtime.hpp` are important: the body of every method goes inside `run()`, and calls that use PHP's memory inside `protect()`.

**A difference from PHPExcel.** Fix it in `src/PHPExcel/` and add a test to the class of its subject in `tests/Compatibility`. These tests also run with PHPExcel itself, so they may only expect what PHPExcel does. A difference that is intended goes into `tests/DifferencesTest.php` and the list in the README, and something PHPExcel does not have into `tests/AdditionsTest.php`. Do not copy code from PHPExcel or PhpSpreadsheet: PHPExcel has a different license (LGPL), and this project was written without its source.

**A file that crashes the engine or keeps it busy.** Add the smallest version of the file to `ext/lib/tests/security_test.cpp`, then fix it.

**A file that is read wrongly.** `xls_test.cpp`, `xlsx_test.cpp` and `ods_test.cpp` in `ext/lib/tests` build such files record by record or part by part, so there is no need to add the file itself.

## Rules

- Everything is in English: names, comments, messages and commit messages. Behavior must not depend on one language or country; if it differs between them, it belongs in `ext/lib/src/locale/`.
- A change in behavior comes with a test that fails without it.
- Files are untrusted. A size or an index that is read from a file is checked before it is used, and memory that grows without a counterpart in the file is taken from a `Budget` (`ext/lib/src/util/guard.hpp`).
- The engine uses no other libraries, and does not know about PHP.
- The PHP code has to run on PHP 7.4, and the C++ code has to compile as C++17 with GCC 9, Clang and MSVC.
- `make format` decides about the style. A comment says what the code cannot: why something is done, or what Excel does.

## Sending a change

1. Create a branch and keep the change about one thing.
2. Run `make format` and `make test`.
3. Open a pull request that says what changes and why, and what users will notice. GitHub tests it with every supported version of PHP on Linux, macOS and ARM, and the engine on Windows.

By contributing you agree that your work is published under the [MIT license](LICENSE).

## Releasing a version

For maintainers. The version number is in three places, and a test checks that they are the same: `ext/lib/CMakeLists.txt`, `ext/php_sharpexcel.h` and `ext/composer.json`. Change it there, commit, and create a release named `v1.2.3` on GitHub, from where Packagist takes it over. Its description says what has changed for users; there is no other change log.
