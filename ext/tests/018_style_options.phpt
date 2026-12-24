--TEST--
Every option of a style array, for cells, conditional formats and rich text
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$edge = function (string $style, string $color) { return ['style' => $style, 'color' => ['argb' => $color]]; };
$all = [
    'font' => ['name' => 'Arial', 'size' => 12.5, 'bold' => true, 'italic' => true, 'underline' => 'doubleAccounting', 'strike' => true, 'superScript' => true, 'subScript' => false, 'color' => ['argb' => 'FF112233']],
    'fill' => ['type' => 'linear', 'rotation' => 45.0, 'startcolor' => ['argb' => 'FFFF0000'], 'endcolor' => ['argb' => 'FF0000FF']],
    'borders' => ['left' => $edge('thin', 'FF000001'), 'right' => $edge('thick', 'FF000002'), 'top' => $edge('dashed', 'FF000003'), 'bottom' => $edge('double', 'FF000004'), 'diagonal' => $edge('hair', 'FF000005'), 'diagonaldirection' => 3],
    'alignment' => ['horizontal' => 'right', 'vertical' => 'top', 'rotation' => -45, 'wrap' => true, 'shrinkToFit' => true, 'indent' => 3, 'readorder' => 2],
    'numberformat' => ['code' => '0.00'], 'protection' => ['locked' => 'unprotected', 'hidden' => 'protected'], 'quotePrefix' => true,
];
$s->applyStyle('A1', $all);
echo 'all options come back: ';
var_dump($s->getStyle('A1') === $all);
$changed = function (array $style) use ($workbook, $s) {
    $s->setStyle('B2', $style);
    $default = $workbook->getDefaultStyle();
    foreach ($s->getStyle('B2') as $part => $values) {
        foreach (is_array($values) ? $values : [$values] as $name => $value) {
            if ($value !== (is_array($default[$part]) ? $default[$part][$name] : $default[$part])) {
                echo $part, '.', $name, '=', show($value), ' ';
            }
        }
    }
    echo '|', "\n";
};
echo "variants\n";
foreach ([
    ['font' => ['underline' => true]], ['font' => ['underline' => false]], ['font' => ['size' => 0]], ['font' => ['size' => 1000]], ['font' => ['size' => NAN]], ['font' => ['subScript' => true]], ['font' => ['name' => '']], ['font' => ['color' => 'FF00FF00']],
    ['fill' => ['type' => 'solid', 'color' => ['rgb' => '00FF00']]], ['fill' => ['type' => 'path', 'startcolor' => ['rgb' => '010101']]], ['fill' => ['type' => 'gray125']], ['fill' => ['type' => 'linear', 'rotation' => INF]],
    ['borders' => ['allborders' => ['style' => 'thin']]], ['borders' => ['outline' => ['borderStyle' => 'medium']]], ['borders' => ['diagonal' => ['style' => 'thin'], 'diagonalDirection' => 1]], ['borders' => ['left' => ['style' => 'thin', 'color' => []]]],
    ['alignment' => ['textRotation' => 90, 'wrapText' => true]], ['alignment' => ['rotation' => 255]], ['alignment' => ['rotation' => -165]], ['alignment' => ['indent' => 999, 'horizontal' => 'left']], ['alignment' => ['indent' => 2, 'horizontal' => 'center']], ['alignment' => ['readorder' => 9]],
    ['numberformat' => ['code' => '']], ['numberformat' => []], ['protection' => ['locked' => false, 'hidden' => true]], ['protection' => ['locked' => 'inherit', 'hidden' => 'inherit']], ['protection' => ['locked' => '0', 'hidden' => '1']], ['font' => null, 'fill' => null],
] as $style) {
    $changed($style);
}
echo "ranges\n";
$s->applyStyle('D1:F3 H1', ['borders' => ['outline' => ['style' => 'thick'], 'inside' => ['style' => 'dotted']]]);
$s->applyStyle('D5:F7', ['borders' => ['vertical' => ['style' => 'thin'], 'horizontal' => ['style' => 'hair'], 'left' => ['style' => 'double']]]);
$borders = function (string $cell) use ($s) { return implode(' ', array_map(function ($side) use ($s, $cell) { return $s->getStyle($cell)['borders'][$side]['style']; }, ['left', 'top', 'right', 'bottom'])); };
foreach (['D1', 'E2', 'F3', 'H1', 'D5', 'E6', 'F7'] as $cell) {
    echo $cell, ': ', $borders($cell), "\n";
}
echo "conditional formats\n";
$rules = function (array $style) use ($s) {
    $s->setConditionals([['ranges' => 'A1:A5', 'rules' => [['type' => 'expression', 'formulas' => ['=A1>1'], 'style' => $style]]]]);

    return $s->getConditionals()[0]['rules'][0]['style'];
};
foreach ([
    [], ['font' => ['bold' => true, 'italic' => false, 'strike' => true, 'underline' => 'single', 'color' => ['rgb' => 'FF0000']]], ['fill' => ['endcolor' => ['rgb' => '00FF00']]], ['fill' => ['color' => ['rgb' => '0000FF']]],
    ['fill' => ['type' => 'solid', 'startcolor' => ['rgb' => '111111'], 'endcolor' => ['rgb' => '222222']]], ['fill' => ['type' => 'darkGrid', 'startcolor' => ['rgb' => '111111'], 'endcolor' => ['rgb' => '222222']]], ['fill' => ['type' => 'none']],
    ['borders' => ['allborders' => ['style' => 'thin', 'color' => ['rgb' => '333333']]]], ['borders' => []], ['numberformat' => ['code' => '0.0']], ['numberformat' => ['code' => '']],
] as $style) {
    echo show($rules($style)), "\n";
}
echo "rich text\n";
$s->setValue('A9', ['plain', ['text' => 'bold', 'font' => ['bold' => true]], ['text' => ' none', 'font' => null], 5]);
foreach ($s->getValue('A9') as $run) {
    echo show($run['text']), ' ', $run['font'] ? show([$run['font']['name'], $run['font']['bold']]) : 'no font', "\n";
}
echo "errors\n";
foreach ([
    ['alignment' => ['rotation' => 91]], ['fill' => ['type' => 'plaid']], ['numberformat' => ['code' => str_repeat('0', 1025)]], ['font' => ['underline' => 'triple']], ['borders' => ['left' => 'thin']], ['borders' => 5], ['font' => ['color' => ['rgb' => []]]], ['font' => ['bold' => []]],
] as $style) {
    attempt(function () use ($s, $style) { $s->applyStyle('A1', $style); });
}
attempt(function () use ($rules) { $rules(['fill' => ['type' => 'plaid']]); });
attempt(function () use ($s) { $s->applyStyle('', ['font' => ['bold' => true]]); });
attempt(function () use ($s) { $s->applyStyle('A1:', []); });
attempt(function () use ($s) { $s->setValue('A1', [['text' => []]]); });
?>
--EXPECT--
all options come back: bool(true)
variants
font.underline="single" |
|
font.size=f10 |
font.size=f409 |
font.size=f10 |
font.subScript=true |
|
font.color=[argb: "FF00FF00"] |
fill.type="solid" fill.startcolor=[argb: "FF00FF00"] |
fill.type="path" fill.startcolor=[argb: "FF010101"] |
fill.type="gray125" |
fill.type="linear" |
borders.left=[style: "thin", color: [argb: "FF000000"]] borders.right=[style: "thin", color: [argb: "FF000000"]] borders.top=[style: "thin", color: [argb: "FF000000"]] borders.bottom=[style: "thin", color: [argb: "FF000000"]] |
borders.left=[style: "medium", color: [argb: "FF000000"]] borders.right=[style: "medium", color: [argb: "FF000000"]] borders.top=[style: "medium", color: [argb: "FF000000"]] borders.bottom=[style: "medium", color: [argb: "FF000000"]] |
borders.diagonal=[style: "thin", color: [argb: "FF000000"]] borders.diagonaldirection=1 |
borders.left=[style: "thin", color: [argb: "FF000000"]] |
alignment.rotation=90 alignment.wrap=true |
alignment.rotation=-165 |
alignment.rotation=-165 |
alignment.horizontal="left" alignment.indent=250 |
alignment.horizontal="center" |
alignment.readorder=2 |
|
|
protection.locked="unprotected" protection.hidden="protected" |
|
protection.locked="unprotected" protection.hidden="protected" |
|
ranges
D1: thick thick dotted dotted
E2: dotted dotted dotted dotted
F3: dotted dotted thick thick
H1: thick thick thick thick
D5: double none thin hair
E6: thin hair thin hair
F7: thin hair none none
conditional formats
[]
[font: [bold: true, italic: false, strike: true, underline: "single", color: [argb: "FFFF0000"]]]
[fill: [type: "solid", startcolor: [argb: "FF00FF00"], endcolor: [argb: "FF00FF00"]]]
[fill: [type: "solid", startcolor: [argb: "FF0000FF"], endcolor: [argb: "FF0000FF"]]]
[fill: [type: "solid", startcolor: [argb: "FF111111"], endcolor: [argb: "FF111111"]]]
[fill: [type: "darkGrid", startcolor: [argb: "FF111111"], endcolor: [argb: "FF222222"]]]
[]
[borders: [left: [style: "thin", color: [argb: "FF333333"]], right: [style: "thin", color: [argb: "FF333333"]], top: [style: "thin", color: [argb: "FF333333"]], bottom: [style: "thin", color: [argb: "FF333333"]]]]
[]
[numberformat: [code: "0.0"]]
[]
rich text
"plain" no font
"bold" ["Calibri", true]
" none5" no font
errors
SharpExcel\Exception: Text rotation should be a value between -90 and 90.
SharpExcel\Exception: Invalid fill type: 'plaid'
SharpExcel\Exception: Number format code is too long
SharpExcel\Exception: Invalid value for 'underline': 'triple'
SharpExcel\Exception: Expected an array for left, got string
SharpExcel\Exception: Expected an array for borders, got int
SharpExcel\Exception: Expected a scalar value, got array
SharpExcel\Exception: Expected a scalar value, got array
SharpExcel\Exception: Invalid fill type: 'plaid'
SharpExcel\Exception: Empty cell range
SharpExcel\Exception: Invalid cell range: 'A1:'
SharpExcel\Exception: Expected a scalar value, got array
