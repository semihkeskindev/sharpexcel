--TEST--
A fatal error in a callback ends the script cleanly
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--INI--
memory_limit=64M
--FILE--
<?php
register_shutdown_function(function () { echo "shutdown\n"; });
$workbook = new SharpExcel\Workbook();
$workbook->registerFunction('BIG', function ($n) { return strlen(str_repeat('x', $n)); });
echo $workbook->calculate('=BIG(1000)'), "\n";
echo $workbook->calculate('=1+BIG(2^30)'), "\n";
echo "must not get here\n";
?>
--EXPECTF--
1000

Fatal error: Allowed memory size of 67108864 bytes exhausted%A in %s on line 4%Ashutdown
