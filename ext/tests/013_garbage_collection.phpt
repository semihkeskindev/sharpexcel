--TEST--
Reference cycles are collected and memory is given back
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
$before = SharpExcel\memory_usage();
for ($i = 0; $i < 50; ++$i) {
    $workbook = new SharpExcel\Workbook();
    $workbook->getSheet(0)->setValue('A1', str_repeat('x', 10000));
    // The closure holds the workbook and the workbook holds the closure.
    $workbook->registerFunction('SELF', function () use ($workbook) { return $workbook->getSheetCount(); });
}
$used = SharpExcel\memory_usage() - $before;
unset($workbook);
$collected = gc_collect_cycles();
var_dump($used > 500000, $collected >= 50, SharpExcel\memory_usage() - $before);
?>
--EXPECT--
bool(true)
bool(true)
int(0)
