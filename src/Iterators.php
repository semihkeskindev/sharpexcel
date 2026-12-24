<?php

/** foreach ($excel->getWorksheetIterator() as $worksheet) */
class PHPExcel_WorksheetIterator implements Iterator
{
    /** @var PHPExcel|null */
    private $subject;

    /** @var int */
    private $position = 0;

    public function __construct(?PHPExcel $subject = null)
    {
        $this->subject = $subject;
    }

    #[\ReturnTypeWillChange]
    public function rewind()
    {
        $this->position = 0;
    }

    #[\ReturnTypeWillChange]
    public function current()
    {
        return $this->subject->getSheet($this->position);
    }

    #[\ReturnTypeWillChange]
    public function key()
    {
        return $this->position;
    }

    #[\ReturnTypeWillChange]
    public function next()
    {
        ++$this->position;
    }

    #[\ReturnTypeWillChange]
    public function valid()
    {
        return $this->position < $this->subject->getSheetCount();
    }
}

class PHPExcel_Worksheet_Row
{
    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var int */
    private $rowIndex;

    public function __construct(?PHPExcel_Worksheet $parent = null, $rowIndex = 1)
    {
        $this->worksheet = $parent;
        $this->rowIndex = $rowIndex;
    }

    public function getRowIndex()
    {
        return $this->rowIndex;
    }

    public function getCellIterator($startColumn = 'A', $endColumn = null)
    {
        return new PHPExcel_Worksheet_RowCellIterator($this->worksheet, $this->rowIndex, $startColumn, $endColumn);
    }
}

class PHPExcel_Worksheet_Column
{
    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var string */
    private $columnIndex;

    public function __construct(?PHPExcel_Worksheet $parent = null, $columnIndex = 'A')
    {
        $this->worksheet = $parent;
        $this->columnIndex = $columnIndex;
    }

    public function getColumnIndex()
    {
        return $this->columnIndex;
    }

    public function getCellIterator($startRow = 1, $endRow = null)
    {
        return new PHPExcel_Worksheet_ColumnCellIterator($this->worksheet, $this->columnIndex, $startRow, $endRow);
    }
}

/** Visits the rows; the foreach key is the row number. */
class PHPExcel_Worksheet_RowIterator implements Iterator
{
    /** @var PHPExcel_Worksheet */
    private $subject;

    /** @var int */
    private $position = 1;

    /** @var int */
    private $startRow = 1;

    /** @var int */
    private $endRow = 1;

    public function __construct(PHPExcel_Worksheet $subject, $startRow = 1, $endRow = null)
    {
        $this->subject = $subject;
        $this->resetEnd($endRow);
        $this->resetStart($startRow);
    }

    public function resetStart($startRow = 1)
    {
        $highest = $this->subject->getHighestRow();
        if ($startRow > $highest) {
            throw new PHPExcel_Exception("Start row ({$startRow}) is beyond highest row ({$highest})");
        }
        $this->startRow = (int) $startRow;
        $this->endRow = max($this->endRow, $this->startRow);

        return $this->seek($startRow);
    }

    public function resetEnd($endRow = null)
    {
        $this->endRow = (int) ($endRow ?: $this->subject->getHighestRow());

        return $this;
    }

    public function seek($row = 1)
    {
        if ($row < $this->startRow || $row > $this->endRow) {
            throw new PHPExcel_Exception("Row {$row} is out of range ({$this->startRow} - {$this->endRow})");
        }
        $this->position = (int) $row;

        return $this;
    }

    #[\ReturnTypeWillChange]
    public function rewind()
    {
        $this->position = $this->startRow;
    }

    #[\ReturnTypeWillChange]
    public function current()
    {
        return new PHPExcel_Worksheet_Row($this->subject, $this->position);
    }

    #[\ReturnTypeWillChange]
    public function key()
    {
        return $this->position;
    }

    #[\ReturnTypeWillChange]
    public function next()
    {
        ++$this->position;
    }

    public function prev()
    {
        if ($this->position <= $this->startRow) {
            throw new PHPExcel_Exception("Row is already at the beginning of range ({$this->startRow} - {$this->endRow})");
        }
        --$this->position;
    }

    #[\ReturnTypeWillChange]
    public function valid()
    {
        return $this->position <= $this->endRow;
    }
}

/** Visits the columns; the foreach key is the column letter. */
class PHPExcel_Worksheet_ColumnIterator implements Iterator
{
    /** @var PHPExcel_Worksheet|null */
    private $subject;

    /** @var int starts at 0 */
    private $position = 0;

    /** @var int */
    private $startColumn = 0;

    /** @var int */
    private $endColumn = 0;

    public function __construct(?PHPExcel_Worksheet $subject = null, $startColumn = 'A', $endColumn = null)
    {
        $this->subject = $subject;
        $this->resetEnd($endColumn);
        $this->resetStart($startColumn);
    }

