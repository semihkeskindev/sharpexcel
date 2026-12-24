--TEST--
Applying and reading styles
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->applyStyle('A1:B2', ['font' => ['bold' => true, 'size' => 14, 'color' => ['rgb' => 'FF0000']], 'fill' => ['type' => 'solid', 'startcolor' => ['argb' => 'FF1F4E78']],
    'borders' => ['outline' => ['style' => 'thin']], 'alignment' => ['horizontal' => 'center', 'wrap' => true]]);
$style = $s->getStyle('A1');
echo $style['font']['bold'] ? 'bold' : 'regular', ' ', $style['font']['size'], ' ', $style['font']['color']['argb'], ' ', $style['fill']['startcolor']['argb'], "\n";
echo $style['borders']['left']['style'], ' ', $style['borders']['right']['style'], ' ', $s->getStyle('B2')['borders']['right']['style'], "\n";
$s->applyStyle('A1', ['font' => ['italic' => true]]);
var_dump($s->getStyle('A1')['font']['bold'], $s->getStyle('A1')['font']['italic']);
$s->setStyle('A1', ['font' => ['italic' => true]]);
var_dump($s->getStyle('A1')['font']['bold'], $workbook->getStyleCount() > 3);
foreach ([['font' => 'wrong'], ['font' => ['color' => ['rgb' => 'XYZ']]], ['alignment' => ['horizontal' => 'sideways']], ['borders' => ['left' => ['style' => 'heavy']]]] as $invalid) {
    try {
        $s->applyStyle('C1', $invalid);
        echo "accepted\n";
    } catch (SharpExcel\Exception $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
bold 14 FFFF0000 FF1F4E78
thin none thin
bool(true)
bool(true)
bool(false)
bool(true)
Expected an array for font, got string
Invalid color: 'XYZ' (expected RRGGBB or AARRGGBB)
Invalid value for 'horizontal': 'sideways'
Invalid value for 'style': 'heavy'
