# SharpExcel

A drop-in replacement for PHPExcel. Class and method names are the same (`new PHPExcel()`, `PHPExcel_IOFactory::load()`...), but files are read, written and calculated by `sharpexcel`, a PHP extension written in C++. It reads and writes xlsx, xls, ods and csv, and works with PHP 7.4 – 8.6.

```php
$workbook = new PHPExcel();
$sheet = $workbook->getActiveSheet();
$sheet->fromArray([['Product', 'Quantity', 'Price', 'Amount'], ['Tea', 120, 45.5, '=B2*C2']]);
$sheet->getStyle('A1:D1')->getFont()->setBold(true);
PHPExcel_IOFactory::createWriter($workbook, 'Excel2007')->save('sales.xlsx');
```

## Installation

There are two parts, and you need both: the Composer package (PHP) and the extension (`sharpexcel.so`).

**1. Add the package to your project.** It is not on Packagist yet, so tell Composer about the repository once:

```sh
composer config repositories.sharpexcel vcs https://github.com/semihkeskindev/sharpexcel
composer remove phpoffice/phpexcel      # if it is installed
composer require semihkeskindev/sharpexcel:dev-main
```

Other packages that require `phpoffice/phpexcel` work with this one too (`replace`).

**2. Build the extension and turn it on.** This needs a compiler and the development files of PHP (Debian/Ubuntu: `sudo apt install g++ make autoconf php-dev`):

```sh
sudo vendor/bin/sharpexcel-install --enable
```

The command downloads nothing: it builds the source inside the package, tries it, copies it to PHP's extension directory and writes the ini file. It also works without root: `vendor/bin/sharpexcel-install` builds the extension and prints the command that installs it. Use `--php-config=/usr/bin/php-config8.4` for another version of PHP and `--jobs=1` on a server with little memory.

**3. Check the result** and restart PHP-FPM or Apache:

```sh
php -m | grep sharpexcel
composer require ext-sharpexcel     # optional: "composer install" stops early on servers without the extension
```

<details><summary>Other ways to install</summary>

By hand:

```sh
cp -r vendor/semihkeskindev/sharpexcel/ext /tmp/sharpexcel-ext && cd /tmp/sharpexcel-ext
phpize && ./configure && make -j2 && make test && sudo make install
echo "extension=sharpexcel" | sudo tee /etc/php/8.3/mods-available/sharpexcel.ini && sudo phpenmod sharpexcel
```

Docker (official `php` image; on the Alpine variants, run `apk add --no-cache libstdc++` first):

```dockerfile
COPY vendor/semihkeskindev/sharpexcel/ext /usr/src/php/ext/sharpexcel
RUN docker-php-ext-install sharpexcel
```

