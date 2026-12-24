<?php

namespace SharpExcel\Compat;

/**
 * Address helpers.
 *
 * @internal
 */
final class Coordinates
{
    /** A single cell: "$b$7" → "B7". */
    public static function cell(string $coordinate): string
    {
        return strtoupper(str_replace('$', '', $coordinate));
    }

    /** "a" → "A:A", "3" → "3:3", "A1:B2,D4" → "A1:B2 D4", "B2:A1" → "A1:B2" */
    public static function normalizeRanges(string $ranges): string
    {
        $parts = preg_split('/[\s,]+/', self::cell($ranges), -1, PREG_SPLIT_NO_EMPTY);
        foreach ($parts as $i => $part) {
            if (preg_match('/^(?:[A-Z]+|[0-9]+)$/D', $part)) {
                $parts[$i] = $part . ':' . $part;
            } elseif (preg_match('/^([A-Z]+)([0-9]+):([A-Z]+)([0-9]+)$/D', $part, $m)) {
                $columns = [\PHPExcel_Cell::columnIndexFromString($m[1]), \PHPExcel_Cell::columnIndexFromString($m[3])];
                $rows = [(int) $m[2], (int) $m[4]];
                $first = \PHPExcel_Cell::stringFromColumnIndex(min($columns) - 1) . min($rows);
                $last = \PHPExcel_Cell::stringFromColumnIndex(max($columns) - 1) . max($rows);
                $parts[$i] = $first === $last ? $first : $first . ':' . $last;
            }
        }

        return implode(' ', $parts);
    }

    /** Two corners whose columns start at 0 → "A1:C5" */
    public static function block($column1, $row1, $column2, $row2): string
    {
        return \PHPExcel_Cell::stringFromColumnIndex($column1) . $row1 . ':' . \PHPExcel_Cell::stringFromColumnIndex($column2) . $row2;
    }
}
