<?php

/** The common class of all errors; those thrown by the engine belong to this family too. */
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
