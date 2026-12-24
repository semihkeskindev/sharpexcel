<?php

/** .xlsx */
class PHPExcel_Writer_Excel2007 extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Xlsx';

    /** @var bool */
    private $office2003Compatibility = false;

    public function getOffice2003Compatibility()
    {
        return $this->office2003Compatibility;
    }

    /** Only stored. */
    public function setOffice2003Compatibility($pValue = false)
    {
        $this->office2003Compatibility = (bool) $pValue;

        return $this;
    }
}
