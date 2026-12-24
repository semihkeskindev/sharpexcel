--TEST--
Cell values and their types
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$values = [1, -2.5, '12.5', '007', '12345678901234567890', 'text', "two\nlines", '', true, false, null, '=1+2', "'=1", '#N/A', PHP_INT_MAX, "a\0b", "broken\xFF"];
foreach ($values as $i => $value) {
    $s->setValue('A' . ($i + 1), $value);
    echo show($s->getValue('A' . ($i + 1))), ' ', $s->getType('A' . ($i + 1)), "\n";
}
foreach (['s', 'n', 'b', 'f', 'e', 'null', 'data', 'auto'] as $type) {
    foreach (['12', '=1+1', '15.01.2026'] as $value) {
        try {
            $s->setValue('C1', $value, $type);
            echo $type, ' ', $value, ' => ', show($s->getValue('C1')), ' ', $s->getType('C1'), "\n";
        } catch (SharpExcel\Exception $e) {
            echo $type, ' ', $value, ' => ', $e->getMessage(), "\n";
        }
    }
}
$s->setValue('D1', [['text' => 'bold', 'font' => ['bold' => true]], ['text' => ' thin', 'font' => null]], 'inlineStr');
echo $s->getValue('D1')[0]['text'], $s->getValue('D1')[1]['text'], ' ', $s->getFormattedValue('D1'), "\n";
?>
--EXPECT--
1 n
f-2.5 n
f12.5 n
"007" s
"12345678901234567890" s
"text" s
"two\nlines" s
"" s
true b
false b
null null
"=1+2" f
"'=1" s
"#N/A" e
f9.2233720368548E+18 n
"a\000b" s
"brokenÿ" s
s 12 => "12" s
s =1+1 => "=1+1" s
s 15.01.2026 => "15.01.2026" s
n 12 => 12 n
n =1+1 => 0 n
n 15.01.2026 => f15.01 n
b 12 => true b
b =1+1 => true b
b 15.01.2026 => true b
f 12 => "=12" f
f =1+1 => "=1+1" f
f 15.01.2026 => "=15.01.2026" f
e 12 => "#NULL!" e
e =1+1 => "#NULL!" e
e 15.01.2026 => "#NULL!" e
null 12 => null null
null =1+1 => null null
null 15.01.2026 => null null
data 12 => 12 n
data =1+1 => "=1+1" s
data 15.01.2026 => "15.01.2026" s
auto 12 => 12 n
auto =1+1 => "=1+1" f
auto 15.01.2026 => 46037 n
bold thin bold thin
