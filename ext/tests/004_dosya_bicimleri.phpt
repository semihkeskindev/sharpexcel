--TEST--
Dosya biçimleri: yaz, tanı, oku
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
$s->setTitle('Şube');
$s->fromArray([['Ad', 'Tutar', 'Tarih'], ['Ğüzel', 1234.5, 46023], ['İkinci', '=B2*2', null]]);
$s->applyStyle('B2:B3', ['numberformat' => ['code' => '#,##0.00']]);
$s->applyStyle('C2', ['numberformat' => ['code' => 'dd.mm.yyyy']]);
$kitap->createSheet('İki')->setValue('A1', "='Şube'!B3");
foreach (['Xlsx', 'Xls', 'Ods', 'Csv', 'Html'] as $bicim) {
    $veri = $kitap->toString($bicim);
    echo $bicim, ' ', SharpExcel\Workbook::identify($veri), ' ', strlen($veri) > 50 ? 'dolu' : $veri;
    if ($bicim === 'Html') {
        echo "\n";
        continue;
    }
    if ($bicim !== 'Csv') {
        echo ' ', goster(SharpExcel\Workbook::sheetNames($veri));
    }
    $okunan = SharpExcel\Workbook::fromString($veri);
    echo ' ', $okunan->getSheetCount(), ' ', goster($okunan->getSheet(0)->toArray('A1:C3')), "\n";
}
$secmeli = SharpExcel\Workbook::fromString($kitap->toString('Xlsx'), 'Xlsx', ['sheets' => ['İki']]);
echo $secmeli->getSheetCount(), ' ', $secmeli->getSheet(0)->getTitle(), "\n";
$suzgecli = SharpExcel\Workbook::fromString($kitap->toString('Xlsx'), 'Xlsx', ['filter' => function ($sutun, $satir, $sayfa) { return $satir > 1; }]);
var_dump($suzgecli->getSheet(0)->getValue('A1'), $suzgecli->getSheet(0)->getValue('A2'));
?>
--EXPECT--
Xlsx Xlsx dolu ["Şube", "İki"] 2 [["Ad", "Tutar", "Tarih"], ["Ğüzel", "1,234.50", "01.01.2026"], ["İkinci", "2,469.00", null]]
Xls Xls dolu ["Şube", "İki"] 2 [["Ad", "Tutar", "Tarih"], ["Ğüzel", "1,234.50", "01.01.2026"], ["İkinci", "2,469.00", null]]
Ods Ods dolu ["Şube", "İki"] 2 [["Ad", "Tutar", "Tarih"], ["Ğüzel", "1,234.50", "01.01.2026"], ["İkinci", "2,469.00", null]]
Csv Csv dolu 1 [["Ad", "Tutar", "Tarih"], ["Ğüzel", "1,234.50", "01.01.2026"], ["İkinci", "2,469.00", null]]
Html Html dolu
1 İki
NULL
string(7) "Ğüzel"
