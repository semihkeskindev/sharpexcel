--TEST--
Sheet handles: deleted sheet, released workbook, equality, no cloning
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$first = $workbook->getSheet(0);
$second = $workbook->createSheet('Zwölf');
$second->setValue('A1', 'x');
var_dump($first == $workbook->getSheet(0), $first == $second, $first->getWorkbook() === $workbook);
$workbook->removeSheet(1);
var_dump($second->isAttached());
attempt(function () use ($second) { $second->getValue('A1'); });
attempt(function () use ($second, $workbook) { $workbook->copySheet($second); });
// A sheet handle keeps the workbook alive even if the workbook variable is deleted.
$first->setValue('A1', 'still here');
unset($workbook, $second);
echo $first->getValue('A1'), ' ', $first->getWorkbook()->getSheetCount(), "\n";
attempt(function () use ($first) { clone $first; });
attempt(function () use ($first) { clone $first->getWorkbook(); });
attempt(function () use ($first) { serialize($first); });
attempt(function () use ($first) { serialize($first->getWorkbook()); });
foreach (['O:14:"SharpExcel\Workbook":0:{}', 'O:15:"SharpExcel\Worksheet":0:{}', 'C:14:"SharpExcel\Workbook":0:{}'] as $data) {
    try {
        var_dump(@unserialize($data));  // PHP 7.4 returns false, later versions throw
    } catch (Exception $e) {
        var_dump(false);
    }
}
attempt(function () { (new ReflectionClass(SharpExcel\Worksheet::class))->newInstanceWithoutConstructor()->getTitle(); });
attempt(function () { (new ReflectionClass(SharpExcel\Workbook::class))->newInstanceWithoutConstructor()->getSheetCount(); });
var_dump((new ReflectionMethod(SharpExcel\Worksheet::class, '__construct'))->isPrivate());
// The last sheet cannot be deleted, and the constructor of a workbook cannot be called again.
attempt(function () use ($first) { $first->getWorkbook()->removeSheet(0); });
attempt(function () use ($first) { $first->getWorkbook()->__construct(); });
echo $first->getValue('A1'), "\n";
?>
--EXPECT--
bool(true)
bool(false)
bool(true)
bool(false)
SharpExcel\Exception: The worksheet has been removed from its workbook
SharpExcel\Exception: The worksheet has been removed from its workbook
still here 1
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
still here
