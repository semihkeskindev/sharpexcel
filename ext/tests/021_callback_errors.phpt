--TEST--
Callbacks: invalid ones, replaced ones, every kind of result and exceptions in a read filter
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
echo "results\n";
foreach (['null' => null, 'true' => true, 'false' => false, 'int' => 5, 'float' => 2.5, 'text' => 'x', 'number as text' => '5', 'error' => '#N/A', 'not an error' => '#x', 'empty' => ''] as $name => $result) {
    $workbook->registerFunction('RESULT', function () use ($result) { return $result; });
    echo $name, ': ', show($workbook->calculate('=RESULT()', $s)), "\n";
}
echo show($workbook->calculate('=result()&"!"', $s)), ' ', show($workbook->calculate('=IFERROR(RESULT(),1)', $s)), "\n";
$workbook->registerFunction('ÖLÇ', function () { return 'letters of any alphabet'; });
echo $workbook->calculate('=ÖLÇ()'), "\n";
echo "invalid functions\n";
foreach ([['A', 'no_such_function', 0, -1], ['A', [], 0, -1], ['', 'strlen', 0, -1], ['1A', 'strlen', 0, -1], ['A B', 'strlen', 0, -1], [str_repeat('A', 256), 'strlen', 0, -1], ['A', 'strlen', -1, -1], ['A', 'strlen', 2, 1], ['A', 'strlen', 0, 256], ['A', 'strlen', 0, -2], ['A', 'strlen', 256, -1]] as [$name, $function, $least, $most]) {
    attempt(function () use ($workbook, $name, $function, $least, $most) { $workbook->registerFunction($name, $function, $least, $most); });
}
$workbook->registerFunction('LIMITED', 'max', 1, 2);
foreach (['LIMITED()', 'LIMITED(3,4)', 'LIMITED(3,4,5)'] as $call) {
    attempt(function () use ($workbook, $call) { echo $workbook->calculate("=$call"), ' '; });
}
echo "read filter\n";
$s->fromArray([[1, 2], [3, 4]]);
$data = $workbook->toString('Xlsx');
foreach (['no_such_function', 5, []] as $filter) {
    attempt(function () use ($data, $filter) { SharpExcel\Workbook::fromString($data, '', ['filter' => $filter]); });
}
attempt(function () use ($data) { SharpExcel\Workbook::fromString($data, '', ['filter' => function () { throw new LogicException('from the filter'); }]); });
$calls = [];
$read = SharpExcel\Workbook::fromString($data, '', ['filter' => function ($column, $row, $sheet) use (&$calls) { $calls[] = "$column,$row,$sheet"; return $row === 2 ? 'yes' : 0; }]);
echo implode(' ', array_unique($calls)), ' -> ', show($read->getSheet(0)->getCells()), "\n";
echo show(SharpExcel\Workbook::fromString($data, '', ['filter' => null])->getSheet(0)->getCells()), "\n";
echo "exception classes\n";
class OwnReader extends SharpExcel\ReaderException {}
abstract class Unusable extends SharpExcel\Exception {}
foreach ([['reader' => 'OwnReader', 'general' => null], ['reader' => 'Missing'], ['reader' => 'Exception'], ['reader' => 'Unusable'], ['reader' => 5]] as $classes) {
    attempt(function () use ($workbook, $classes) { $workbook->setExceptionClasses($classes); });
}
echo "objects\n";
attempt(function () use ($workbook) { $workbook->__construct(); });
attempt(function () { $method = new ReflectionMethod(SharpExcel\Worksheet::class, '__construct'); if (PHP_VERSION_ID < 80100) { $method->setAccessible(true); } $method->invoke((new SharpExcel\Workbook())->getSheet(0)); });
$s->setValue('C1', '=A1');
foreach (['text', '#N/A', 5, true, null] as $value) {
    $s->setCachedValue('C1', $value);
    echo show($s->getCachedValue('C1')), ' ';
}
echo "\n";
attempt(function () use ($s) { $s->setCachedValue('D9', 1); });
attempt(function () use ($s) { $s->setCachedValue('A1', 1); });
$s->fromArray([1, 2, 'one row'], 'A5');
$s->fromArray(['skipped', [7]], 'A6');
$s->fromArray([], 'A9');
echo show($s->toArray('A5:C7')), "\n";
$s->setValue('E1', [['text' => 'rich']]);
$s->setValue('E2', '#N/A');
echo show($s->toArray('E1:F2', 'empty', false, false)), "\n";
echo "long messages end at a whole character\n";
try {
    $workbook->calculate('=' . str_repeat('é', 5000) . '(');
} catch (SharpExcel\CalculationException $e) {
    var_dump(strlen($e->getMessage()) < 1024, preg_match('//u', $e->getMessage()));
}
try {
    $workbook->createSheet(str_repeat('é', 5000));
} catch (SharpExcel\Exception $e) {
    var_dump(strlen($e->getMessage()) < 1024, preg_match('//u', $e->getMessage()));
}
?>
--EXPECT--
results
null: 0
true: true
false: false
int: 5
float: f2.5
text: "x"
number as text: "5"
error: "#N/A"
not an error: "#x"
empty: ""
"!" ""
letters of any alphabet
invalid functions
SharpExcel\Exception: SharpExcel\Workbook::registerFunction() expects a valid callback
SharpExcel\Exception: SharpExcel\Workbook::registerFunction() expects a valid callback
SharpExcel\Exception: Invalid function name: ''
SharpExcel\Exception: Invalid function name: '1A'
SharpExcel\Exception: Invalid function name: 'A B'
SharpExcel\Exception: Invalid function name: 'AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA'
SharpExcel\Exception: Invalid number of arguments
SharpExcel\Exception: Invalid number of arguments
SharpExcel\Exception: Invalid number of arguments
SharpExcel\Exception: Invalid number of arguments
SharpExcel\Exception: Invalid number of arguments
SharpExcel\CalculationException: Wrong number of arguments for LIMITED(): 0 given
4 no error
SharpExcel\CalculationException: Wrong number of arguments for LIMITED(): 3 given
read filter
SharpExcel\Exception: The filter option must be a valid callback
SharpExcel\Exception: The filter option must be a valid callback
SharpExcel\Exception: The filter option must be a valid callback
LogicException: from the filter
1,1,Sheet1 2,1,Sheet1 1,2,Sheet1 2,2,Sheet1 -> ["A2", "B2"]
["A1", "B1", "A2", "B2"]
exception classes
no error
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
objects
SharpExcel\Exception: The workbook has already been constructed
SharpExcel\Exception: SharpExcel\Worksheet objects can only be obtained from a workbook
"text" "#N/A" 5 true null 
SharpExcel\Exception: D9 does not contain a formula
SharpExcel\Exception: A1 does not contain a formula
[[1, 2, "one row"], [null, null, null], [7, null, null]]
[["rich", "empty"], ["#N/A", "empty"]]
long messages end at a whole character
bool(true)
int(1)
bool(true)
int(1)
