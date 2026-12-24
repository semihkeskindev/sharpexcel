<?php

use SharpExcel\Compat\Coordinates;

/** Puts drop-down filter buttons on the header row. */
class PHPExcel_Worksheet_AutoFilter
{
    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var string "A1:D20" or "" */
    private $range = '';

    /** @var array<string, PHPExcel_Worksheet_AutoFilter_Column> column letter → its rules */
    private $columns = [];

    public function __construct($pRange = '', ?PHPExcel_Worksheet $pSheet = null)
    {
        $this->worksheet = $pSheet;
        $this->setRange($pRange);
    }

    /** @internal */
    public function export(): ?array
    {
        if ($this->range === '') {
            return null;
        }
        $columns = [];
        foreach ($this->columns as $letter => $column) {
            $rules = $column->export();
            if ($rules) {
                $columns[PHPExcel_Cell::columnIndexFromString($letter)] = $rules;
            }
        }

        return ['range' => $this->range, 'columns' => $columns];
    }

    /** @internal */
    public function import(?array $values): void
    {
        $this->range = $values['range'] ?? '';
        $this->columns = [];
        foreach ($values['columns'] ?? [] as $index => $rules) {
            $letter = PHPExcel_Cell::stringFromColumnIndex($index - 1);
            $this->columns[$letter] = $column = new PHPExcel_Worksheet_AutoFilter_Column($letter, $this);
            $column->import($rules);
        }
    }

    public function getParent()
    {
        return $this->worksheet;
    }

    public function setParent(?PHPExcel_Worksheet $pSheet = null)
    {
        $this->worksheet = $pSheet;

        return $this;
    }

    public function getRange()
    {
        return $this->range;
    }

    /** The rules of columns that end up outside the range are deleted; "" removes the filter. */
    public function setRange($pRange = '')
    {
        $range = (string) PHPExcel_Worksheet::extractSheetTitle((string) $pRange, true)[1];
        if ($range === '') {
            $this->range = '';
            $this->columns = [];

            return $this;
        }
        if (strpos($range, ':') === false) {
            throw new PHPExcel_Exception('Autofilter must be set on a range of cells.');
        }
        $this->range = Coordinates::normalizeRanges($range);
        [$first, $last] = PHPExcel_Cell::rangeBoundaries($this->range);
        foreach ($this->columns as $letter => $column) {
            $index = PHPExcel_Cell::columnIndexFromString($letter);
            if ($index < $first[0] || $index > $last[0]) {
                unset($this->columns[$letter]);
            }
        }

        return $this;
    }

    /** @return array<string, PHPExcel_Worksheet_AutoFilter_Column> */
    public function getColumns()
    {
        return $this->columns;
    }

    /** Position of the column within the range (starting at 0); throws if it is outside. */
    public function testColumnInRange($column)
    {
        if ($this->range === '') {
            throw new PHPExcel_Exception('No autofilter range is defined.');
        }
        $index = PHPExcel_Cell::columnIndexFromString($column);
        [$first, $last] = PHPExcel_Cell::rangeBoundaries($this->range);
        if ($index < $first[0] || $index > $last[0]) {
            throw new PHPExcel_Exception('Column is outside of current autofilter range.');
        }

        return $index - $first[0];
    }

    public function getColumnOffset($pColumn)
    {
        return $this->testColumnInRange($pColumn);
    }

    public function getColumn($pColumn)
    {
        $this->testColumnInRange($pColumn);
        $letter = strtoupper((string) $pColumn);

        return $this->columns[$letter] ?? $this->columns[$letter] = new PHPExcel_Worksheet_AutoFilter_Column($letter, $this);
    }

    public function getColumnByOffset($pColumnOffset = 0)
    {
        [$first] = PHPExcel_Cell::rangeBoundaries($this->range);

        return $this->getColumn(PHPExcel_Cell::stringFromColumnIndex($first[0] + $pColumnOffset - 1));
    }

    /** @param PHPExcel_Worksheet_AutoFilter_Column|string $pColumn */
    public function setColumn($pColumn)
    {
        if ($pColumn instanceof PHPExcel_Worksheet_AutoFilter_Column) {
            $letter = $pColumn->getColumnIndex();
        } elseif (is_string($pColumn) && $pColumn !== '') {
            $letter = $pColumn;
        } else {
            throw new PHPExcel_Exception('Column is not within the autofilter range.');
        }
        $this->testColumnInRange($letter);
        if ($pColumn instanceof PHPExcel_Worksheet_AutoFilter_Column) {
            $pColumn->setParent($this);
        } else {
            $pColumn = new PHPExcel_Worksheet_AutoFilter_Column($letter, $this);
        }
        $this->columns[strtoupper((string) $letter)] = $pColumn;
        ksort($this->columns);

        return $this;
    }

    public function clearColumn($pColumn)
    {
        $this->testColumnInRange($pColumn);
        unset($this->columns[strtoupper((string) $pColumn)]);

        return $this;
    }

    public function shiftColumn($fromColumn = null, $toColumn = null)
    {
        [$from, $to] = [strtoupper((string) $fromColumn), strtoupper((string) $toColumn)];
        if ($to !== '' && isset($this->columns[$from])) {
            $column = $this->columns[$from];
            unset($this->columns[$from]);
            $column->setColumnIndex($to);
            $column->setParent($this);
            $this->columns[$to] = $column;
            ksort($this->columns);
        }

        return $this;
    }

    /** Hides the rows that do not match the rules. Excel does not do this by itself on opening the file. */
    public function showHideRows()
    {
        if ($this->worksheet) {
            $this->worksheet->book()->prepared();
            $this->worksheet->native()->setAutoFilter($this->export());
            $this->worksheet->native()->applyAutoFilter();
        }

        return $this;
    }

    public function __toString()
    {
        return $this->range;
    }

    public function __clone()
    {
        $this->worksheet = null;
        foreach ($this->columns as $letter => $column) {
            $this->columns[$letter] = clone $column;
            $this->columns[$letter]->setParent($this);
        }
    }
}
