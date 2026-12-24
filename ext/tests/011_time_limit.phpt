--TEST--
max_execution_time interrupts a long calculation
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
set_time_limit(1);
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
for ($i = 1; $i <= 3000; ++$i) {
    $s->setValue('A' . $i, $i);
    $s->setValue('B' . $i, '=SUMPRODUCT((A1:A3000>ROW())*(A1:A3000<5000)*SQRT(A1:A3000))');
}
$start = microtime(true);
register_shutdown_function(function () use ($start) { echo "\n", microtime(true) - $start < 10 ? 'interrupted in time' : 'interrupted too late'; });
while (true) {
    $workbook->clearCalculationCache();
    for ($i = 1; $i <= 3000; ++$i) {
        $s->getCalculatedValue('B' . $i);
    }
}
?>
--EXPECTF--
Fatal error: Maximum execution time of 1 second exceeded in %s on line %d

interrupted in time
