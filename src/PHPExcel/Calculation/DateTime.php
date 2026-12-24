<?php

use SharpExcel\Compat\Functions;

class PHPExcel_Calculation_DateTime extends Functions
{
    protected const NAMES = ['DATETIMENOW' => 'NOW', 'DATENOW' => 'TODAY', 'DAYOFMONTH' => 'DAY', 'DAYOFWEEK' => 'WEEKDAY', 'WEEKOFYEAR' => 'WEEKNUM', 'MONTHOFYEAR' => 'MONTH',
        'HOUROFDAY' => 'HOUR', 'MINUTEOFHOUR' => 'MINUTE', 'SECONDOFMINUTE' => 'SECOND'];

    /** Those that return a date or a time */
    private const DATES = ['DATE', 'DATEVALUE', 'TIME', 'TIMEVALUE', 'EDATE', 'EOMONTH', 'WORKDAY', 'NOW', 'TODAY'];

    public static function __callStatic(string $name, array $arguments)
    {
        array_walk_recursive($arguments, static function (&$value) {
            $value = is_string($value) ? self::readable($value) : $value;
        });
        $function = self::NAMES[$name] ?? strtoupper($name);
        if (($function === 'WORKDAY' || $function === 'NETWORKDAYS') && count($arguments) > 2) {
            // Holidays can be given as an array or one by one; dates in text form are converted to serial
            // numbers.
            $holidays = PHPExcel_Calculation_Functions::flattenArray(array_splice($arguments, 2));
            $arguments[] = array_map([self::class, 'serial'], $holidays);
        }
        $result = self::evaluate($function, $arguments);
        if (!is_numeric($result) || !in_array($function, self::DATES, true)) {
            return $result;
        }
        switch (PHPExcel_Calculation_Functions::getReturnDateType()) {
            case PHPExcel_Calculation_Functions::RETURNDATE_PHP_NUMERIC:
                return $result < 1 ? (int) round($result * 86400) : (int) PHPExcel_Shared_Date::ExcelToPHP($result);
            case PHPExcel_Calculation_Functions::RETURNDATE_PHP_OBJECT:
                return PHPExcel_Shared_Date::ExcelToPHPObject($result);
            default:
                return $result;
        }
    }

    /**
     * PHPExcel reads "07/12/1982" as day/month/year in every language; it also accepts ordinals such as "1st
     * Feb 2010".
     */
    public static function readable(string $text): string
    {
        $text = preg_replace('/(\d)(?:st|nd|rd|th)\b/i', '$1', $text);
        if (!preg_match('~^(\d{1,2})[ ./\-](\d{1,2})[ ./\-](\d{4})$~', $text, $m)) {
            return $text;
        }
        [$day, $month] = $m[2] > 12 ? [$m[2], $m[1]] : [$m[1], $m[2]];

        return sprintf('%04d-%02d-%02d', $m[3], $month, $day);
    }

    /** @return mixed */
    private static function serial($value)
    {
        return is_string($value) && !is_numeric($value) ? self::evaluate('DATEVALUE', [$value]) : $value;
    }

    public static function isLeapYear($year)
    {
        return ($year % 4 === 0 && $year % 100 !== 0) || $year % 400 === 0;
    }

    public static function getDateValue($dateValue)
    {
        return is_numeric($dateValue) ? $dateValue : self::DATEVALUE($dateValue);
    }
}
