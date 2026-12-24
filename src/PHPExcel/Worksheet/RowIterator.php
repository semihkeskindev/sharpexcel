<?php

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
