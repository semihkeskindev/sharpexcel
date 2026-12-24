--TEST--
Calculating in fibers: suspending and interleaving
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); if (!class_exists('Fiber')) die('skip Fiber requires PHP 8.1'); ?>
--FILE--
<?php
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$workbook->registerFunction('WAIT', function ($n) { return Fiber::suspend("waiting $n") * 2; });
$first = new Fiber(function () use ($workbook, $s) { return $workbook->calculate('=WAIT(1)+1', $s); });
$other = new SharpExcel\Workbook();
$other->registerFunction('WAIT', function ($n) { return Fiber::suspend("waiting $n") * 2; });
$second = new Fiber(function () use ($other) { return $other->calculate('=WAIT(2)+2'); });
echo $first->start(), "\n", $second->start(), "\n";
// The workbook of a suspended calculation can neither be changed nor be calculated from another fiber.
try {
    $s->setValue('A1', 1);
} catch (SharpExcel\Exception $e) {
    echo get_class($e), "\n";
}
$first->resume(10);
$second->resume(20);
echo $first->getReturn(), ' ', $second->getReturn(), "\n";
$s->setValue('A1', 'free');
echo $s->getValue('A1'), "\n";
// An abandoned fiber gives its memory back.
$abandoned = new Fiber(function () use ($workbook, $s) { $workbook->calculate('=WAIT(3)', $s); });
$abandoned->start();
unset($abandoned, $first, $second);
gc_collect_cycles();
$s->setValue('A1', 'free again');
echo $s->getValue('A1'), "\n";
?>
--EXPECT--
waiting 1
waiting 2
SharpExcel\Exception
21 42
free
free again
