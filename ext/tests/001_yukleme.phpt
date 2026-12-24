--TEST--
Eklenti yüklenir ve sınıflarını tanımlar
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
var_dump(version_compare(SharpExcel\VERSION, '1.0.0', '>='), phpversion('sharpexcel') === SharpExcel\VERSION);
foreach (['Exception', 'ReaderException', 'WriterException', 'CalculationException', 'MemoryException'] as $ad) {
    echo $ad, ' < ', get_parent_class("SharpExcel\\$ad"), "\n";
}
var_dump((new ReflectionClass(SharpExcel\Workbook::class))->isFinal(), SharpExcel\memory_usage());
?>
--EXPECT--
bool(true)
bool(true)
Exception < RuntimeException
ReaderException < SharpExcel\Exception
WriterException < SharpExcel\Exception
CalculationException < SharpExcel\Exception
MemoryException < SharpExcel\Exception
bool(true)
int(0)
