--TEST--
File formats: write, identify, read
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->setTitle('Région');
$s->fromArray([['Name', 'Amount', 'Date'], ['Łódź', 1234.5, 46023], ['Zürich', '=B2*2', null]]);
$s->applyStyle('B2:B3', ['numberformat' => ['code' => '#,##0.00']]);
$s->applyStyle('C2', ['numberformat' => ['code' => 'dd.mm.yyyy']]);
$workbook->createSheet('日本')->setValue('A1', "='Région'!B3");
foreach (['Xlsx', 'Xls', 'Ods', 'Csv', 'Html'] as $format) {
    $data = $workbook->toString($format);
    echo $format, ' ', SharpExcel\Workbook::identify($data), ' ', strlen($data) > 50 ? 'ok' : $data;
    if ($format === 'Html') {
        echo "\n";
        continue;
    }
    if ($format !== 'Csv') {
        echo ' ', show(SharpExcel\Workbook::sheetNames($data));
    }
    $read = SharpExcel\Workbook::fromString($data);
    echo ' ', $read->getSheetCount(), ' ', show($read->getSheet(0)->toArray('A1:C3')), "\n";
}
$selective = SharpExcel\Workbook::fromString($workbook->toString('Xlsx'), 'Xlsx', ['sheets' => ['日本']]);
echo $selective->getSheetCount(), ' ', $selective->getSheet(0)->getTitle(), "\n";
$filtered = SharpExcel\Workbook::fromString($workbook->toString('Xlsx'), 'Xlsx', ['filter' => function ($column, $row, $sheet) { return $row > 1; }]);
var_dump($filtered->getSheet(0)->getValue('A1'), $filtered->getSheet(0)->getValue('A2'));
?>
--EXPECT--
Xlsx Xlsx ok ["Région", "日本"] 2 [["Name", "Amount", "Date"], ["Łódź", "1,234.50", "01.01.2026"], ["Zürich", "2,469.00", null]]
Xls Xls ok ["Région", "日本"] 2 [["Name", "Amount", "Date"], ["Łódź", "1,234.50", "01.01.2026"], ["Zürich", "2,469.00", null]]
Ods Ods ok ["Région", "日本"] 2 [["Name", "Amount", "Date"], ["Łódź", "1,234.50", "01.01.2026"], ["Zürich", "2,469.00", null]]
Csv Csv ok 1 [["Name", "Amount", "Date"], ["Łódź", "1,234.50", "01.01.2026"], ["Zürich", "2,469.00", null]]
Html Html ok
1 日本
NULL
string(7) "Łódź"
