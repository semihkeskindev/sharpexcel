--TEST--
Formül hesabı
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
$s->fromArray([['Ürün', 'Adet', 'Fiyat', 'Tutar'], ['Çay', 120, 45.5, '=B2*C2'], ['Fındık', 80, 310, '=B3*C3'], ['Toplam', null, null, '=SUM(D2:D3)']]);
echo $s->getCalculatedValue('D4'), ' ', $s->getValue('D4'), ' ', $s->getType('D4'), "\n";
$s->setValue('B2', 100);
echo $s->getCalculatedValue('D4'), "\n";
echo goster($kitap->calculate('=B2:C3*2', $s, 'A1', true)), "\n";
echo $kitap->calculate('=VLOOKUP("Fındık",A2:C3,3,FALSE)', $s), "\n";
var_dump($kitap->calculate('=1/0'), $kitap->calculate('=1=1'));
foreach (['=1+', '=YOK(1)', '=SUM()', '=A1:'] as $formul) {
    try {
        var_dump($kitap->calculate($formul, $s));
    } catch (SharpExcel\CalculationException $e) {
        echo $formul, ' => ', $e->getMessage(), "\n";
    }
}
$s->setValue('F1', '=F2');
$s->setValue('F2', '=F1');
try {
    $s->getCalculatedValue('F1');
} catch (SharpExcel\CalculationException $e) {
    echo $e->getMessage(), "\n";
}
echo SharpExcel\Workbook::translateFormula('=IF(A1>0,SUM(B1:B5),0.5)'), ' ', SharpExcel\Workbook::translateFormula('=EĞER(A1>0;TOPLA(B1:B5);0,5)', false), "\n";
echo goster(SharpExcel\Workbook::getFunctionArguments('vlookup')), ' ', goster(SharpExcel\Workbook::getFunctionArguments('SUM')), ' ', goster(SharpExcel\Workbook::getFunctionArguments('YOK')), "\n";
?>
--EXPECT--
30260 =SUM(D2:D3) f
29350
[[200, 91], [160, 620]]
310
string(7) "#DIV/0!"
bool(true)
=1+ => Formula error: unexpected end in '=1+'
string(6) "#NAME?"
=SUM() => Wrong number of arguments for SUM(): 0 given, 1 or more expected
=A1: => Formula error: unexpected end in '=A1:'
Circular reference at Sheet1!F2
=EĞER(A1>0;TOPLA(B1:B5);0,5) =IF(A1>0,SUM(B1:B5),0.5)
[3, 4] [1, -1] null
