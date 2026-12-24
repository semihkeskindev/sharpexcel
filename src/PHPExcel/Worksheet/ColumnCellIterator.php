<?php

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
