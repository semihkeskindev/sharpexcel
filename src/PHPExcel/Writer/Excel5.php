<?php

/** .xls: at most 65,536 rows and 256 columns. Charts are not written. */
class PHPExcel_Writer_Excel5 extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Xls';

    public function setTempDir($pValue = '')
    {
        return $this;
    }
}
