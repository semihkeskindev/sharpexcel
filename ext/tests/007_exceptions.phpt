--TEST--
Exception types and classes set per workbook
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
class General extends SharpExcel\Exception {}
class Reading extends SharpExcel\Exception {}
class Calculation extends SharpExcel\Exception {}
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
attempt(function () { SharpExcel\Workbook::fromString('garbage', 'Xlsx'); });
attempt(function () { SharpExcel\Workbook::fromString("PK\x03\x04broken"); });
attempt(function () use ($s) { $s->setTitle('a/b'); });
attempt(function () use ($s) { $s->getValue('A0'); });
attempt(function () use ($s) { $s->getValue('XFE1'); });
attempt(function () use ($s) { $s->getValue('A1048577'); });
attempt(function () use ($workbook) { $workbook->getSheet(5); });
attempt(function () use ($workbook) { $workbook->toString('Pdf'); });
$workbook->setExceptionClasses(['general' => General::class, 'calculation' => Calculation::class]);
attempt(function () use ($s) { $s->setTitle('a/b'); });
attempt(function () use ($workbook) { $workbook->calculate('=1+'); });
attempt(function () use ($workbook) { $workbook->setExceptionClasses(['general' => stdClass::class]); });
attempt(function () use ($workbook) { $workbook->setExceptionClasses(['general' => 'NoSuchClass']); });
?>
--EXPECT--
SharpExcel\ReaderException: Not a ZIP archive
SharpExcel\ReaderException: Unrecognised file format
SharpExcel\Exception: Sheet title contains an invalid character (\ / ? * : [ ]): 'a/b'
SharpExcel\Exception: Invalid cell coordinate: 'A0'
SharpExcel\Exception: Invalid cell coordinate: 'XFE1'
SharpExcel\Exception: Invalid cell coordinate: 'A1048577'
SharpExcel\Exception: Sheet index out of range: 5 (workbook has 1 sheets)
SharpExcel\WriterException: Unknown file format: 'Pdf'
General: Sheet title contains an invalid character (\ / ? * : [ ]): 'a/b'
Calculation: Formula Error: unexpected end in '=1+'
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
