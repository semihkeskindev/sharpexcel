--TEST--
Calling PHP functions from formulas: values, exceptions, re-entry, exit
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->fromArray([[1, 2, 3], ['a', true, null]]);
$workbook->registerFunction('SHOW', function (...$a) { return show($a); }, 1);
echo $workbook->calculate('=SHOW(A1,"x",TRUE,1/2)', $s), "\n", $workbook->calculate('=SHOW(A1:C2)', $s), "\n";
$workbook->registerFunction('VAT', function ($amount, $rate = 0.2) { return $amount * $rate; }, 1, 2);
// The function is not called with a bad argument.
echo $workbook->calculate('=VAT(A2+100)', $s), ' ', $workbook->calculate('=VAT(100)', $s), ' ', $workbook->calculate('=SUM(VAT(100,0.1),1)', $s), "\n";
attempt(function () use ($workbook, $s) { $workbook->calculate('=VAT()', $s); });
$workbook->registerFunction('ARR', function () { return [[1, 2], [3, 4]]; });
attempt(function () use ($workbook, $s) { $workbook->calculate('=SUM(ARR())', $s); });
$workbook->registerFunction('EXPLODE', function () { throw new LogicException('from inside'); });
attempt(function () use ($workbook, $s) { $workbook->calculate('=1+EXPLODE()', $s); });
// Changing the workbook during a calculation is forbidden, reading it is allowed.
$workbook->registerFunction('CHANGE', function () use ($s) { $s->setValue('Z1', 1); return 1; });
$workbook->registerFunction('DELETE', function () use ($workbook) { $workbook->removeSheet(0); return 1; });
$workbook->registerFunction('SAVE', function () use ($workbook) { return strlen($workbook->toString('Csv')) > 0; });
$workbook->registerFunction('READ', function () use ($s) { return $s->getValue('C1'); });
$workbook->registerFunction('AGAIN', function ($n) use ($workbook) { $workbook->registerFunction('AGAIN', function () { return 0; }); return $n; });
foreach (['CHANGE()', 'DELETE()', 'SAVE()', 'READ()', 'AGAIN(1)'] as $f) {
    echo $f, ' ';
    attempt(function () use ($workbook, $s, $f) { echo show($workbook->calculate("=$f", $s)), ' '; });
}
// Nested calculations with other workbooks are allowed; if they get deep enough to overflow the stack, there is
// an exception instead of a crash.
function depth($n)
{
    $workbook = new SharpExcel\Workbook();
    $workbook->registerFunction('DEPTH', function ($n) { return $n <= 0 ? 0 : 1 + depth($n - 1); }, 1, 1);

    return $workbook->calculate("=DEPTH($n)");
}
echo depth(20), "\n";
attempt(function () { depth(100000); });
$workbook->registerFunction('OBJECT', function () { return new stdClass(); });
attempt(function () use ($workbook, $s) { var_dump($workbook->calculate('=OBJECT()', $s)); });
attempt(function () use ($workbook) { $workbook->registerFunction('wrong name', 'strlen'); });
$workbook->registerFunction('LEAVE', function () { echo "leaving\n"; exit(0); });
$workbook->calculate('=SUM(1,LEAVE())', $s);
echo "must not get here\n";
?>
--EXPECT--
[1, "x", true, f0.5]
[[[1, 2, 3], ["a", true, null]]]
#VALUE! 20 11
SharpExcel\CalculationException: Wrong number of arguments for VAT(): 0 given
SharpExcel\CalculationException: Custom functions must return a scalar value
LogicException: from inside
CHANGE() SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
DELETE() SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
SAVE() SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
READ() 3 no error
AGAIN(1) SharpExcel\Exception: The workbook is being calculated or read; it cannot be changed or calculated from inside a callback
20
SharpExcel\CalculationException: Calculations started from callbacks are nested too deeply
SharpExcel\CalculationException: Custom functions must return a scalar value
SharpExcel\Exception: Invalid function name: 'wrong name'
leaving
