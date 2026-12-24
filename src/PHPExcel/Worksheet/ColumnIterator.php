<?php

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
