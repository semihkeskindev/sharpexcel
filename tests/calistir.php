<?php

/**
 * Paketin testleri; ek kütüphane gerekmez: php tests/calistir.php [ad parçası]
 * Eklentinin kendi testleri ext/tests klasöründedir (make test).
 */

if (PHP_SAPI !== 'cli') {
    exit;  // vendor klasörü yanlışlıkla web'e açılmışsa buradan çalıştırılamasın
}
error_reporting(E_ALL);
ini_set('display_errors', '1');
set_error_handler(static function ($tur, $mesaj, $dosya, $satir) {
    if (error_reporting() & $tur) {
        throw new ErrorException($mesaj, 0, $tur, $dosya, $satir);
    }
});

if (!extension_loaded('sharpexcel')) {
    fwrite(STDERR, "sharpexcel eklentisi yüklü değil: php -d extension=.../sharpexcel.so tests/calistir.php\n");
    exit(1);
}
if (!class_exists(PHPExcel::class)) {
    require __DIR__ . '/../src/autoload.php';
}

final class Test
{
    /** @var array<string, callable> */
    public static $testler = [];

    /** @var int */
    public static $denetim = 0;

    /** @var string */
    public static $klasor;
}

function test(string $ad, callable $govde): void
{
    Test::$testler[$ad] = $govde;
}

function esit($beklenen, $gercek, string $ne = ''): void
{
    ++Test::$denetim;
    $ayni = is_float($beklenen) && is_numeric($gercek) ? abs($beklenen - $gercek) < 1e-9 * max(1, abs($beklenen)) : $beklenen === $gercek;
    if (!$ayni) {
        throw new Exception(($ne === '' ? '' : "$ne: ") . 'beklenen ' . var_export($beklenen, true) . ', gelen ' . var_export($gercek, true));
    }
}

function dogru($kosul, string $ne = ''): void
{
    esit(true, (bool) $kosul, $ne);
}

function hata(string $sinif, callable $f, string $parca = ''): void
{
    try {
        $f();
    } catch (Throwable $e) {
        ++Test::$denetim;
        if (!$e instanceof $sinif || ($parca !== '' && stripos($e->getMessage(), $parca) === false)) {
            throw new Exception("beklenen $sinif ($parca), gelen " . get_class($e) . ': ' . $e->getMessage(), 0, $e);
        }

        return;
    }
    throw new Exception("beklenen $sinif gelmedi");
}

/** Dosyaları sıkıştırmadan zip'ler (zlib ve zip eklentisi gerekmez). @param array<string, string> $dosyalar */
function paket(array $dosyalar): string
{
    $govde = $dizin = '';
    foreach ($dosyalar as $ad => $icerik) {
        $ortak = pack('vvvvvVVVvv', 20, 0, 0, 0, 0, crc32($icerik), strlen($icerik), strlen($icerik), strlen($ad), 0);
        $dizin .= "PK\x01\x02" . pack('v', 20) . $ortak . pack('vvvVV', 0, 0, 0, 0, strlen($govde)) . $ad;
        $govde .= "PK\x03\x04" . $ortak . $ad . $icerik;
    }

    return $govde . $dizin . "PK\x05\x06" . pack('vvvvVVv', 0, 0, count($dosyalar), count($dosyalar), strlen($dizin), strlen($govde), 0);
}

/** Elle kurulan en küçük xlsx; $ek ile parça eklenir ya da değiştirilir. @param array<string, string> $ek */
function xlsx(array $ek = [], string $sayfa = '<row r="1"><c r="A1" t="inlineStr"><is><t>tamam</t></is></c></row>', string $sayfaSonu = ''): string
{
    $ad = 'http://schemas.openxmlformats.org/';

    return paket($ek + [
        '[Content_Types].xml' => '<Types xmlns="' . $ad . 'package/2006/content-types"/>',
        '_rels/.rels' => iliski(['rId1' => ['officeDocument', 'xl/workbook.xml']]),
        'xl/workbook.xml' => '<workbook xmlns="' . $ad . 'spreadsheetml/2006/main" xmlns:r="' . $ad . 'officeDocument/2006/relationships"><sheets><sheet name="S" sheetId="1" r:id="rId1"/></sheets></workbook>',
        'xl/_rels/workbook.xml.rels' => iliski(['rId1' => ['worksheet', 'worksheets/sheet1.xml'], 'rId2' => ['sharedStrings', 'sharedStrings.xml']]),
        'xl/sharedStrings.xml' => '<sst xmlns="' . $ad . 'spreadsheetml/2006/main"><si><t>ortak</t></si></sst>',
        'xl/worksheets/sheet1.xml' => '<worksheet xmlns="' . $ad . 'spreadsheetml/2006/main" xmlns:r="' . $ad . 'officeDocument/2006/relationships"><sheetData>' . $sayfa . '</sheetData>' . $sayfaSonu . '</worksheet>',
    ]);
}

/** @param array<string, array> $iliskiler kimlik => [tür, hedef, dışarıda mı] */
function iliski(array $iliskiler): string
{
    $xml = '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">';
    foreach ($iliskiler as $kimlik => $i) {
        $xml .= '<Relationship Id="' . $kimlik . '" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/' . $i[0] . '" Target="' . htmlspecialchars($i[1]) . '"' . (empty($i[2]) ? '' : ' TargetMode="External"') . '/>';
    }

    return $xml . '</Relationships>';
}

/** Test bitince silinen geçici dosya */
function gecici(string $ad): string
{
    return Test::$klasor . '/' . $ad;
}

Test::$klasor = sys_get_temp_dir() . '/sharpexcel-test-' . bin2hex(random_bytes(6));
mkdir(Test::$klasor, 0700);
register_shutdown_function(static function () {
    array_map('unlink', glob(Test::$klasor . '/{,.}[!.]*', GLOB_BRACE) ?: []);
    @rmdir(Test::$klasor);
});

foreach (glob(__DIR__ . '/*_test.php') as $dosya) {
    require $dosya;
}

$hatali = 0;
foreach (Test::$testler as $ad => $govde) {
    if (isset($argv[1]) && strpos($ad, $argv[1]) === false) {
        continue;
    }
    try {
        $govde();
    } catch (Throwable $e) {
        ++$hatali;
        echo "BAŞARISIZ $ad\n  ", get_class($e), ': ', $e->getMessage(), "\n";
        foreach ($e->getTrace() as $adim) {
            if (isset($adim['file']) && substr($adim['file'], -9) === '_test.php') {
                echo '  ', basename($adim['file']), ':', $adim['line'], "\n";
                break;
            }
        }
    }
}
echo count(Test::$testler), ' test, ', Test::$denetim, " denetim geçti, $hatali hata\n";
exit($hatali ? 1 : 0);
