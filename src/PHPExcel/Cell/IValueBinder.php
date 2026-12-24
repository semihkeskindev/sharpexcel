<?php

/** Decides how a value given to a cell is stored. */
interface PHPExcel_Cell_IValueBinder
{
    public function bindValue(PHPExcel_Cell $cell, $value = null);
}
