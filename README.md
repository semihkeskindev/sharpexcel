# SharpExcel

[![CI](https://github.com/semihkeskindev/sharpexcel/actions/workflows/ci.yml/badge.svg)](https://github.com/semihkeskindev/sharpexcel/actions/workflows/ci.yml)

A drop-in replacement for PHPExcel. Class and method names are the same (`new PHPExcel()`, `PHPExcel_IOFactory::load()`...), but files are read, written and calculated by `sharpexcel`, a PHP extension written in C++. It reads and writes xlsx, xls, ods and csv, and works with PHP 7.4 – 8.6.

```php
$workbook = new PHPExcel();
$sheet = $workbook->getActiveSheet();
$sheet->fromArray([['Product', 'Quantity', 'Price', 'Amount'], ['Tea', 120, 45.5, '=B2*C2']]);
$sheet->getStyle('A1:D1')->getFont()->setBold(true);
PHPExcel_IOFactory::createWriter($workbook, 'Excel2007')->save('sales.xlsx');
```

## Requirements

SharpExcel has two parts and you need both: a PHP extension that does the work, and a Composer package with the PHPExcel classes. The extension is built on your machine from the source in the package, so a compiler has to be there before you start.

| | |
|---|---|
| PHP | 7.4 – 8.6, 64-bit, with `dom`, `libxml` and `mbstring` |
| Composer | version 2 |
| To build the extension | a C++17 compiler (GCC 9 or newer, or a recent Clang), `make`, `autoconf` and the development files of PHP (`phpize`, `php-config`) |
| Operating system | Linux or macOS; on Windows inside WSL or Docker |
| Not possible on | ordinary shared hosting, because you cannot install PHP extensions there |

Optional: `gd` for pictures drawn in memory, and `mpdf/mpdf` for PDF files. Building takes a minute or two and up to 400 MB of memory for each compiler process.

## Installation

Open the section for your system. Each one starts with what has to be installed, and ends with a project that is ready to use. If your project does not have a `composer.json` yet, run `composer init` in it before the second step.

<details>
<summary><b>Linux</b></summary>

**1. Install the requirements**

```sh
# Debian, Ubuntu
sudo apt update
sudo apt install php-cli php-dev php-mbstring php-xml g++ make autoconf composer git unzip

# Fedora, AlmaLinux, Rocky Linux (the last two need "sudo dnf install epel-release" first, for Composer)
sudo dnf install php-cli php-devel php-mbstring php-xml gcc-c++ make autoconf composer git unzip

# Arch Linux
sudo pacman -S --needed php composer base-devel git unzip

# Alpine (use the numbers of your PHP version)
sudo apk add php85 php85-dev php85-dom php85-mbstring composer g++ make autoconf git
```

If you have several versions of PHP, install the development package of the one your site uses, such as `php8.4-dev`.

**2. Add the package to your project**

```sh
composer config repositories.sharpexcel vcs https://github.com/semihkeskindev/sharpexcel
composer remove phpoffice/phpexcel      # only if it is installed
composer require semihkeskindev/sharpexcel:dev-main
```

**3. Build the extension and turn it on**

```sh
sudo vendor/bin/sharpexcel-install --enable
```

For another version of PHP, add `--php-config=/usr/bin/php-config8.4`; on a server with little memory, add `--jobs=1`. Without `sudo` the command builds the extension and prints what is left to do.

**4. Restart PHP and check**

```sh
sudo systemctl restart php8.3-fpm       # or apache2, httpd, php-fpm
php -m | grep sharpexcel
```
</details>

<details>
<summary><b>macOS</b></summary>

**1. Install the requirements** ([Homebrew](https://brew.sh) is needed for the second line)

```sh
xcode-select --install                  # the compiler and make
brew install php composer autoconf
```

Use the PHP of Homebrew: `php --version` has to show the version you have just installed.

**2. Add the package to your project**

```sh
composer config repositories.sharpexcel vcs https://github.com/semihkeskindev/sharpexcel
composer remove phpoffice/phpexcel      # only if it is installed
composer require semihkeskindev/sharpexcel:dev-main
```

**3. Build the extension and turn it on** (without `sudo`; the directories of Homebrew belong to you)

```sh
vendor/bin/sharpexcel-install --enable
```

**4. Restart PHP and check**

```sh
brew services restart php               # only if PHP runs as a service
php -m | grep sharpexcel
```
</details>

<details>
<summary><b>Windows</b></summary>

PHP for Windows (`php.exe`, XAMPP, Laragon, WampServer) cannot load the extension. There are two ways that work on Windows 11 and on Windows 10 from version 2004.

**With WSL**, the Linux that comes with Windows:

1. Open PowerShell as administrator and run the command below, then restart the computer if it asks you to.
   ```powershell
   wsl --install
   ```
2. Open **Ubuntu** from the Start menu and choose a user name and a password.
3. Continue in that window with the **Linux** section above, using the lines for Ubuntu.

Keep your project in the Linux file system (such as `~/my-project`; in Explorer it is under `\\wsl.localhost\Ubuntu\home`), because PHP is slow on the files under `/mnt/c`. A site you start with `php -S localhost:8000` opens in your Windows browser at `http://localhost:8000`.

**With Docker Desktop**: nothing else has to be installed, not even PHP. Continue with the **Docker** section below.
</details>

<details>
<summary><b>Docker</b> (the same on Linux, macOS and Windows)</summary>

**1. Install** [Docker Desktop](https://docs.docker.com/get-started/get-docker/), or Docker Engine on a Linux server.

**2. Add the package to your project.** Run this in the project directory (in a terminal or in PowerShell):

```sh
docker run --rm -v "${PWD}:/app" composer:2 composer config repositories.sharpexcel vcs https://github.com/semihkeskindev/sharpexcel
docker run --rm -v "${PWD}:/app" composer:2 composer require semihkeskindev/sharpexcel:dev-main
```

**3. Build the extension into your image.** With this `Dockerfile`, and `vendor` in a file named `.dockerignore`:

```dockerfile
FROM php:8.5-apache
RUN apt-get update && apt-get install -y --no-install-recommends git unzip && rm -rf /var/lib/apt/lists/*
COPY --from=composer:2 /usr/bin/composer /usr/local/bin/composer

WORKDIR /var/www/html
COPY composer.json composer.lock ./
RUN composer install --no-dev --no-autoloader && vendor/bin/sharpexcel-install --enable

COPY . .
RUN composer dump-autoload --no-dev --optimize
```

The `cli` and `fpm` images work the same way. On the Alpine images, replace the second line with `RUN apk add --no-cache $PHPIZE_DEPS libstdc++ git unzip`.

**4. Start it and check**

```sh
docker build -t my-app .
docker run --rm my-app php -m           # "sharpexcel" has to be in the list
docker run --rm -p 8000:80 my-app       # http://localhost:8000
```
</details>

<details>
<summary>Other ways to install the extension</summary>

By hand, after adding the package with Composer:

```sh
cp -r vendor/semihkeskindev/sharpexcel/ext /tmp/sharpexcel-ext && cd /tmp/sharpexcel-ext
phpize && ./configure && make -j2 && make test && sudo make install
```

and then `extension=sharpexcel` in your `php.ini`.

With [PIE](https://github.com/php/pie):

```sh
pie repository:add path vendor/semihkeskindev/sharpexcel/ext
pie install semihkeskindev/ext-sharpexcel
```

A compiled `sharpexcel.so` can be copied to other servers with the same operating system, processor and PHP version.
</details>

Good to know:

- `sharpexcel-install` downloads nothing: it builds the source inside the package, tries it, copies it to PHP's extension directory and writes an ini file.
- After updating the package or PHP itself, run `sharpexcel-install --enable --force` again.
- `composer require ext-sharpexcel` is optional; with it, `composer install` stops early on a server that does not have the extension.
- Other packages that require `phpoffice/phpexcel` work with this one too (`replace`).

## Moving an existing project

- With Composer, most code runs unchanged; the differences are listed below.
- Delete lines such as `require_once '.../PHPExcel/Classes/PHPExcel.php'`. If you do not use Composer, write `require '.../sharpexcel/src/autoload.php'` instead.
- Memory settings such as `PHPExcel_Settings::setCacheStorageMethod()` are accepted but have no effect; cells are kept on the C++ side, not in PHP's memory.

### How compatibility was measured

- PHPExcel 1.8.2's own unit tests were run with both libraries in the same environment: of 3,829 tests, 214 fail in PHPExcel and 192 in this package. Most of the 60 tests that fail only here expect values in which PHPExcel differs from Excel.
- 250 real files were read with both libraries, and 19,091 cells were compared along with their formats and settings. This package opened all of the files and PHPExcel 244; the differences that remain in xls and xlsx are things PHPExcel cannot read or gets wrong.
- PHPExcel's example scripts were run and their output was compared with the originals.
- The tests in `tests/Compatibility` also pass with PHPExcel itself: they expect nothing that PHPExcel does not do. GitHub checks both.

### Intentional differences

- **References in formulas move correctly.** When rows or columns are inserted or deleted, formulas on other sheets, references with `$` and conditional formats are updated too, and a reference to a deleted cell becomes `#REF!`. PHPExcel left these as they were.
- **CSV and HTML cells that start with `=` are text**, not formulas.
- **Looking does not change anything.** `getCell('Z99')` does not create a cell, and `getStyle()` does not change the active sheet.
- **Whole numbers read from a file are `int`** (`5`), where PHPExcel gives `float` (`5.0`). This only matters for code that compares with `===` or calls `is_float()`.
- **xlsx files contain the results of formulas**, so that other programs can read them. In PHPExcel this has to be turned on; to write only the formulas, call `$writer->setPreCalculateFormulas(false)`.
- Circular formulas throw an exception; there is no iterative calculation.
- Where PHPExcel and Excel disagree (bonds, dates and similar functions), you get Excel's result. `MAXIF`/`MINIF` do not exist (nor do they in Excel; use `MAXIFS`).
- 3D charts are written as flat ones; bubble and surface charts are not supported.
- SYLK and Gnumeric files cannot be read.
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

## Contributing

Bug reports, corrections and new features are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) explains how to build and test the project, and [docs/architecture.md](docs/architecture.md) how it is put together. In short:

```sh
git clone https://github.com/semihkeskindev/sharpexcel && cd sharpexcel
make test                               # builds the engine and the extension, and runs all tests
make coverage                           # shows the lines that no test reaches
```

| Directory | Content |
|---|---|
| `src/`, `bin/`, `tests/` | The Composer package: PHPExcel classes, installer, compatibility and security tests |
| `ext/` | The PHP extension |
| `ext/lib/` | The engine: a C++17 library that can also be used without PHP ([documentation](ext/lib/README.md)) |
| `docs/` | How the parts work together |

Every change is tested on GitHub with PHP 7.4 – 8.6 on Linux, on macOS and on ARM processors; the engine is also tested on Windows. The tests reach at least 98% of the lines of the engine, of the extension and of the PHP classes; with less, the check on GitHub fails. The output has not been opened in Microsoft Excel itself (it was checked with LibreOffice, openpyxl, xlrd and the ISO schema), so when you first use it, open one of your files in your own Excel and have a look.

## License

[MIT](LICENSE). The source code of PHPExcel was not copied; class and method names, constants and error messages are the same for compatibility. The function names in other languages come from PhpSpreadsheet ([notice](ext/THIRD-PARTY.md)). This project is not affiliated with PHPOffice or Microsoft.
