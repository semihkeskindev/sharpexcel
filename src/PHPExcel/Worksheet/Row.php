<?php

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
