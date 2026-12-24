<?php

/** Bütün hataların ortak sınıfı; motorun fırlattıkları da bu aileden gelir. */
class PHPExcel_Exception extends \SharpExcel\Exception
{
}

class PHPExcel_Reader_Exception extends PHPExcel_Exception
{
}

class PHPExcel_Writer_Exception extends PHPExcel_Exception
{
}

class PHPExcel_Calculation_Exception extends PHPExcel_Exception
{
}

class PHPExcel_Chart_Exception extends PHPExcel_Exception
{
}
