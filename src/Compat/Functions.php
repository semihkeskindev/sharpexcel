<?php

namespace SharpExcel\Compat;

/**
 * Direct calls such as PHPExcel_Calculation_Financial::PMT(...): the function is calculated by the engine.
 * Arrays are written to a temporary sheet and passed as ranges, single values are put into the formula.
 *
 * @internal
 */
abstract class Functions
{
    /** Those whose method name differs from the name in Excel */
    protected const NAMES = [];

    /** @var Book|null */
    private static $scratch;

    /** @return mixed the result; errors as text such as "#N/A" */
    public static function __callStatic(string $name, array $arguments)
    {
        return self::evaluate(static::NAMES[$name] ?? str_replace('_', '.', strtoupper($name)), $arguments);
    }

    /** @return mixed */
    protected static function evaluate(string $function, array $arguments)
    {
        $limits = preg_match('/^[A-Z][A-Z0-9.]*$/D', $function) ? \SharpExcel\Workbook::getFunctionArguments($function) : null;
        if ($limits === null) {
            throw new \BadMethodCallException("Unknown spreadsheet function: $function()");
        }
        [$least, $most] = $limits;
        // Passing null for an optional argument means not writing it; for a mandatory one it means an empty
        // cell.
        while (count($arguments) > $least && $most >= 0 && end($arguments) === null) {
            array_pop($arguments);
        }
        $arguments = array_pad($arguments, $least, null);
        self::$scratch = self::$scratch ?? Book::create();
        $native = self::$scratch->prepared();
        $sheet = $native->createSheet();
        try {
            $terms = [];
            $row = 2;
            foreach (array_values($arguments) as $i => $argument) {
                if ($argument === null) {
                    $terms[] = $i < $least || $most < 0 ? 'XFC1' : '';
                    continue;
                }
                if (!is_array($argument)) {
                    $terms[] = self::literal($argument);
                    continue;
                }
                $rows = array_map(static function ($line) {
                    return array_values((array) $line);
                }, array_values($argument)) ?: [[null]];
                $sheet->fromArray($rows, 'A' . $row, null, true, 'data');
                $last = $row + count($rows) - 1;
                $terms[] = 'A' . $row . ':' . \PHPExcel_Cell::stringFromColumnIndex(max(1, ...array_map('count', $rows)) - 1) . $last;
                $row = $last + 2;
            }
            $result = $native->calculate('=' . $function . '(' . implode(',', $terms) . ')', $sheet, 'XFD1', true);

            return count($result) === 1 && count($result[0]) === 1 ? $result[0][0] : $result;
        } finally {
            $native->removeSheet($sheet->getIndex());
        }
    }

    private static function literal($value): string
    {
        if (is_bool($value)) {
            return $value ? 'TRUE' : 'FALSE';
        }
        if ($value instanceof \DateTimeInterface) {
            $value = \PHPExcel_Shared_Date::PHPToExcel($value);
        }
        if (is_int($value) || is_float($value)) {
            // Lossless and independent of the decimal separator of the locale
            return is_finite((float) $value) ? '(' . str_replace(',', '.', sprintf('%.17G', $value)) . ')' : '#NUM!';
        }

        $text = (string) $value;

        // In PHPExcel the text "#N/A" is the error itself: IS_NA('#N/A') → true
        return isset(\PHPExcel_Cell_DataType::getErrorCodes()[$text]) ? $text : '"' . str_replace('"', '""', $text) . '"';
    }
}
