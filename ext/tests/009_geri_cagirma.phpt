--TEST--
Formülden PHP işlevi çağırma: değerler, istisna, yeniden giriş, exit
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
$s->fromArray([[1, 2, 3], ['a', true, null]]);
$kitap->registerFunction('GOSTER', function (...$a) { return goster($a); }, 1);
echo $kitap->calculate('=GOSTER(A1,"x",TRUE,1/2)', $s), "\n", $kitap->calculate('=GOSTER(A1:C2)', $s), "\n";
$kitap->registerFunction('KDV', function ($tutar, $oran = 0.2) { return $tutar * $oran; }, 1, 2);
// Hatalı argümanda işlev çağrılmaz.
echo $kitap->calculate('=KDV(A2+100)', $s), ' ', $kitap->calculate('=KDV(100)', $s), ' ', $kitap->calculate('=SUM(KDV(100,0.1),1)', $s), "\n";
dene(function () use ($kitap, $s) { $kitap->calculate('=KDV()', $s); });
$kitap->registerFunction('DIZI', function () { return [[1, 2], [3, 4]]; });
dene(function () use ($kitap, $s) { $kitap->calculate('=SUM(DIZI())', $s); });
$kitap->registerFunction('PATLA', function () { throw new LogicException('içeriden'); });
dene(function () use ($kitap, $s) { $kitap->calculate('=1+PATLA()', $s); });
// Hesap sürerken kitabı değiştirmek yasaktır, okumak serbesttir.
$kitap->registerFunction('DEGISTIR', function () use ($s) { $s->setValue('Z1', 1); return 1; });
$kitap->registerFunction('SIL', function () use ($kitap) { $kitap->removeSheet(0); return 1; });
$kitap->registerFunction('KAYDET', function () use ($kitap) { return strlen($kitap->toString('Csv')) > 0; });
$kitap->registerFunction('OKU', function () use ($s) { return $s->getValue('C1'); });
$kitap->registerFunction('YENIDEN', function ($n) use ($kitap) { $kitap->registerFunction('YENIDEN', function () { return 0; }); return $n; });
foreach (['DEGISTIR()', 'SIL()', 'KAYDET()', 'OKU()', 'YENIDEN(1)'] as $f) {
    echo $f, ' ';
    dene(function () use ($kitap, $s, $f) { echo goster($kitap->calculate("=$f", $s)), ' '; });
}
// Başka kitaplarla iç içe hesap serbesttir; yığını taşıracak kadar derinleşirse çökme değil istisna olur.
function kat($n)
{
    $kitap = new SharpExcel\Workbook();
    $kitap->registerFunction('KAT', function ($n) { return $n <= 0 ? 0 : 1 + kat($n - 1); }, 1, 1);

    return $kitap->calculate("=KAT($n)");
}
echo kat(20), "\n";
dene(function () { kat(100000); });
$kitap->registerFunction('NESNE', function () { return new stdClass(); });
dene(function () use ($kitap, $s) { var_dump($kitap->calculate('=NESNE()', $s)); });
dene(function () use ($kitap) { $kitap->registerFunction('yanlış ad', 'strlen'); });
$kitap->registerFunction('CIK', function () { echo "çıkıyor\n"; exit(0); });
$kitap->calculate('=SUM(1,CIK())', $s);
echo "buraya gelinmemeli\n";
?>
--EXPECT--
[1, "x", true, f0.5]
[[[1, 2, 3], ["a", true, null]]]
#VALUE! 20 11
SharpExcel\CalculationException: Wrong number of arguments for KDV(): 0 given
SharpExcel\CalculationException: Custom functions must return a scalar value
LogicException: içeriden
DEGISTIR() SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
SIL() SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
KAYDET() SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
OKU() 3 hata yok
YENIDEN(1) SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
20
SharpExcel\CalculationException: Calculations started from callbacks are nested too deeply
SharpExcel\CalculationException: Custom functions must return a scalar value
SharpExcel\Exception: Invalid function name: 'yanlış ad'
çıkıyor
