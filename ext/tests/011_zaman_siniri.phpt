--TEST--
max_execution_time uzun hesabı keser
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
set_time_limit(1);
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
for ($i = 1; $i <= 3000; ++$i) {
    $s->setValue('A' . $i, $i);
    $s->setValue('B' . $i, '=SUMPRODUCT((A1:A3000>ROW())*(A1:A3000<5000)*SQRT(A1:A3000))');
}
$bas = microtime(true);
register_shutdown_function(function () use ($bas) { echo "\n", microtime(true) - $bas < 10 ? 'zamanında' : 'geç', ' kesildi'; });
while (true) {
    $kitap->clearCalculationCache();
    for ($i = 1; $i <= 3000; ++$i) {
        $s->getCalculatedValue('B' . $i);
    }
}
?>
--EXPECTF--
Fatal error: Maximum execution time of 1 second exceeded in %s on line %d

zamanında kesildi
