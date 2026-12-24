--TEST--
Fiber içinde hesap: askıya alma ve iç içe geçme
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); if (!class_exists('Fiber')) die('skip Fiber PHP 8.1 ile geldi'); ?>
--FILE--
<?php
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
$kitap->registerFunction('BEKLE', function ($n) { return Fiber::suspend("bekliyor $n") * 2; });
$bir = new Fiber(function () use ($kitap, $s) { return $kitap->calculate('=BEKLE(1)+1', $s); });
$diger = new SharpExcel\Workbook();
$diger->registerFunction('BEKLE', function ($n) { return Fiber::suspend("bekliyor $n") * 2; });
$iki = new Fiber(function () use ($diger) { return $diger->calculate('=BEKLE(2)+2'); });
echo $bir->start(), "\n", $iki->start(), "\n";
// Askıdaki hesabın kitabı ne değiştirilebilir ne başka bir liften hesaplanabilir.
try {
    $s->setValue('A1', 1);
} catch (SharpExcel\Exception $e) {
    echo get_class($e), "\n";
}
$bir->resume(10);
$iki->resume(20);
echo $bir->getReturn(), ' ', $iki->getReturn(), "\n";
$s->setValue('A1', 'serbest');
echo $s->getValue('A1'), "\n";
// Yarıda bırakılan lif belleği geri verir.
$yarim = new Fiber(function () use ($kitap, $s) { $kitap->calculate('=BEKLE(3)', $s); });
$yarim->start();
unset($yarim, $bir, $iki);
gc_collect_cycles();
$s->setValue('A1', 'yine serbest');
echo $s->getValue('A1'), "\n";
?>
--EXPECT--
bekliyor 1
bekliyor 2
SharpExcel\Exception
21 42
serbest
yine serbest