    public function resetStart($startColumn = 'A')
    {
        $start = PHPExcel_Cell::columnIndexFromString($startColumn) - 1;
        $highest = $this->subject->getHighestColumn();
        if ($start > PHPExcel_Cell::columnIndexFromString($highest) - 1) {
            throw new PHPExcel_Exception("Start column ({$startColumn}) is beyond highest column ({$highest})");
        }
        $this->startColumn = $start;
        $this->endColumn = max($this->endColumn, $start);

        return $this->seek($startColumn);
    }

    public function resetEnd($endColumn = null)
    {
        $this->endColumn = PHPExcel_Cell::columnIndexFromString($endColumn ?: $this->subject->getHighestColumn()) - 1;

        return $this;
    }

    public function seek($column = 'A')
    {
        $index = PHPExcel_Cell::columnIndexFromString($column) - 1;
        if ($index < $this->startColumn || $index > $this->endColumn) {
            throw new PHPExcel_Exception("Column {$column} is out of range ({$this->letter($this->startColumn)} - {$this->letter($this->endColumn)})");
        }
        $this->position = $index;

        return $this;
    }

    private function letter(int $index): string
    {
        return PHPExcel_Cell::stringFromColumnIndex($index);
    }

    #[\ReturnTypeWillChange]
    public function rewind()
    {
        $this->position = $this->startColumn;
    }

    #[\ReturnTypeWillChange]
    public function current()
    {
        return new PHPExcel_Worksheet_Column($this->subject, $this->letter($this->position));
    }

    #[\ReturnTypeWillChange]
    public function key()
    {
        return $this->letter($this->position);
    }

    #[\ReturnTypeWillChange]
    public function next()
    {
        ++$this->position;
    }

    public function prev()
    {
        if ($this->position <= $this->startColumn) {
            throw new PHPExcel_Exception("Column is already at the beginning of range ({$this->letter($this->startColumn)} - {$this->letter($this->endColumn)})");
        }
        --$this->position;
    }

    #[\ReturnTypeWillChange]
    public function valid()
    {
        return $this->position <= $this->endColumn;
    }
}

/** What the iterators over the cells of a row and of a column have in common. */
abstract class PHPExcel_Worksheet_CellIterator
{
    /** @var PHPExcel_Worksheet|null */
    protected $subject;

    /** @var int */
    protected $position = 0;

    /** @var bool */
    protected $onlyExistingCells = false;

    /** @var array<int, true>|null positions of the existing cells, when only those are visited */
    private $existing;

    /** @var int[] first and last existing position */
    private $bounds = [0, 0];

    /** Positions of the existing cells in the range, in increasing order. */
    abstract protected function existingPositions(): array;

    public function getIterateOnlyExistingCells()
    {
        return $this->onlyExistingCells;
    }

    /** true: cells that do not exist on the sheet are skipped. */
    public function setIterateOnlyExistingCells($value = true)
    {
        $this->onlyExistingCells = (bool) $value;
        $this->existing = null;
        $this->settle(1);
    }

    protected function forgetExisting(): void
    {
        $this->existing = null;
    }

    /**
     * If it is on a cell that does not exist, moves in the given direction, and out of the range if there is no
     * cell in that direction.
     */
    protected function settle(int $direction): void
    {
        if (!$this->onlyExistingCells) {
            return;
        }
        if ($this->existing === null) {
            $positions = $this->existingPositions();
            $this->existing = array_fill_keys($positions, true);
            $this->bounds = $positions ? [$positions[0], end($positions)] : [PHP_INT_MAX, -1];
        }
        while (!isset($this->existing[$this->position])) {
            if ($direction > 0 ? $this->position > $this->bounds[1] : $this->position < $this->bounds[0]) {
                $this->position = $direction > 0 ? PHP_INT_MAX : -1;

                return;
            }
            $this->position += $direction;
        }
    }
}

/** The cells of a row; the foreach key is the column letter. */
class PHPExcel_Worksheet_RowCellIterator extends PHPExcel_Worksheet_CellIterator implements Iterator
{
    /** @var int */
    private $rowIndex;

    /** @var int starts at 0 */
    private $startColumn = 0;

    /** @var int */
    private $endColumn = 0;

    public function __construct(?PHPExcel_Worksheet $subject = null, $rowIndex = 1, $startColumn = 'A', $endColumn = null)
    {
        $this->subject = $subject;
        $this->rowIndex = (int) $rowIndex;
        $this->resetEnd($endColumn);
        $this->resetStart($startColumn);
    }

    protected function existingPositions(): array
    {
        $positions = [];
        foreach ($this->subject->native()->getCells($this->rowIndex) as $coordinate) {
            $column = PHPExcel_Cell::columnIndexFromString(rtrim($coordinate, '0123456789')) - 1;
            if ($column >= $this->startColumn && $column <= $this->endColumn) {
                $positions[] = $column;
            }
        }

        return $positions;
    }

    public function resetStart($startColumn = 'A')
    {
        $this->startColumn = PHPExcel_Cell::columnIndexFromString($startColumn) - 1;
        $this->forgetExisting();
        $this->rewind();

        return $this;
    }

