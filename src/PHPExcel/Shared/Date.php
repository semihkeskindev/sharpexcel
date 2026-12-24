<?php

use SharpExcel\Compat\Book;

/** Excel serial number ↔ date. The serial number is the number of days since 1900-01-01; the time is its fraction. */
class PHPExcel_Shared_Date
{
    public const CALENDAR_WINDOWS_1900 = 1900;
    public const CALENDAR_MAC_1904 = 1904;

    /** Serial number of 1 January 1970 */
    private const EPOCH = [self::CALENDAR_WINDOWS_1900 => 25569, self::CALENDAR_MAC_1904 => 24107];

    private const MONTHS = ['jan' => 1, 'feb' => 2, 'mar' => 3, 'apr' => 4, 'may' => 5, 'jun' => 6, 'jul' => 7, 'aug' => 8, 'sep' => 9, 'oct' => 10, 'nov' => 11, 'dec' => 12];

    /** @var int */
    private static $calendar = self::CALENDAR_WINDOWS_1900;

    /** @var array<string, bool> format code → is it a date */
    private static $dateFormats = [];

    public static function setExcelCalendar($baseDate)
    {
        if (!isset(self::EPOCH[$baseDate])) {
            return false;
        }
        self::$calendar = (int) $baseDate;

        return true;
    }

    public static function getExcelCalendar()
    {
        return self::$calendar;
    }

    /**
     * Converts a serial number to a Unix timestamp. The time in Excel is taken as UTC: print the result with
     * gmdate() or use ExcelToPHPObject().
     */
    public static function ExcelToPHP($dateValue = 0, $adjustToTimezone = false, $timezone = null)
    {
        $dateValue = (float) $dateValue;
        if ($dateValue >= 1 || $dateValue < 0) {
            // Excel takes 1900 for a leap year; days before 1 March 1900 are off by one.
            $epoch = self::EPOCH[self::$calendar] - (self::$calendar === self::CALENDAR_WINDOWS_1900 && $dateValue < 60 ? 1 : 0);
            $timestamp = (int) round(($dateValue - $epoch) * 86400);
        } else {
            $timestamp = (int) gmmktime(0, 0, (int) round($dateValue * 86400));
        }

        return $timestamp + ($adjustToTimezone ? PHPExcel_Shared_TimeZone::getTimeZoneAdjustment($timezone, $timestamp) : 0);
    }

    /** Converts a serial number to a DateTime object in UTC. */
    public static function ExcelToPHPObject($dateValue = 0)
    {
        $seconds = self::ExcelToPHP($dateValue);

        return new DateTime('@' . $seconds);
    }

    /**
     * Converts a date to a serial number.
     *
     * @param DateTimeInterface|int|string $dateValue for an object the time in its own time zone is used, for a
     *     timestamp UTC
     * @return float|false
     */
    public static function PHPToExcel($dateValue = 0, $adjustToTimezone = false, $timezone = null)
    {
        $adjust = static function (int $timestamp) use ($adjustToTimezone, $timezone): int {
            return $adjustToTimezone ? PHPExcel_Shared_TimeZone::getTimeZoneAdjustment($timezone ?: date_default_timezone_get(), $timestamp) : 0;
        };
        if ($dateValue instanceof DateTimeInterface) {
            $parts = array_map('intval', explode(' ', $dateValue->format('Y n j G i s')));

            return self::FormattedPHPToExcel(...$parts) + $adjust($dateValue->getTimestamp()) / 86400;
        }
        if (is_numeric($dateValue)) {
            $timestamp = (int) $dateValue + $adjust((int) $dateValue);

            return self::FormattedPHPToExcel(...array_map('intval', explode(' ', gmdate('Y n j G i s', $timestamp))));
        }

        return is_string($dateValue) ? self::stringToExcel($dateValue) : false;
    }

    public static function FormattedPHPToExcel($year, $month, $day, $hours = 0, $minutes = 0, $seconds = 0)
    {
        $serial = gmmktime(0, 0, 0, (int) $month, (int) $day, (int) $year) / 86400 + self::EPOCH[self::$calendar];
        if (self::$calendar === self::CALENDAR_WINDOWS_1900 && $serial < 61) {
            --$serial;
        }

        return (float) ($serial + ($hours * 3600 + $minutes * 60 + $seconds) / 86400);
    }

    public static function isDateTime(PHPExcel_Cell $pCell)
    {
        return self::isDateTimeFormat($pCell->getStyle()->getNumberFormat());
    }

    public static function isDateTimeFormat(PHPExcel_Style_NumberFormat $pFormat)
    {
        return self::isDateTimeFormatCode($pFormat->getFormatCode());
    }

    public static function isDateTimeFormatCode($pFormatCode = '')
    {
        $code = (string) $pFormatCode;

        return self::$dateFormats[$code] ?? self::$dateFormats[$code] = Book::translate(static function () use ($code) {
            return SharpExcel\Workbook::isDateFormat($code);
        });
    }

    /** "23.12.2026 14:30" → serial number; false if it is not a date. */
    public static function stringToExcel($dateValue = '')
    {
        $part = '(?:\d{1,4}|[a-z]{3,9})';
        if (!preg_match('~^' . $part . '[ ./\-]' . $part . '(?:[ ./\-]\d{1,4})?( \d{1,2}:\d{1,2}(?::\d{1,2})?)?$~i', (string) $dateValue, $m)) {
            return false;
        }
        $time = $m[1] ?? '';
        $date = PHPExcel_Calculation_DateTime::DATEVALUE(substr($dateValue, 0, strlen($dateValue) - strlen($time)));
        $clock = $time === '' ? 0 : PHPExcel_Calculation_DateTime::TIMEVALUE(trim($time));

        return is_numeric($date) && is_numeric($clock) ? $date + $clock : false;
    }

    /** "December" or "Dec" → 12; an unknown value is returned as it is. */
    public static function monthStringToNumber($month)
    {
        return self::MONTHS[strtolower(substr((string) $month, 0, 3))] ?? $month;
    }

    /** "23rd" → 23 */
    public static function dayStringToNumber($day)
    {
        return preg_match('/^(\d+)(?:st|nd|rd|th)$/i', (string) $day, $m) ? (int) $m[1] : $day;
    }
}
