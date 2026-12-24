<?php

class PHPExcel_Shared_TimeZone
{
    /** @var string */
    private static $timezone = 'UTC';

    public static function _validateTimeZone($timezone)
    {
        return in_array($timezone, DateTimeZone::listIdentifiers(DateTimeZone::ALL_WITH_BC), true);
    }

    public static function setTimeZone($timezone)
    {
        if (!self::_validateTimeZone($timezone)) {
            return false;
        }
        self::$timezone = $timezone;

        return true;
    }

    public static function getTimeZone()
    {
        return self::$timezone;
    }

    /** UTC offset of the time zone at that moment (seconds). */
    public static function getTimeZoneAdjustment($timezone, $timestamp)
    {
        $timezone = $timezone ?? self::$timezone;
        if (!self::_validateTimeZone($timezone)) {
            throw new PHPExcel_Exception('Invalid timezone ' . $timezone);
        }

        return (new DateTimeZone($timezone))->getOffset(new DateTime('@' . (int) $timestamp));
    }
}
