--TEST--
İstisna türleri ve kitaba özel sınıflar
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
class Genel extends SharpExcel\Exception {}
class Okuma extends SharpExcel\Exception {}
class Hesap extends SharpExcel\Exception {}
$kitap = new SharpExcel\Workbook();
$s = $kitap->getSheet(0);
dene(function () { SharpExcel\Workbook::fromString('çöp', 'Xlsx'); });
dene(function () { SharpExcel\Workbook::fromString("PK\x03\x04bozuk"); });
dene(function () use ($s) { $s->setTitle('a/b'); });
dene(function () use ($s) { $s->getValue('A0'); });
dene(function () use ($s) { $s->getValue('XFE1'); });
dene(function () use ($s) { $s->getValue('A1048577'); });
dene(function () use ($kitap) { $kitap->getSheet(5); });
dene(function () use ($kitap) { $kitap->toString('Pdf'); });
$kitap->setExceptionClasses(['general' => Genel::class, 'calculation' => Hesap::class]);
dene(function () use ($s) { $s->setTitle('a/b'); });
dene(function () use ($kitap) { $kitap->calculate('=1+'); });
dene(function () use ($kitap) { $kitap->setExceptionClasses(['general' => stdClass::class]); });
dene(function () use ($kitap) { $kitap->setExceptionClasses(['general' => 'OlmayanSinif']); });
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
Genel: Sheet title contains an invalid character (\ / ? * : [ ]): 'a/b'
Hesap: Formula error: unexpected end in '=1+'
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
SharpExcel\Exception: Exception classes must be concrete subclasses of SharpExcel\Exception
