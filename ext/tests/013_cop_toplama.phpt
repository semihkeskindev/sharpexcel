--TEST--
Döngüsel başvurular toplanır, bellek geri verilir
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
$once = SharpExcel\memory_usage();
for ($i = 0; $i < 50; ++$i) {
    $kitap = new SharpExcel\Workbook();
    $kitap->getSheet(0)->setValue('A1', str_repeat('x', 10000));
    // Kapanış kitabı, kitap da kapanışı tutar.
    $kitap->registerFunction('KENDIM', function () use ($kitap) { return $kitap->getSheetCount(); });
}
$dolu = SharpExcel\memory_usage() - $once;
unset($kitap);
$toplanan = gc_collect_cycles();
var_dump($dolu > 500000, $toplanan >= 50, SharpExcel\memory_usage() - $once);
?>
--EXPECT--
bool(true)
bool(true)
int(0)
