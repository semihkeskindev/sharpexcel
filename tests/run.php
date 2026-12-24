<?php

/**
 * Tests of the package; no other library is needed: php tests/run.php [part of a name]
 * The extension's own tests are in ext/tests (make test).
 */

if (PHP_SAPI !== 'cli') {
    exit;  // must not be runnable from here if the vendor directory was exposed to the web by mistake
}
error_reporting(E_ALL);
ini_set('display_errors', '1');
set_error_handler(static function ($type, $message, $file, $line) {
    if (error_reporting() & $type) {
        throw new ErrorException($message, 0, $type, $file, $line);
    }
});

if (!extension_loaded('sharpexcel')) {
    fwrite(STDERR, "The sharpexcel extension is not loaded: php -d extension=.../sharpexcel.so tests/run.php\n");
    exit(1);
}
if (!class_exists(PHPExcel::class)) {
    require __DIR__ . '/../src/autoload.php';
}

final class Test
{
    /** @var array<string, callable> */
    public static $tests = [];

    /** @var int */
    public static $checks = 0;

    /** @var string */
    public static $directory;
}

function test(string $name, callable $body): void
{
    Test::$tests[$name] = $body;
}

function equal($expected, $actual, string $label = ''): void
{
    ++Test::$checks;
    $same = is_float($expected) && is_numeric($actual) ? abs($expected - $actual) < 1e-9 * max(1, abs($expected)) : $expected === $actual;
    if (!$same) {
        throw new Exception(($label === '' ? '' : "$label: ") . 'expected ' . var_export($expected, true) . ', got ' . var_export($actual, true));
    }
}

function check($condition, string $label = ''): void
{
    equal(true, (bool) $condition, $label);
}

function throws(string $class, callable $f, string $part = ''): void
{
    try {
        $f();
    } catch (Throwable $e) {
        ++Test::$checks;
        if (!$e instanceof $class || ($part !== '' && stripos($e->getMessage(), $part) === false)) {
            throw new Exception("expected $class ($part), got " . get_class($e) . ': ' . $e->getMessage(), 0, $e);
        }

        return;
    }
    throw new Exception("expected $class, but nothing was thrown");
}

/**
 * Zips the files without compression (needs neither the zlib nor the zip extension). @param array<string,
 * string> $files
 */
function archive(array $files): string
{
    $body = $directory = '';
    foreach ($files as $name => $content) {
        $common = pack('vvvvvVVVvv', 20, 0, 0, 0, 0, crc32($content), strlen($content), strlen($content), strlen($name), 0);
        $directory .= "PK\x01\x02" . pack('v', 20) . $common . pack('vvvVV', 0, 0, 0, 0, strlen($body)) . $name;
        $body .= "PK\x03\x04" . $common . $name . $content;
    }

    return $body . $directory . "PK\x05\x06" . pack('vvvvVVv', 0, 0, count($files), count($files), strlen($directory), strlen($body), 0);
}

/** The smallest xlsx, built by hand; $extra adds or replaces parts. @param array<string, string> $extra */
function xlsx(array $extra = [], string $sheet = '<row r="1"><c r="A1" t="inlineStr"><is><t>okay</t></is></c></row>', string $afterData = ''): string
{
    $name = 'http://schemas.openxmlformats.org/';

    return archive($extra + [
        '[Content_Types].xml' => '<Types xmlns="' . $name . 'package/2006/content-types"/>',
        '_rels/.rels' => relationships(['rId1' => ['officeDocument', 'xl/workbook.xml']]),
        'xl/workbook.xml' => '<workbook xmlns="' . $name . 'spreadsheetml/2006/main" xmlns:r="' . $name . 'officeDocument/2006/relationships"><sheets><sheet name="S" sheetId="1" r:id="rId1"/></sheets></workbook>',
        'xl/_rels/workbook.xml.rels' => relationships(['rId1' => ['worksheet', 'worksheets/sheet1.xml'], 'rId2' => ['sharedStrings', 'sharedStrings.xml']]),
        'xl/sharedStrings.xml' => '<sst xmlns="' . $name . 'spreadsheetml/2006/main"><si><t>shared</t></si></sst>',
        'xl/worksheets/sheet1.xml' => '<worksheet xmlns="' . $name . 'spreadsheetml/2006/main" xmlns:r="' . $name . 'officeDocument/2006/relationships"><sheetData>' . $sheet . '</sheetData>' . $afterData . '</worksheet>',
    ]);
}

/** @param array<string, array> $relations id => [type, target, external?] */
function relationships(array $relations): string
{
    $xml = '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">';
    foreach ($relations as $id => $i) {
        $xml .= '<Relationship Id="' . $id . '" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/' . $i[0] . '" Target="' . htmlspecialchars($i[1]) . '"' . (empty($i[2]) ? '' : ' TargetMode="External"') . '/>';
    }

    return $xml . '</Relationships>';
}

/** Temporary file that is deleted when the tests end */
function temporary(string $name): string
{
    return Test::$directory . '/' . $name;
}

Test::$directory = sys_get_temp_dir() . '/sharpexcel-test-' . bin2hex(random_bytes(6));
mkdir(Test::$directory, 0700);
register_shutdown_function(static function () {
    array_map('unlink', glob(Test::$directory . '/{,.}[!.]*', GLOB_BRACE) ?: []);
    @rmdir(Test::$directory);
});

foreach (glob(__DIR__ . '/*_test.php') as $file) {
    require $file;
}

$failed = 0;
foreach (Test::$tests as $name => $body) {
    if (isset($argv[1]) && strpos($name, $argv[1]) === false) {
        continue;
    }
    try {
        $body();
    } catch (Throwable $e) {
        ++$failed;
        echo "FAILED $name\n  ", get_class($e), ': ', $e->getMessage(), "\n";
        foreach ($e->getTrace() as $step) {
            if (isset($step['file']) && substr($step['file'], -9) === '_test.php') {
                echo '  ', basename($step['file']), ':', $step['line'], "\n";
                break;
            }
        }
    }
}
echo count(Test::$tests), ' tests, ', Test::$checks, " checks passed, $failed failures\n";
exit($failed ? 1 : 0);
