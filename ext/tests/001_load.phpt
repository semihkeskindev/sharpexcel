--TEST--
The extension loads and defines its classes
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
var_dump(version_compare(SharpExcel\VERSION, '1.0.0', '>='), phpversion('sharpexcel') === SharpExcel\VERSION);
foreach (['Exception', 'ReaderException', 'WriterException', 'CalculationException', 'MemoryException'] as $name) {
    echo $name, ' < ', get_parent_class("SharpExcel\\$name"), "\n";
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
