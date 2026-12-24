<?php

class PHPExcel_Worksheet_ColumnDimension extends PHPExcel_Worksheet_Dimension
{
    public function __construct($pIndex = 'A')
    {
        parent::__construct();
        $this->index = PHPExcel_Cell::columnIndexFromString($pIndex);
    }

    protected function read(): array
    {
        $sheet = $this->worksheet->native();

        return $this->index === null ? ['width' => $sheet->get('sheet')['defaultColumnWidth']] : $sheet->getColumn($this->index);
    }

    protected function write(array $values): void
    {
        $sheet = $this->worksheet->native();
        if ($this->index !== null) {
            $sheet->setColumn($this->index, $values);
        } elseif (isset($values['width'])) {
            $sheet->set('sheet', ['defaultColumnWidth' => $values['width']]);
        }
    }

    public function getColumnIndex()
    {
        return $this->index === null ? null : PHPExcel_Cell::stringFromColumnIndex($this->index - 1);
    }

    public function setColumnIndex($pValue)
    {
        $this->index = PHPExcel_Cell::columnIndexFromString($pValue);

        return $this;
    }

    /** Width in characters; -1 is the default */
    public function getWidth()
    {
        return $this->get('width', -1);
    }

    public function setWidth($pValue = -1)
    {
        return $this->set('width', (float) $pValue);
    }

    public function getAutoSize()
    {
        return $this->get('autoSize', false);
    }

    /** The width is calculated from the content when the file is written. */
    public function setAutoSize($pValue = false)
    {
        return $this->set('autoSize', (bool) $pValue);
    }
}
