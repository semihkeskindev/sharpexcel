<?php

/** .ods */
class PHPExcel_Reader_OOCalc extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Ods';

    /** Writes only the values of the sheets, to the sheets at the same positions in an existing workbook. */
    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        foreach ($this->load($pFilename)->getAllSheets() as $index => $sheet) {
            $this->copyValues($sheet, $objPHPExcel, $index);
        }

        return $objPHPExcel;
    }
}
