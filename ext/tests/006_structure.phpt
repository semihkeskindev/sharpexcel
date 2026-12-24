--TEST--
Inserting rows and columns, merges, names
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->fromArray([[1, 10], [2, 20], [3, 30], ['=SUM(A1:A3)', '=SUM(B1:B3)']]);
$s->merge('A6:B7');
$workbook->setName('Rates', 'Sheet1!$B$1:$B$3');
$s->setHyperlink('A2', 'https://example.com', 'a hint');
$s->setComment('B2', ['text' => [['text' => 'a note', 'font' => null]], 'author' => 'Ann']);
$s->insertRows(2, 2);
echo $s->getValue('A6'), ' ', $s->getCalculatedValue('A6'), ' ', show($s->getMerges()), ' ', show(array_keys($s->getHyperlinks())), ' ', show(array_keys($s->getComments())), "\n";
echo $workbook->getNames()[0]['formula'], "\n";
$s->removeColumns(1);
echo show($s->toArray('A1:B6', null, false, false)), "\n";
$s->removeRows(1, 3);
echo show($s->getCells()), ' ', show($s->getDimension()), "\n";
$copy = $workbook->copySheet($s, 'Copy', 0);
echo $copy->getIndex(), ' ', $s->getIndex(), ' ', $copy->getTitle(), "\n";
$workbook->moveSheet(0, 1);
echo $copy->getIndex(), ' ', $s->getIndex(), "\n";
?>
--EXPECT--
=SUM(A1:A5) 6 ["A8:B9"] ["A4"] ["B4"]
Sheet1!$B$1:$B$5
[[10, null], [null, null], [null, null], [20, null], [30, null], ["=SUM(A1:A5)", null]]
["A1", "A2", "A3"] [1, 1, 1, 3]
0 1 Copy
1 0
