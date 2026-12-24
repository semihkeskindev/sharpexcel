<?php

class PHPExcel_Cell_DefaultValueBinder implements PHPExcel_Cell_IValueBinder
{
    public function bindValue(PHPExcel_Cell $cell, $value = null)
    {
        if (is_object($value) && !$value instanceof PHPExcel_RichText) {
            $value = self::scalarValue($value);
        }
        $cell->setValueExplicit($value, static::dataTypeForValue($value));

        return true;
    }

    /**
     * Converts an object into a value that can be written to a cell: dates become text such as "2026-12-23
     * 14:30:00".
     *
     * @internal
     */
    public static function scalarValue(object $value): string
    {
        if ($value instanceof DateTimeInterface) {
            return $value->format('Y-m-d H:i:s');
        }
        if ($value instanceof \UnitEnum) {
            return (string) ($value instanceof \BackedEnum ? $value->value : $value->name);
        }
        if (!method_exists($value, '__toString')) {
            throw new PHPExcel_Exception('Objects of class ' . get_class($value) . ' cannot be stored in a cell.');
        }

        return (string) $value;
    }

    public static function dataTypeForValue($pValue = null)
    {
        if ($pValue === null) {
            return PHPExcel_Cell_DataType::TYPE_NULL;
        }
        if ($pValue === '' || is_array($pValue)) {
            return PHPExcel_Cell_DataType::TYPE_STRING;
        }
        if ($pValue instanceof PHPExcel_RichText) {
            return PHPExcel_Cell_DataType::TYPE_INLINE;
        }
        if (is_bool($pValue)) {
            return PHPExcel_Cell_DataType::TYPE_BOOL;
        }
        if (is_int($pValue) || is_float($pValue)) {
            return PHPExcel_Cell_DataType::TYPE_NUMERIC;
        }
        $pValue = (string) $pValue;
        if ($pValue[0] === '=' && strlen($pValue) > 1) {
            return PHPExcel_Cell_DataType::TYPE_FORMULA;
        }
        // "++" does not give back digits: with "+", long rows of digits that are not a number would take quadratic time.
        if (preg_match('/^[+\-]?(?:\d++(?:\.\d*+)?|\.\d++)(?:[Ee][\-+]?\d{1,4})?$/D', $pValue)) {
            // "007" and numbers longer than 19 digits would be damaged by converting them to numbers.
            $digits = ltrim($pValue, '+-');
            if (strlen($digits) > 1 && $digits[0] === '0' && $digits[1] !== '.') {
                return PHPExcel_Cell_DataType::TYPE_STRING;
            }
            if (strpos($pValue, '.') === false && (float) $pValue > PHP_INT_MAX) {
                return PHPExcel_Cell_DataType::TYPE_STRING;
            }

            return PHPExcel_Cell_DataType::TYPE_NUMERIC;
        }

        return isset(PHPExcel_Cell_DataType::getErrorCodes()[$pValue]) ? PHPExcel_Cell_DataType::TYPE_ERROR : PHPExcel_Cell_DataType::TYPE_STRING;
    }
}
