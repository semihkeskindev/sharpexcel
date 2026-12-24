--TEST--
Formatting, password hash and CSV write options
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
foreach ([[1234.5, '#,##0.00'], [46023, 'dd mmmm yyyy'], [0.125, '0.0%'], [-5, '0;[Red](0)'], [1.75, '# ?/?'], ['text', '"<"@">"'], [true, 'General'], [8690123456789, 'General']] as [$value, $code]) {
    echo SharpExcel\Workbook::formatValue($value, $code), ' | ', SharpExcel\Workbook::formatValue($value, $code, ['language' => 'de']), ' | ', SharpExcel\Workbook::formatValue($value, $code, ['phpStyle' => true]), "\n";
}
var_dump(SharpExcel\Workbook::isDateFormat('dd.mm.yyyy'), SharpExcel\Workbook::isDateFormat('0.00'), SharpExcel\Workbook::hashPassword('secret'));
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->setValue('A1', '=1+1');
$s->setValue('B1', '=cmd|\' /C calc\'!A0', 's');
$s->setValue('C1', 'a;"b"');
$s->setValue('D1', '-5');
echo $workbook->toString('Csv', ['lineEnding' => "\n"]), $workbook->toString('Csv', ['lineEnding' => "\n", 'escapeFormulas' => true, 'delimiter' => ';', 'encloseAll' => true]);
// Text such as "=..." from a file does not become a formula.
$read = SharpExcel\Workbook::fromString("=1+1,@SUM(A1),+5,-3\n", 'Csv')->getSheet(0);
foreach (['A1', 'B1', 'C1', 'D1'] as $h) {
    echo $read->getType($h), ' ', show($read->getValue($h)), "\n";
}
?>
--EXPECT--
1,234.50 | 1.234,50 | 1,234.50
01 January 2026 | 01 Januar 2026 | 01 January 2026
12.5% | 12,5% | 12.5%
(5) | (5) | (5)
1 3/4 | 1 3/4 | 1 3/4
<text> | <text> | <text>
TRUE | WAHR | 1
8.69012E+12 | 8,69012E+12 | 8690123456789
bool(true)
bool(false)
string(4) "DAA7"
2,=cmd|' /C calc'!A0,"a;""b""",-5
"2";"'=cmd|' /C calc'!A0";"a;""b""";"-5"
s "=1+1"
s "@SUM(A1)"
n 5
n -3
