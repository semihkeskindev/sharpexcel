--TEST--
Converting PHP values to cells, texts, numbers and switches
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$ten = 10;
echo "values\n";
foreach ([null, true, false, 5, 2.5, -0.0, 1e300, '', '12.5', '1e5', '.5', '+3', '-', '007', '0.5', '12345678901234567890', '1.5.2', '=', '=A1', '#N/A', '#nothing', "a\r\nb\rc", "\u{1F600}", [['text' => 'x']]] as $value) {
    $s->setValue('A1', $value);
    $data = clone_type($s, $value);
    echo show($value), ' -> ', $s->getType('A1'), ' ', show($s->getValue('A1')), $data, "\n";
}
function clone_type($s, $value): string
{
    $s->setValue('B1', $value, 'data');

    return $s->getType('A1') === $s->getType('B1') ? '' : '; as data: ' . $s->getType('B1');
}
$reference = &$ten;
$s->setValue('A2', $reference);
$s->fromArray([[&$reference, 'x']], 'A3');
echo show([$s->getValue('A2'), $s->getValue('A3')]), "\n";
echo "types\n";
foreach (['s' => 5, 'n' => '12abc', 'b' => '0', 'e' => 'not an error', 'f' => '1+1', 'inlineStr' => 'rich', 'null' => 'gone', 'auto' => '25%'] as $type => $value) {
    $s->setValue('A1', $value, $type);
    echo $type, ': ', $s->getType('A1'), ' ', show($s->getValue('A1')), "\n";
}
foreach ([['A1', 'x', 'wrong'], ['A1', new stdClass(), ''], ['A1', STDERR, 's'], ['A1', new stdClass(), 'n'], ['A1', new stdClass(), 'b'], ['ZZZZ1', 1, ''], ['A0', 1, '']] as [$cell, $value, $type]) {
    attempt(function () use ($s, $cell, $value, $type) { $s->setValue($cell, $value, $type); });
}
echo "long text\n";
$s->setValue('A1', str_repeat('a', 40000));
$s->setValue('A2', str_repeat("\u{1F600}", 20000));
$s->setValue('A3', str_repeat("\u{e9}", 32767));
echo strlen($s->getValue('A1')), ' ', strlen($s->getValue('A2')) / 4, ' ', strlen($s->getValue('A3')) / 2, "\n";
echo "switches and numbers\n";
foreach ([true, false, null, 1, 0, 2.5, 0.0, '1', '0', '', 'yes'] as $value) {
    $s->set('sheet', ['showGridlines' => false]);
    $s->set('sheet', ['showGridlines' => $value]);
    echo show($value), '=', show($s->get('sheet')['showGridlines']), ' ';
}
echo "\n";
foreach ([75, '75', 75.9, true, null, NAN, INF, -5, '1e9'] as $value) {
    $s->set('sheet', ['zoomScale' => 100]);
    $s->set('sheet', ['zoomScale' => $value]);
    echo is_float($value) && is_nan($value) ? 'NAN' : show($value), '=', $s->get('sheet')['zoomScale'], ' ';
}
echo "\n";
foreach ([12.5, '12.5', true, false, NAN, -3, 1000] as $value) {
    $s->set('sheet', ['defaultColumnWidth' => $value]);
    echo show($s->get('sheet')['defaultColumnWidth']), ' ';
}
echo "\n";
foreach ([12.5, 7, true, false, null, 'text'] as $value) {
    $s->set('headerFooter', ['oddHeader' => 'old']);
    $s->set('headerFooter', ['oddHeader' => $value]);
    echo show($s->get('headerFooter')['oddHeader']), ' ';
}
echo "\n";
foreach (['oddHeader' => 'headerFooter', 'showGridlines' => 'sheet', 'zoomScale' => 'sheet', 'defaultColumnWidth' => 'sheet'] as $key => $group) {
    attempt(function () use ($s, $group, $key) { $s->set($group, [$key => []]); });
}
?>
--EXPECTF--
values
null -> null null
true -> b true
false -> b false
5 -> n 5
f2.5 -> n f2.5
f-0 -> n 0
f1.0E+300 -> n f1.0E+300
"" -> s ""
"12.5" -> n f12.5
"1e5" -> n 100000
".5" -> n f0.5
"+3" -> n 3
"-" -> s "-"
"007" -> s "007"
"0.5" -> n f0.5
"12345678901234567890" -> s "12345678901234567890"
"1.5.2" -> s "1.5.2"
"=" -> s "="
"=A1" -> f "=A1"; as data: s
"#N/A" -> e "#N/A"
"#nothing" -> s "#nothing"
"a\r\nb\rc" -> s "a\nb\nc"
"😀" -> s "😀"
[[text: "x"]] -> inlineStr [[text: "x", font: null]]
[10, 10]
types
s: s "5"
n: n 12
b: b false
e: e "#NULL!"
f: f "=1+1"
inlineStr: s "rich"
null: null null
auto: n f0.25
SharpExcel\Exception: Invalid datatype: wrong
SharpExcel\Exception: Expected a scalar value, got %s
SharpExcel\Exception: Expected a scalar value, got %s
SharpExcel\Exception: Expected a scalar value, got %s
SharpExcel\Exception: Expected a scalar value, got %s
SharpExcel\Exception: Invalid cell coordinate: 'ZZZZ1'
SharpExcel\Exception: Invalid cell coordinate: 'A0'
long text
32767 16383 32767
switches and numbers
true=true false=false null=false 1=true 0=false f2.5=true f0=false "1"=true "0"=false ""=false "yes"=true 
75=75 "75"=75 f75.9=75 true=10 null=100 NAN=10 fINF=400 -5=10 "1e9"=400 
f12.5 f12.5 f1 f0 f-1 f-1 f255 
"12.5" "7" "1" "" "old" "text" 
SharpExcel\Exception: Expected a scalar value, got array
SharpExcel\Exception: Expected a scalar value, got array
SharpExcel\Exception: Expected a scalar value, got array
SharpExcel\Exception: Expected a scalar value, got array
