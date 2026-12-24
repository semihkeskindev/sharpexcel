--TEST--
Sayfa tutamakları: silinen sayfa, serbest kalan kitap, eşitlik, kopyalama yasağı
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); ?>
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
$kitap = new SharpExcel\Workbook();
$bir = $kitap->getSheet(0);
$iki = $kitap->createSheet('İki');
$iki->setValue('A1', 'x');
var_dump($bir == $kitap->getSheet(0), $bir == $iki, $bir->getWorkbook() === $kitap);
$kitap->removeSheet(1);
var_dump($iki->isAttached());
dene(function () use ($iki) { $iki->getValue('A1'); });
dene(function () use ($iki, $kitap) { $kitap->copySheet($iki); });
// Kitap değişkeni silinse de sayfa tutamağı kitabı yaşatır.
$bir->setValue('A1', 'duruyor');
unset($kitap, $iki);
echo $bir->getValue('A1'), ' ', $bir->getWorkbook()->getSheetCount(), "\n";
dene(function () use ($bir) { clone $bir; });
dene(function () use ($bir) { clone $bir->getWorkbook(); });
dene(function () use ($bir) { serialize($bir); });
dene(function () use ($bir) { serialize($bir->getWorkbook()); });
foreach (['O:14:"SharpExcel\Workbook":0:{}', 'O:15:"SharpExcel\Worksheet":0:{}', 'C:14:"SharpExcel\Workbook":0:{}'] as $veri) {
    try {
        var_dump(@unserialize($veri));  // PHP 7.4 false döndürür, sonrakiler istisna verir
    } catch (Exception $e) {
        var_dump(false);
    }
}
dene(function () { (new ReflectionClass(SharpExcel\Worksheet::class))->newInstanceWithoutConstructor()->getTitle(); });
dene(function () { (new ReflectionClass(SharpExcel\Workbook::class))->newInstanceWithoutConstructor()->getSheetCount(); });
var_dump((new ReflectionMethod(SharpExcel\Worksheet::class, '__construct'))->isPrivate());
// Son sayfa silinemez, aynı kitabın kurucusu yeniden çağrılamaz.
dene(function () use ($bir) { $bir->getWorkbook()->removeSheet(0); });
dene(function () use ($bir) { $bir->getWorkbook()->__construct(); });
echo $bir->getValue('A1'), "\n";
?>
--EXPECT--
bool(true)
bool(false)
bool(true)
bool(false)
SharpExcel\Exception: The worksheet has been removed from its workbook
SharpExcel\Exception: The worksheet has been removed from its workbook
duruyor 1
Error: Trying to clone an uncloneable object of class SharpExcel\Worksheet
Error: Trying to clone an uncloneable object of class SharpExcel\Workbook
Exception: Serialization of 'SharpExcel\Worksheet' is not allowed
Exception: Serialization of 'SharpExcel\Workbook' is not allowed
bool(false)
bool(false)
bool(false)
ReflectionException: Class SharpExcel\Worksheet is an internal class marked as final that cannot be instantiated without invoking its constructor
ReflectionException: Class SharpExcel\Workbook is an internal class marked as final that cannot be instantiated without invoking its constructor
bool(true)
SharpExcel\Exception: A workbook must contain at least one sheet
SharpExcel\Exception: The workbook has already been constructed
duruyor
