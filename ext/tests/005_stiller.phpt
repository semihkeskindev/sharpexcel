--TEST--
Stil uygulama ve okuma
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
$s->applyStyle('A1:B2', ['font' => ['bold' => true, 'size' => 14, 'color' => ['rgb' => 'FF0000']], 'fill' => ['type' => 'solid', 'startcolor' => ['argb' => 'FF1F4E78']],
    'borders' => ['outline' => ['style' => 'thin']], 'alignment' => ['horizontal' => 'center', 'wrap' => true]]);
$stil = $s->getStyle('A1');
echo $stil['font']['bold'] ? 'kalın' : 'ince', ' ', $stil['font']['size'], ' ', $stil['font']['color']['argb'], ' ', $stil['fill']['startcolor']['argb'], "\n";
echo $stil['borders']['left']['style'], ' ', $stil['borders']['right']['style'], ' ', $s->getStyle('B2')['borders']['right']['style'], "\n";
$s->applyStyle('A1', ['font' => ['italic' => true]]);
var_dump($s->getStyle('A1')['font']['bold'], $s->getStyle('A1')['font']['italic']);
$s->setStyle('A1', ['font' => ['italic' => true]]);
var_dump($s->getStyle('A1')['font']['bold'], $kitap->getStyleCount() > 3);
foreach ([['font' => 'yanlış'], ['font' => ['color' => ['rgb' => 'XYZ']]], ['alignment' => ['horizontal' => 'yan']], ['borders' => ['left' => ['style' => 'kalın']]]] as $bozuk) {
    try {
        $s->applyStyle('C1', $bozuk);
        echo "kabul edildi\n";
    } catch (SharpExcel\Exception $e) {
        echo $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
kalın 14 FFFF0000 FF1F4E78
thin none thin
bool(true)
bool(true)
bool(false)
bool(true)
Expected an array for font, got string
Invalid color: 'XYZ' (expected RRGGBB or AARRGGBB)
Invalid value for 'horizontal': 'yan'
Invalid value for 'style': 'kalın'
