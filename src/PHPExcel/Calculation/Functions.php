<?php

use SharpExcel\Compat\Functions;

/** Error values and helpers shared by the formula functions. */
class PHPExcel_Calculation_Functions extends Functions
{
    public const COMPATIBILITY_EXCEL = 'Excel';
    public const COMPATIBILITY_GNUMERIC = 'Gnumeric';
    public const COMPATIBILITY_OPENOFFICE = 'OpenOfficeCalc';

    public const RETURNDATE_PHP_NUMERIC = 'P';
    public const RETURNDATE_PHP_OBJECT = 'O';
    public const RETURNDATE_EXCEL = 'E';

    protected const NAMES = ['IS_BLANK' => 'ISBLANK', 'IS_ERR' => 'ISERR', 'IS_ERROR' => 'ISERROR', 'IS_NA' => 'ISNA', 'IS_EVEN' => 'ISEVEN', 'IS_ODD' => 'ISODD',
        'IS_NUMBER' => 'ISNUMBER', 'IS_LOGICAL' => 'ISLOGICAL', 'IS_TEXT' => 'ISTEXT', 'IS_NONTEXT' => 'ISNONTEXT', 'N' => 'N', 'TYPE' => 'TYPE', 'ERROR_TYPE' => 'ERROR.TYPE'];

    /** @var string */
    private static $returnDateType = self::RETURNDATE_EXCEL;

    public static function setCompatibilityMode($compatibilityMode)
    {
        return $compatibilityMode === self::COMPATIBILITY_EXCEL;
    }

    public static function getCompatibilityMode()
    {
        return self::COMPATIBILITY_EXCEL;
    }

    /** Result of the PHPExcel_Calculation_DateTime methods: Excel serial number, Unix time or DateTime. */
    public static function setReturnDateType($returnDateType)
    {
        if (!in_array($returnDateType, [self::RETURNDATE_PHP_NUMERIC, self::RETURNDATE_PHP_OBJECT, self::RETURNDATE_EXCEL], true)) {
            return false;
        }
        self::$returnDateType = $returnDateType;

        return true;
    }

    public static function getReturnDateType()
    {
        return self::$returnDateType;
    }

    public static function DUMMY()
    {
        return '#Not Yet Implemented';
    }

    public static function DIV0()
    {
        return '#DIV/0!';
    }

    public static function NA()
    {
        return '#N/A';
    }

    public static function NaN()
    {
        return '#NUM!';
    }

    public static function NAME()
    {
        return '#NAME?';
    }

    public static function REF()
    {
        return '#REF!';
    }

    public static function null()
    {
        return '#NULL!';
    }

    public static function VALUE()
    {
        return '#VALUE!';
    }

    public static function VERSION()
    {
        return 'SharpExcel ' . \SharpExcel\VERSION;
    }

    /** Flattens nested arrays into a single list. */
    public static function flattenArray($array)
    {
        $flat = [];
        $values = (array) $array;
        array_walk_recursive($values, static function ($value) use (&$flat) {
            $flat[] = $value;
        });

        return $flat;
    }

    public static function flattenSingleValue($value = '')
    {
        while (is_array($value)) {
            $value = array_pop($value);
        }

        return $value;
    }
}