    public function resetEnd($endColumn = null)
    {
        $this->endColumn = PHPExcel_Cell::columnIndexFromString($endColumn ?: $this->subject->getHighestColumn()) - 1;
        $this->forgetExisting();

        return $this;
    }

    public function seek($column = 'A')
    {
        $index = PHPExcel_Cell::columnIndexFromString($column) - 1;
        if ($index < $this->startColumn || $index > $this->endColumn) {
            throw new PHPExcel_Exception("Column {$column} is out of range (" . PHPExcel_Cell::stringFromColumnIndex($this->startColumn) . ' - ' . PHPExcel_Cell::stringFromColumnIndex($this->endColumn) . ')');
        }
        if ($this->onlyExistingCells && !$this->subject->cellExistsByColumnAndRow($index, $this->rowIndex)) {
            throw new PHPExcel_Exception('In "IterateOnlyExistingCells" mode and Cell does not exist');
        }
        $this->position = $index;

        return $this;
    }

    #[\ReturnTypeWillChange]
    public function rewind()
    {
        $this->position = $this->startColumn;
        $this->settle(1);
    }

    #[\ReturnTypeWillChange]
    public function current()
    {
        return $this->subject->getCellByColumnAndRow($this->position, $this->rowIndex);
    }

    #[\ReturnTypeWillChange]
    public function key()
    {
        return PHPExcel_Cell::stringFromColumnIndex($this->position);
    }

    #[\ReturnTypeWillChange]
    public function next()
    {
        ++$this->position;
        $this->settle(1);
    }

    public function prev()
    {
        if ($this->position <= $this->startColumn) {
            throw new PHPExcel_Exception('Column is already at the beginning of range (' . PHPExcel_Cell::stringFromColumnIndex($this->startColumn) . ' - ' . PHPExcel_Cell::stringFromColumnIndex($this->endColumn) . ')');
        }
        --$this->position;
        $this->settle(-1);
    }

    #[\ReturnTypeWillChange]
    public function valid()
    {
        return $this->position >= $this->startColumn && $this->position <= $this->endColumn;
    }
}

/** The cells of a column; the foreach key is the row number. */
class PHPExcel_Worksheet_ColumnCellIterator extends PHPExcel_Worksheet_CellIterator implements Iterator
{
    /** @var string */
    private $columnIndex;

    /** @var int */
    private $startRow = 1;

    /** @var int */
    private $endRow = 1;

    public function __construct(?PHPExcel_Worksheet $subject = null, $columnIndex = 'A', $startRow = 1, $endRow = null)
    {
        $this->subject = $subject;
        $this->columnIndex = strtoupper((string) $columnIndex);
        $this->resetEnd($endRow);
        $this->resetStart($startRow);
    }

    protected function existingPositions(): array
    {
        $positions = [];
        foreach ($this->subject->native()->getCells(0, PHPExcel_Cell::columnIndexFromString($this->columnIndex)) as $coordinate) {
            $row = (int) ltrim($coordinate, 'A..Z');
            if ($row >= $this->startRow && $row <= $this->endRow) {
                $positions[] = $row;
            }
        }

        return $positions;
    }

    public function resetStart($startRow = 1)
    {
        $this->startRow = (int) $startRow;
        $this->forgetExisting();
        $this->rewind();

        return $this;
    }

    public function resetEnd($endRow = null)
    {
        $this->endRow = (int) ($endRow ?: $this->subject->getHighestRow());
        $this->forgetExisting();

        return $this;
    }

    public function seek($row = 1)
    {
        if ($row < $this->startRow || $row > $this->endRow) {
            throw new PHPExcel_Exception("Row {$row} is out of range ({$this->startRow} - {$this->endRow})");
        }
        if ($this->onlyExistingCells && !$this->subject->cellExists($this->columnIndex . $row)) {
            throw new PHPExcel_Exception('In "IterateOnlyExistingCells" mode and Cell does not exist');
        }
        $this->position = (int) $row;

        return $this;
    }

    #[\ReturnTypeWillChange]
    public function rewind()
    {
        $this->position = $this->startRow;
        $this->settle(1);
    }

    #[\ReturnTypeWillChange]
    public function current()
    {
        return $this->subject->getCell($this->columnIndex . $this->position);
    }

    #[\ReturnTypeWillChange]
    public function key()
    {
        return $this->position;
    }

    #[\ReturnTypeWillChange]
    public function next()
    {
        ++$this->position;
        $this->settle(1);
    }

    public function prev()
    {
        if ($this->position <= $this->startRow) {
            throw new PHPExcel_Exception("Row is already at the beginning of range ({$this->startRow} - {$this->endRow})");
        }
        --$this->position;
        $this->settle(-1);
    }

    #[\ReturnTypeWillChange]
    public function valid()
    {
        return $this->position >= $this->startRow && $this->position <= $this->endRow;
    }
}
