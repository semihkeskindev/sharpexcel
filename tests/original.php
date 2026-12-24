<?php

/**
 * Bootstrap for running tests/Compatibility with PHPExcel 1.8.2 itself instead of this package: the tests must
 * not expect anything that PHPExcel does not do. "make test-original" uses it.
 */

require dirname(__DIR__) . '/vendor/autoload.php';

$original = getenv('PHPEXCEL') ?: dirname(__DIR__) . '/build/phpexcel/Classes/PHPExcel.php';
if (PHP_VERSION_ID >= 80000 || !is_file($original)) {
    fwrite(STDERR, "This needs PHP 7.4 and PHPExcel 1.8.2 in build/phpexcel; see \"make test-original\".\n");
    exit(1);
}
// PHPExcel puts its own autoloader first. It was written for older versions of PHP, hence the notices.
SharpExcel\Tests\TestCase::$errorLevel = E_ERROR | E_USER_ERROR | E_RECOVERABLE_ERROR;
error_reporting(SharpExcel\Tests\TestCase::$errorLevel);
require $original;
