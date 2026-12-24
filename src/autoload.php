<?php

/**
 * For projects that do not use Composer: include this file instead of the old line
 * `require 'Classes/PHPExcel.php'`. Composer projects do not need it.
 */
spl_autoload_register(static function (string $class): void {
    if (strncmp($class, 'SharpExcel\\Compat\\', 18) === 0) {
        $file = 'Compat/' . substr($class, 18);
    } elseif (preg_match('/^SharpExcel\\\\\w+$/D', $class)) {
        $file = 'Compat/MissingExtension';  // if the extension is loaded, these classes are already defined
    } elseif (preg_match('/^PHPExcel(?:_|$)/D', $class)) {
        $file = str_replace('_', '/', $class);
    } else {
        return;
    }
    if (is_file(__DIR__ . "/$file.php")) {
        require_once __DIR__ . "/$file.php";
    }
});
