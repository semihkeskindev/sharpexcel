--TEST--
Invalid addresses, ranges and out-of-bounds values throw
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->setValue('A1', 1);
foreach (['', ' ', 'A', '1', 'A0', 'A-1', 'AAAA1', 'A99999999999999999999', "A1\0", 'A1:', ':B2', 'A1:B2:C3', '$A$1', 'a1', 'Sheet1!A1', "'Sheet1'!A1"] as $address) {
    echo show($address), ' ';
    attempt(function () use ($s, $address) { echo show($s->getValue($address)), ' '; });
}
attempt(function () use ($s) { $s->merge('A1:XFD1048576'); echo show($s->getMerges()), ' '; });
attempt(function () use ($s) { $s->toArray('A1:XFD1048576'); });
// An array of 17 billion cells does not kill the process; it becomes an exception that can be caught.
try {
    $s->setValue('XFD1048576', 1);
    $s->toArray('A1:XFD1048576');
} catch (SharpExcel\MemoryException $e) {
    echo get_class($e), "\n";
}
$s->removeCell('XFD1048576');
attempt(function () use ($s) { $s->applyStyle('A1:XFD1048576', ['font' => ['bold' => true]]); });
attempt(function () use ($s) { $s->insertRows(1, 1048576); });
attempt(function () use ($s) { $s->insertRows(0); });
attempt(function () use ($s) { $s->insertColumns(1, -5); });
attempt(function () use ($s) { $s->removeRows(PHP_INT_MAX, PHP_INT_MAX); });
attempt(function () use ($s) { $s->setRow(0, ['height' => 10]); });
attempt(function () use ($s) { $s->setStyleIndex('A1', 999999); });
attempt(function () use ($workbook) { $workbook->setActiveSheetIndex(-1); });
attempt(function () use ($workbook) { $workbook->createSheet(str_repeat('x', 32)); });
attempt(function () use ($workbook) { $workbook->createSheet('sheet1'); });
attempt(function () use ($workbook) { $workbook->setName('A1', '1'); });
attempt(function () use ($workbook) { $workbook->calculate('=' . str_repeat('(', 100000) . '1' . str_repeat(')', 100000)); });
attempt(function () use ($workbook) { $workbook->calculate('=1' . str_repeat('+1', 20000)); });
?>
--EXPECT--
"" SharpExcel\Exception: Invalid cell coordinate: ''
" " SharpExcel\Exception: Invalid cell coordinate: ' '
"A" SharpExcel\Exception: Invalid cell coordinate: 'A'
"1" SharpExcel\Exception: Invalid cell coordinate: '1'
"A0" SharpExcel\Exception: Invalid cell coordinate: 'A0'
"A-1" SharpExcel\Exception: Invalid cell coordinate: 'A-1'
"AAAA1" SharpExcel\Exception: Invalid cell coordinate: 'AAAA1'
"A99999999999999999999" SharpExcel\Exception: Invalid cell coordinate: 'A99999999999999999999'
"A1\000" SharpExcel\Exception: Invalid cell coordinate: 'A1
"A1:" SharpExcel\Exception: Invalid cell coordinate: 'A1:'
":B2" SharpExcel\Exception: Invalid cell coordinate: ':B2'
"A1:B2:C3" SharpExcel\Exception: Invalid cell coordinate: 'A1:B2:C3'
"$A$1" 1 no error
"a1" 1 no error
"Sheet1!A1" SharpExcel\Exception: Invalid cell coordinate: 'Sheet1!A1'
"'Sheet1'!A1" SharpExcel\Exception: Invalid cell coordinate: ''Sheet1'!A1'
["A:XFD"] no error
no error
SharpExcel\MemoryException
no error
SharpExcel\Exception: Inserting would push cells off the sheet
SharpExcel\Exception: Row out of range: 0
SharpExcel\Exception: Column count out of range: -5
SharpExcel\Exception: Row count out of range: 9223372036854775807
SharpExcel\Exception: Row out of range: 0
SharpExcel\Exception: Style index out of range: 999999
SharpExcel\Exception: Index out of range: -1
SharpExcel\Exception: Sheet title must be 1-31 characters: 'xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx'
SharpExcel\Exception: Sheet title already in use: 'sheet1'
SharpExcel\Exception: Invalid defined name: 'A1'
SharpExcel\CalculationException: Formula error: nested too deeply in '=((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((((('
no error
