<?php

/**
 * The classes of the extension are only looked up here when the extension is not loaded; instead of "class not
 * found" the error says what to do. The empty declarations below never run: they are there so that Composer's
 * class map finds this file for these names.
 */

namespace SharpExcel;

if (true) {
    throw new \RuntimeException(
        'The "sharpexcel" PHP extension is not loaded for PHP ' . PHP_VERSION . ' (' . PHP_SAPI . '). '
        . 'Build it with "vendor/bin/sharpexcel-install" and enable it with extension=sharpexcel in php.ini.'
    );
} else {
    class Workbook
    {
    }

    class Worksheet
    {
    }

    class Exception
    {
    }

    class ReaderException
    {
    }

    class WriterException
    {
    }

    class CalculationException
    {
    }

    class MemoryException
    {
    }
}
