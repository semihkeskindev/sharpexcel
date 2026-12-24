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
