<?php

class PHPExcel_Cell_DataType
{
    public const TYPE_STRING2 = 'str';
    public const TYPE_STRING = 's';
    public const TYPE_FORMULA = 'f';
    public const TYPE_NUMERIC = 'n';
    public const TYPE_BOOL = 'b';
    public const TYPE_NULL = 'null';
    public const TYPE_INLINE = 'inlineStr';
    public const TYPE_ERROR = 'e';

    /** @return array<string, int> error text → its number in Excel */
    public static function getErrorCodes()
    {
        return ['#NULL!' => 0, '#DIV/0!' => 1, '#VALUE!' => 2, '#REF!' => 3, '#NAME?' => 4, '#NUM!' => 5, '#N/A' => 6];
    }

    public static function dataTypeForValue($pValue = null)
    {
        return PHPExcel_Cell_DefaultValueBinder::dataTypeForValue($pValue);
    }

    /** Cuts to Excel's cell limit (32767 characters) and turns line breaks into LF. */
    public static function checkString($pValue = null)
    {
        if ($pValue instanceof PHPExcel_RichText) {
            return $pValue;
        }

        return str_replace(["\r\n", "\r"], "\n", PHPExcel_Shared_String::Substring((string) $pValue, 0, 32767));
    }

    public static function checkErrorCode($pValue = null)
    {
        $pValue = (string) $pValue;

        return isset(self::getErrorCodes()[$pValue]) ? $pValue : '#NULL!';
    }
}
