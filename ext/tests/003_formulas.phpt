--TEST--
Calculating formulas
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->fromArray([['Product', 'Quantity', 'Price', 'Amount'], ['Tea', 120, 45.5, '=B2*C2'], ['Jalapeño', 80, 310, '=B3*C3'], ['Total', null, null, '=SUM(D2:D3)']]);
echo $s->getCalculatedValue('D4'), ' ', $s->getValue('D4'), ' ', $s->getType('D4'), "\n";
$s->setValue('B2', 100);
echo $s->getCalculatedValue('D4'), "\n";
echo show($workbook->calculate('=B2:C3*2', $s, 'A1', true)), "\n";
echo $workbook->calculate('=VLOOKUP("Jalapeño",A2:C3,3,FALSE)', $s), "\n";
var_dump($workbook->calculate('=1/0'), $workbook->calculate('=1=1'));
foreach (['=1+', '=NOSUCH(1)', '=SUM()', '=A1:'] as $formula) {
    try {
        var_dump($workbook->calculate($formula, $s));
    } catch (SharpExcel\CalculationException $e) {
        echo $formula, ' => ', $e->getMessage(), "\n";
    }
}
$s->setValue('F1', '=F2');
$s->setValue('F2', '=F1');
try {
    $s->getCalculatedValue('F1');
} catch (SharpExcel\CalculationException $e) {
    echo $e->getMessage(), "\n";
}
echo SharpExcel\Workbook::translateFormula('=IF(A1>0,SUM(B1:B5),0.5)', 'de'), ' ', SharpExcel\Workbook::translateFormula('=SI(A1>0;SOMME(B1:B5);0,5)', 'fr_FR', true), "\n";
echo implode(' ', SharpExcel\Workbook::getLocales()), "\n";
try {
    SharpExcel\Workbook::translateFormula('=1', 'xx');
} catch (SharpExcel\Exception $e) {
    echo $e->getMessage(), "\n";
}
echo show(SharpExcel\Workbook::getFunctionArguments('vlookup')), ' ', show(SharpExcel\Workbook::getFunctionArguments('SUM')), ' ', show(SharpExcel\Workbook::getFunctionArguments('NOSUCH')), "\n";
?>
--EXPECT--
30260 =SUM(D2:D3) f
29350
[[200, 91], [160, 620]]
310
string(7) "#DIV/0!"
bool(true)
=1+ => Formula Error: unexpected end in '=1+'
string(6) "#NAME?"
=SUM() => Wrong number of arguments for SUM(): 0 given, 1 or more expected
=A1: => Formula Error: unexpected end in '=A1:'
Circular reference at Sheet1!F2
=WENN(A1>0;SUMME(B1:B5);0,5) =IF(A1>0,SUM(B1:B5),0.5)
en en-gb bg cs da de es fi fr hu it nb nl pl pt pt-br ru sv tr
Unknown locale: 'xx'
[3, 4] [1, -1] null
