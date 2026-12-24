--TEST--
A fatal error in a callback ends the script cleanly
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
register_shutdown_function(function () { echo "shutdown\n"; });
$workbook = new SharpExcel\Workbook();
// Not an exception: PHP leaves the function with a jump past all the C++ code that called it.
$workbook->registerFunction('BROKEN', function ($n) { return $n > 1 ? eval('function strlen() {}') : $n; });
echo $workbook->calculate('=BROKEN(1)'), "\n";
echo $workbook->calculate('=1+BROKEN(2)'), "\n";
echo "must not get here\n";
?>
--EXPECTF--
1

Fatal error: Cannot redeclare %Astrlen() in %s on line 1%Ashutdown
