--TEST--
memory_limit eklentinin ayırdığı belleğe de uygulanır
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--INI--
memory_limit=32M
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
(new SharpExcel\Workbook())->toString('Xlsx');  // bir kez kurulan tablolar ölçümü bozmasın
$once = SharpExcel\memory_usage();
dene(function () {
    $kitap = new SharpExcel\Workbook();
    $s = $kitap->getSheet(0);
    for ($i = 1; $i <= 1000000; ++$i) {
        $s->setValue('A' . $i, 'metin ' . $i);
    }
});
var_dump(SharpExcel\memory_usage() - $once);
dene(function () {
    // Her hücre öncekinin iki katı uzunlukta metin üretir.
    $kitap = new SharpExcel\Workbook();
    $s = $kitap->getSheet(0);
    $s->setValue('A1', str_repeat('x', 32000));
    for ($i = 2; $i <= 3000; ++$i) {
        $s->setValue('A' . $i, '=A1&""');
    }
    $kitap->toString('Xlsx');
});
gc_collect_cycles();
var_dump(SharpExcel\memory_usage() - $once < 1000);
$kitap = new SharpExcel\Workbook();
$kitap->getSheet(0)->setValue('A1', 'sonra da çalışır');
echo $kitap->getSheet(0)->getValue('A1'), "\n";
?>
--EXPECTF--
SharpExcel\MemoryException: Allowed memory size of 33554432 bytes exhausted (tried to allocate %d bytes for spreadsheet data)
int(0)
SharpExcel\MemoryException: Allowed memory size of 33554432 bytes exhausted (tried to allocate %d bytes for spreadsheet data)
bool(true)
sonra da çalışır
