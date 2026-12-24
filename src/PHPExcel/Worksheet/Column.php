<?php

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