[PIE](https://github.com/php/pie):

```sh
pie repository:add path vendor/semihkeskindev/sharpexcel/ext
pie install semihkeskindev/ext-sharpexcel
```

A compiled `sharpexcel.so` can be copied to other servers with the same operating system, processor and PHP version.
</details>

**It does not work on shared hosting:** you need a server where you can install extensions (a VPS, Docker, your own machine). PHP has to be 64-bit. Windows is not supported; use WSL.

## Moving an existing project

- With Composer, most code runs unchanged; the differences are listed below.
- Delete lines such as `require_once '.../PHPExcel/Classes/PHPExcel.php'`. If you do not use Composer, write `require '.../sharpexcel/src/autoload.php'` instead.
- Memory settings such as `PHPExcel_Settings::setCacheStorageMethod()` are accepted but have no effect; cells are kept on the C++ side, not in PHP's memory.

### How compatibility was measured

- PHPExcel 1.8.2's own unit tests were run with both libraries in the same environment: of 3,829 tests, 214 fail in PHPExcel and 192 in this package. Most of the 60 tests that fail only here expect values in which PHPExcel differs from Excel.
- 250 real files were read with both libraries, and 19,091 cells were compared along with their formats and settings. This package opened all of the files and PHPExcel 244; the differences that remain in xls and xlsx are things PHPExcel cannot read or gets wrong.
- PHPExcel's example scripts were run and their output was compared with the originals.

### Intentional differences

- **References in formulas move correctly.** When rows or columns are inserted or deleted, formulas on other sheets, references with `$` and conditional formats are updated too, and a reference to a deleted cell becomes `#REF!`. PHPExcel left these as they were.
- **CSV and HTML cells that start with `=` are text**, not formulas.
- **Looking does not change anything.** `getCell('Z99')` does not create a cell, and `getStyle()` does not change the active sheet.
- Circular formulas throw an exception; there is no iterative calculation.
- Where PHPExcel and Excel disagree (bonds, dates and similar functions), you get Excel's result. `MAXIF`/`MINIF` do not exist (nor do they in Excel; use `MAXIFS`).
- 3D charts are written as flat ones; bubble and surface charts are not supported.
- SYLK and Gnumeric files cannot be read, and `setLocale()` only accepts `tr` and `en`.
- Workbook objects cannot be passed to `serialize()`; store them as files (`$workbook->toString('Excel2007')`).
- Some settings are kept but not written to files: pictures in headers and footers, shadows of drawings, macros and the ribbon, decorations of chart axes.
- As with PHPExcel, PDF output needs a separate library: `composer require mpdf/mpdf`. TCPDF 6–7 and Dompdf 3 work too (`PHPExcel_Settings::setPdfRenderer`); generate the fonts of TCPDF 7 with the command in its own documentation.

### Additions

```php
$bytes = $workbook->toString('Excel2007');         // without writing to disk
$workbook = PHPExcel_IOFactory::loadString($bytes); // from a database or a request
$reader->setMaxExpandedSize(50 << 20);             // limit on the expanded size, against zip bombs
$csv->setEscapeFormulas(true);                     // protects whoever opens the CSV in Excel from formula injection
PHPExcel_Calculation::getInstance($workbook)->registerFunction('VAT', function ($amount, $rate = 0.2) { return $amount * $rate; });
$native = $workbook->getNativeWorkbook();          // the extension's own, simpler interface (ext/sharpexcel.stub.php)
```

456 Excel functions are calculated, including ones PHPExcel does not have, such as XLOOKUP, IFS and TEXTJOIN. `.ods` files can be written too (`createWriter($workbook, 'OpenDocument')`).

## Speed

The same PHP code with one million cells (100,000 rows of 8 values and 2 formulas), PHP 7.4, on a virtual machine with a 2.1 GHz Xeon:

| | PHPExcel 1.8.2 | This package |
|---|--:|--:|
| Filling the cells | 2.9 s | 0.5 s |
| Calculating and writing xlsx | 7.0 s | 1.9 s |
| Reading xlsx | 5.4 s | 0.5 s |
| `toArray()` | 8.8 s | 0.7 s |
| Peak memory | 1.7 GB | 275 MB |

In code that visits cells one by one, PHP's own overhead dominates; `fromArray()` and `toArray()` are the fastest way.

## Security

There are tests for all 20 published vulnerabilities of PHPExcel 1.8.2 (XXE, SSRF, XSS). [SECURITY.md](SECURITY.md) describes what was tested and how, and what is left to your application.

## Tests

```sh
php tests/run.php                                      # the package: compatibility and security
cd ext && phpize && ./configure && make && make test   # the extension
```

Tested on x86-64 with Ubuntu 24.04 (PHP 7.4 – 8.6) and Alpine 3.25 (PHP 8.5). Not tested: ARM processors, macOS, the official Docker image, and opening the output in Microsoft Excel itself (it was checked with openpyxl, xlrd and the ISO schema). When you first use it, open one of your files in your own Excel and have a look.

## Repository layout

| Directory | Content |
|---|---|
| `src/`, `bin/`, `tests/` | The Composer package: PHPExcel classes, installer, compatibility and security tests |
| `ext/` | The PHP extension |
| `ext/lib/` | The engine: a C++17 library that can also be used without PHP ([documentation](ext/lib/README.md)) |

## License

[MIT](LICENSE). The source code of PHPExcel was not copied; class and method names, constants and error messages are the same for compatibility. This project is not affiliated with PHPOffice or Microsoft.
