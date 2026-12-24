<?php

/** Calculates how formulas and addresses move when rows or columns are inserted. */
class PHPExcel_ReferenceHelper
{
    /** A cell, a range of cells, whole columns ("A:C") or whole rows ("1:3"), with an optional sheet name */
    private const REFERENCE = "~(?<![\\w.\$!:'\"])((?:'(?:[^']|'')*'|[\\w.]+)!)?(?:(\\\$?[A-Z]{1,3}\\\$?\\d{1,7})(?::(\\\$?[A-Z]{1,3}\\\$?\\d{1,7}))?|(\\\$?[A-Z]{1,3}):(\\\$?[A-Z]{1,3})|(\\\$?\\d{1,7}):(\\\$?\\d{1,7}))(?![\\w.(!:])~u";

    /** @var self|null */
    private static $instance;

    protected function __construct()
    {
    }

    public static function getInstance()
    {
        return self::$instance ?? self::$instance = new self();
    }

    public static function columnSort($a, $b)
    {
        return PHPExcel_Cell::columnIndexFromString($a) <=> PHPExcel_Cell::columnIndexFromString($b);
    }

    public static function columnReverseSort($a, $b)
    {
        return self::columnSort($b, $a);
    }

    public static function cellSort($a, $b)
    {
        [$columnA, $rowA] = PHPExcel_Cell::coordinateFromString($a);
        [$columnB, $rowB] = PHPExcel_Cell::coordinateFromString($b);

        return (int) $rowA <=> (int) $rowB ?: self::columnSort($columnA, $columnB);
    }

    public static function cellReverseSort($a, $b)
    {
        return self::cellSort($b, $a);
    }

    /** A negative number deletes that many rows or columns before $pBefore. */
    public function insertNewBefore($pBefore = 'A1', $pNumCols = 0, $pNumRows = 0, ?PHPExcel_Worksheet $pSheet = null)
    {
        if (!$pSheet) {
            throw new PHPExcel_Exception('A worksheet is required.');
        }
        [$column, $row] = PHPExcel_Cell::coordinateFromString($pBefore);
        $column = PHPExcel_Cell::columnIndexFromString($column) - 1;
        if ($pNumCols > 0) {
            $pSheet->insertNewColumnBeforeByIndex($column, $pNumCols);
        } elseif ($pNumCols < 0) {
            $pSheet->removeColumnByIndex($column + $pNumCols, -$pNumCols);
        }
        if ($pNumRows > 0) {
            $pSheet->insertNewRowBefore((int) $row, $pNumRows);
        } elseif ($pNumRows < 0) {
            $pSheet->removeRow((int) $row + $pNumRows, -$pNumRows);
        }
    }

    /**
     * Moves the references in a formula; those fixed with "$" and those before $pBefore do not change. With
     * $pBefore "A1" it gives the result of copying the formula to another cell.
     *
     * @param string $sheetName of the references that name a sheet, only those to this sheet move
     */
    public function updateFormulaReferences($pFormula = '', $pBefore = 'A1', $pNumCols = 0, $pNumRows = 0, $sheetName = '')
    {
        $parts = explode('"', (string) $pFormula);
        foreach ($parts as $i => $part) {
            if ($i % 2 === 1) {
                continue;  // text in quotes
            }
            $parts[$i] = preg_replace_callback(self::REFERENCE, function (array $m) use ($pBefore, $pNumCols, $pNumRows, $sheetName) {
                $prefix = $m[1] ?? '';
                if ($prefix !== '' && trim(str_replace("''", "'", rtrim($prefix, '!')), "'") !== trim($sheetName, "'")) {
                    return $m[0];
                }
                $corners = array_filter(array_slice($m, 2), 'strlen');

                return $prefix . implode(':', array_map(function (string $corner) use ($pBefore, $pNumCols, $pNumRows) {
                    return $this->shift($corner, $pBefore, (int) $pNumCols, (int) $pNumRows);
                }, $corners));
            }, $part);
        }

        return implode('"', $parts);
    }

    /** "B2", "$B2", "C" or "7" */
    private function shift(string $reference, string $before, int $columns, int $rows): string
    {
        preg_match('/^(\$?)([A-Z]*)(\$?)(\d*)$/D', $reference, $m);
        [$beforeColumn, $beforeRow] = PHPExcel_Cell::coordinateFromString($before);
        [, $columnMark, $column, $rowMark, $row] = $m;
        if ($column === '') {  // whole row: a single "$" belongs to the row
            [$columnMark, $rowMark] = ['', $columnMark . $rowMark];
        }
        if ($column !== '' && $columnMark === '' && PHPExcel_Cell::columnIndexFromString($column) >= PHPExcel_Cell::columnIndexFromString($beforeColumn)) {
            $index = PHPExcel_Cell::columnIndexFromString($column) - 1 + $columns;
            if ($index < 0 || $index > 16383) {
                return '#REF!';
            }
            $column = PHPExcel_Cell::stringFromColumnIndex($index);
        }
        if ($row !== '' && $rowMark === '' && (int) $row >= (int) $beforeRow) {
            $row = (int) $row + $rows;
            if ($row < 1 || $row > 1048576) {
                return '#REF!';
            }
        }

        return $columnMark . $column . $rowMark . $row;
    }

    /** An address without a sheet name, such as "A1:B5". */
    public function updateCellReference($pCellRange = 'A1', $pBefore = 'A1', $pNumCols = 0, $pNumRows = 0)
    {
        return strpos($pCellRange, '!') === false ? $this->updateFormulaReferences($pCellRange, $pBefore, $pNumCols, $pNumRows) : $pCellRange;
    }

    /** The engine itself updates formulas when the name of a sheet changes. */
    public function updateNamedFormulas(PHPExcel $pPhpExcel, $oldName = '', $newName = '')
    {
    }

    final public function __clone()
    {
        throw new PHPExcel_Exception('Cloning a Singleton is not allowed!');
    }
}
