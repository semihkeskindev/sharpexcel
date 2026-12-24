--TEST--
The extension describes itself in phpinfo()
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
(new ReflectionExtension('sharpexcel'))->info();
var_dump(phpversion('sharpexcel') === SharpExcel\VERSION);
?>
--EXPECTF--
sharpexcel

SharpExcel support => enabled
Extension version => %d.%d.%d%S
Reads => xlsx, xls, ods, csv
Writes => xlsx, xls, ods, csv, html

%Abool(true)
