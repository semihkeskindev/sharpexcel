--TEST--
memory_limit also applies to memory allocated by the extension
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--INI--
memory_limit=32M
--FILE--
<?php
require __DIR__ . '/helpers.inc';
(new SharpExcel\Workbook())->toString('Xlsx');  // tables that are built once should not affect the measurement
$before = SharpExcel\memory_usage();
attempt(function () {
    $workbook = new SharpExcel\Workbook();
    $s = $workbook->getSheet(0);
    for ($i = 1; $i <= 1000000; ++$i) {
        $s->setValue('A' . $i, 'text ' . $i);
    }
});
var_dump(SharpExcel\memory_usage() - $before);
attempt(function () {
    // Each cell produces text twice as long as the previous one.
    $workbook = new SharpExcel\Workbook();
    $s = $workbook->getSheet(0);
    $s->setValue('A1', str_repeat('x', 32000));
    for ($i = 2; $i <= 3000; ++$i) {
        $s->setValue('A' . $i, '=A1&""');
    }
    $workbook->toString('Xlsx');
});
gc_collect_cycles();
var_dump(SharpExcel\memory_usage() - $before < 1000);
$workbook = new SharpExcel\Workbook();
$workbook->getSheet(0)->setValue('A1', 'still works afterwards');
echo $workbook->getSheet(0)->getValue('A1'), "\n";
?>
--EXPECTF--
SharpExcel\MemoryException: Allowed memory size of 33554432 bytes exhausted (tried to allocate %d bytes for spreadsheet data)
int(0)
SharpExcel\MemoryException: Allowed memory size of 33554432 bytes exhausted (tried to allocate %d bytes for spreadsheet data)
bool(true)
still works afterwards
