<?php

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
