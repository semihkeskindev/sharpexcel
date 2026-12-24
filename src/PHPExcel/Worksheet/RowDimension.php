<?php

class PHPExcel_Worksheet_RowDimension extends PHPExcel_Worksheet_Dimension
{
    public function __construct($pIndex = 0)
    {
        parent::__construct();
        $this->index = (int) $pIndex;
    }

    protected function read(): array
    {
        $sheet = $this->worksheet->native();

        return $this->index === null ? ['height' => $sheet->get('sheet')['defaultRowHeight']] : $sheet->getRow($this->index);
    }

    protected function write(array $values): void
    {
        $sheet = $this->worksheet->native();
        if ($this->index !== null) {
            $sheet->setRow($this->index, $values);
        } elseif (isset($values['height'])) {
            $sheet->set('sheet', ['defaultRowHeight' => $values['height']]);
        }
    }

    public function getRowIndex()
    {
        return $this->index;
    }

    public function setRowIndex($pValue)
    {
        $this->index = (int) $pValue;

        return $this;
    }

    /** Points; -1 is automatic */
    public function getRowHeight()
    {
        return $this->get('height', -1);
    }

    public function setRowHeight($pValue = -1)
    {
        return $this->set('height', (float) $pValue);
    }

    /** For the default row height: are the rows that were not set hidden? */
    public function getZeroHeight()
    {
        return $this->values['zeroHeight'] ?? false;
    }

    /** Only stored, not written to the file. */
    public function setZeroHeight($pValue = false)
    {
        $this->values['zeroHeight'] = (bool) $pValue;

        return $this;
    }
}
