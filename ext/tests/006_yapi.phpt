--TEST--
Satır ve sütun ekleme, birleştirme, adlar
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
$s->fromArray([[1, 10], [2, 20], [3, 30], ['=SUM(A1:A3)', '=SUM(B1:B3)']]);
$s->merge('A6:B7');
$kitap->setName('Oranlar', 'Sheet1!$B$1:$B$3');
$s->setHyperlink('A2', 'https://ornek.com', 'ipucu');
$s->setComment('B2', ['text' => [['text' => 'not', 'font' => null]], 'author' => 'Ali']);
$s->insertRows(2, 2);
echo $s->getValue('A6'), ' ', $s->getCalculatedValue('A6'), ' ', goster($s->getMerges()), ' ', goster(array_keys($s->getHyperlinks())), ' ', goster(array_keys($s->getComments())), "\n";
echo $kitap->getNames()[0]['formula'], "\n";
$s->removeColumns(1);
echo goster($s->toArray('A1:B6', null, false, false)), "\n";
$s->removeRows(1, 3);
echo goster($s->getCells()), ' ', goster($s->getDimension()), "\n";
$ikinci = $kitap->copySheet($s, 'Kopya', 0);
echo $ikinci->getIndex(), ' ', $s->getIndex(), ' ', $ikinci->getTitle(), "\n";
$kitap->moveSheet(0, 1);
echo $ikinci->getIndex(), ' ', $s->getIndex(), "\n";
?>
--EXPECT--
=SUM(A1:A5) 6 ["A8:B9"] ["A4"] ["B4"]
Sheet1!$B$1:$B$5
[[10, null], [null, null], [null, null], [20, null], [30, null], ["=SUM(A1:A5)", null]]
["A1", "A2", "A3"] [1, 1, 1, 3]
0 1 Kopya
1 0
