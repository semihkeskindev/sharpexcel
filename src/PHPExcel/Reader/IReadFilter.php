<?php

/** For reading part of a large file: cells for which it returns false are skipped. */
interface PHPExcel_Reader_IReadFilter
{
    public function readCell($column, $row, $worksheetName = '');
}
