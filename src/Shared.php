<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Files;

/** Excel serial number ↔ date. The serial number is the number of days since 1900-01-01; the time is its fraction. */
class PHPExcel_Shared_Date
{
    const CALENDAR_WINDOWS_1900 = 1900;
    const CALENDAR_MAC_1904 = 1904;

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

/** Text helpers and number separators. */
class PHPExcel_Shared_String
{
    const STRING_REGEXP_FRACTION = '(-?)(\d+)\s+(\d+\/\d+)';

    /** @var string|null */
    private static $decimalSeparator;

    /** @var string|null */
    private static $thousandsSeparator;

    /** @var string|null */
    private static $currencyCode;

    public static function getIsMbstringEnabled()
    {
        return function_exists('mb_convert_encoding');
    }

    public static function getIsIconvEnabled()
    {
        return function_exists('iconv');
    }

    public static function buildCharacterSets()
    {
        return true;
    }

    /** Decimal separator in formatted text; if not set, that of the locale chosen with setlocale(). */
    public static function getDecimalSeparator()
    {
        return self::$decimalSeparator ?? self::$decimalSeparator = (localeconv()['decimal_point'] ?: '.');
    }

    public static function setDecimalSeparator($pValue = '.')
    {
        self::$decimalSeparator = $pValue;
    }

    public static function getThousandsSeparator()
    {
        return self::$thousandsSeparator ?? self::$thousandsSeparator = (localeconv()['thousands_sep'] ?: (self::getDecimalSeparator() === ',' ? '.' : ','));
    }

    public static function setThousandsSeparator($pValue = ',')
    {
        self::$thousandsSeparator = $pValue;
    }

    public static function getCurrencyCode()
    {
        return self::$currencyCode ?? self::$currencyCode = (localeconv()['currency_symbol'] ?: '$');
    }

    public static function setCurrencyCode($pValue = '$')
    {
        self::$currencyCode = $pValue;
    }

    /** "_x000D_" → control character */
    public static function ControlCharacterOOXML2PHP($value = '')
    {
        return preg_replace_callback('/_x00([01][0-9A-F])_/', static function (array $m) {
            return chr((int) hexdec($m[1]));
        }, $value);
    }

    public static function ControlCharacterPHP2OOXML($value = '')
    {
        return preg_replace_callback('/[\x00-\x08\x0B\x0C\x0E-\x1F]/', static function (array $m) {
            return sprintf('_x%04X_', ord($m[0]));
        }, $value);
    }

    /** Drops malformed UTF-8 sequences. */
    public static function SanitizeUTF8($value)
    {
        return self::IsUTF8($value) ? $value : self::ConvertEncoding($value, 'UTF-8', 'UTF-8');
    }

    public static function IsUTF8($value = '')
    {
        return $value === '' || preg_match('/^./su', $value) === 1;
    }

    /** Writes a number with a dot, whatever the locale. */
    public static function FormatNumber($value)
    {
        return is_float($value) ? str_replace(',', '.', (string) $value) : (string) $value;
    }

    public static function ConvertEncoding($value, $to, $from)
    {
        if (function_exists('iconv')) {
            $converted = @iconv($from, $to . '//IGNORE', $value);
            if ($converted !== false) {
                return $converted;
            }
        }
        if (function_exists('mb_convert_encoding')) {
            try {
                $converted = @mb_convert_encoding($value, $to, $from);
                if ($converted !== false) {
                    return $converted;
                }
            } catch (ValueError $e) {
                // Unknown encoding (PHP 8)
            }
        }
        throw new PHPExcel_Exception("Cannot convert text from $from to $to.");
    }

    public static function utf16_decode($str, $bom_be = true)
    {
        if (strncmp($str, "\xFE\xFF", 2) === 0 || strncmp($str, "\xFF\xFE", 2) === 0) {
            $bom_be = $str[0] === "\xFE";
            $str = substr($str, 2);
        }

        return self::ConvertEncoding($str, 'UTF-8', $bom_be ? 'UTF-16BE' : 'UTF-16LE');
    }

    public static function CountCharacters($value, $enc = 'UTF-8')
    {
        return function_exists('mb_strlen') ? mb_strlen($value, $enc) : (int) preg_match_all('/./su', $value);
    }

    public static function Substring($pValue = '', $pStart = 0, $pLength = 0)
    {
        if (function_exists('mb_substr')) {
            return mb_substr($pValue, $pStart, $pLength, 'UTF-8');
        }
        preg_match_all('/./su', $pValue, $m);

        return implode('', array_slice($m[0], $pStart, $pLength));
    }

    public static function StrToUpper($pValue = '')
    {
        return function_exists('mb_convert_case') ? mb_convert_case($pValue, MB_CASE_UPPER, 'UTF-8') : strtoupper($pValue);
    }

    public static function StrToLower($pValue = '')
    {
        return function_exists('mb_convert_case') ? mb_convert_case($pValue, MB_CASE_LOWER, 'UTF-8') : strtolower($pValue);
    }

    public static function StrToTitle($pValue = '')
    {
        return function_exists('mb_convert_case') ? mb_convert_case($pValue, MB_CASE_TITLE, 'UTF-8') : ucwords($pValue);
    }

    public static function mb_is_upper($char)
    {
        return self::StrToLower($char) !== $char;
    }

    public static function mb_str_split($string)
    {
        return preg_split('/(?<!^)(?!$)/su', $string);
    }

    public static function StrCaseReverse($pValue = '')
    {
        return implode('', array_map(static function (string $char) {
            return self::mb_is_upper($char) ? self::StrToLower($char) : self::StrToUpper($char);
        }, self::mb_str_split($pValue)));
    }

    /** "1 1/2" → 1.5 */
    public static function convertToNumberIfFraction(&$operand)
    {
        if (!preg_match('~^' . self::STRING_REGEXP_FRACTION . '$~', (string) $operand, $m)) {
            return false;
        }
        [$numerator, $denominator] = explode('/', $m[3]);
        if ((int) $denominator === 0) {
            return false;
        }
        $operand = ($m[1] === '-' ? -1 : 1) * ($m[2] + $numerator / $denominator);

        return true;
    }

    public static function SYLKtoUTF8($pValue = '')
    {
        return $pValue;
    }

    /** Returns the number at the start: "12abc" → 12; the text itself if there is none. */
    public static function testStringAsNumeric($value)
    {
        return is_numeric($value) ? $value : ((float) $value ?: $value);
    }
}

class PHPExcel_Shared_File
{
    /** @var bool */
    private static $useUploadTempDirectory = false;

    public static function setUseUploadTempDirectory($useUploadTempDir = false)
    {
        self::$useUploadTempDirectory = (bool) $useUploadTempDir;
    }

    public static function getUseUploadTempDirectory()
    {
        return self::$useUploadTempDirectory;
    }

    public static function file_exists($pFilename)
    {
        return Files::exists((string) $pFilename);
    }

    public static function realpath($pFilename)
    {
        return Files::isAllowed((string) $pFilename) ? (realpath($pFilename) ?: $pFilename) : '';
    }

    public static function sys_get_temp_dir()
    {
        $upload = self::$useUploadTempDirectory ? (string) ini_get('upload_tmp_dir') : '';

        return $upload !== '' && is_dir($upload) ? (string) realpath($upload) : (string) realpath(sys_get_temp_dir());
    }
}

class PHPExcel_Shared_PasswordHasher
{
    /** Excel's 16-bit password hash: only guards against accidental edits, it provides no security. */
    public static function hashPassword($pPassword = '')
    {
        return SharpExcel\Workbook::hashPassword((string) $pPassword) ?: 'CE4B';
    }

    /** The hash to write to the file; an empty password means "protection without a password". */
    public static function stored($password, $alreadyHashed): string
    {
        return $alreadyHashed || (string) $password === '' ? (string) $password : self::hashPassword($password);
    }
}

class PHPExcel_Shared_CodePage
{
    private const NAMES = [
        0 => 'CP1252', 367 => 'ASCII', 932 => 'CP932', 936 => 'CP936', 949 => 'CP949', 950 => 'CP950', 1200 => 'UTF-16LE', 10000 => 'MAC', 10006 => 'MACGREEK', 10007 => 'MACCYRILLIC',
        10029 => 'MACCENTRALEUROPE', 10079 => 'MACICELAND', 10081 => 'MACTURKISH', 32768 => 'MAC', 32769 => 'CP1252', 65000 => 'UTF-7', 65001 => 'UTF-8',
    ];

    public static function NumberToName($codePage = 1252)
    {
        $codePage = (int) $codePage;
        if (isset(self::NAMES[$codePage])) {
            return self::NAMES[$codePage];
        }
        if ($codePage === 720) {
            throw new PHPExcel_Exception('Code page 720 not supported.');
        }
        if (($codePage >= 437 && $codePage <= 874) || ($codePage >= 1250 && $codePage <= 1258) || $codePage === 1361) {
            return 'CP' . $codePage;
        }
        throw new PHPExcel_Exception('Unknown codepage: ' . $codePage);
    }
}

/** Conversions between units of measurement (96 DPI). */
class PHPExcel_Shared_Drawing
{
    public static function pixelsToEMU($pValue = 0)
    {
        return round($pValue * 9525);
    }

    public static function EMUToPixels($pValue = 0)
    {
        return $pValue != 0 ? round($pValue / 9525) : 0;
    }

    public static function pixelsToCellDimension($pValue, PHPExcel_Style_Font $pDefaultFont)
    {
        return $pValue / PHPExcel_Shared_Font::characterWidth($pDefaultFont);
    }

    public static function cellDimensionToPixels($pValue, PHPExcel_Style_Font $pDefaultFont)
    {
        return (int) round($pValue * PHPExcel_Shared_Font::characterWidth($pDefaultFont));
    }

    public static function pixelsToPoints($pValue = 0)
    {
        return $pValue * 0.75;
    }

    public static function pointsToPixels($pValue = 0)
    {
        return $pValue != 0 ? (int) ceil($pValue / 0.75) : 0;
    }

    public static function degreesToAngle($pValue = 0)
    {
        return (int) round($pValue * 60000);
    }

    public static function angleToDegrees($pValue = 0)
    {
        return $pValue != 0 ? round($pValue / 60000) : 0;
    }

    /** @param string $p_sFile a local BMP file */
    public static function imagecreatefrombmp($p_sFile)
    {
        return Files::exists((string) $p_sFile) ? imagecreatefrombmp($p_sFile) : false;
    }
}

/** Font metrics; the engine estimates the width of text. */
class PHPExcel_Shared_Font
{
    const AUTOSIZE_METHOD_APPROX = 'approx';
    const AUTOSIZE_METHOD_EXACT = 'exact';

    const CHARSET_ANSI_LATIN = 0x00;
    const CHARSET_SYSTEM_DEFAULT = 0x01;
    const CHARSET_SYMBOL = 0x02;
    const CHARSET_ANSI_TURKISH = 0xA2;

    /** @var string */
    private static $autoSizeMethod = self::AUTOSIZE_METHOD_APPROX;

    /** @var string|null */
    private static $trueTypeFontPath;

    /** Both methods use the estimate of the engine; no TTF files are needed. */
    public static function setAutoSizeMethod($pValue = self::AUTOSIZE_METHOD_APPROX)
    {
        if (!in_array($pValue, [self::AUTOSIZE_METHOD_APPROX, self::AUTOSIZE_METHOD_EXACT], true)) {
            return false;
        }
        self::$autoSizeMethod = $pValue;

        return true;
    }

    public static function getAutoSizeMethod()
    {
        return self::$autoSizeMethod;
    }

    public static function setTrueTypeFontPath($pValue = '')
    {
        self::$trueTypeFontPath = $pValue;
    }

    public static function getTrueTypeFontPath()
    {
        return self::$trueTypeFontPath;
    }

    /** @internal width of the "0" character in pixels */
    public static function characterWidth(PHPExcel_Style_Font $font): float
    {
        return max(1.0, round(self::fontSizeToPixels($font->getSize()) * 0.48));
    }

    /** The column width that fits the text. */
    public static function calculateColumnWidth(PHPExcel_Style_Font $font, $cellText = '', $rotation = 0, ?PHPExcel_Style_Font $defaultFont = null)
    {
        $sheet = Book::create($defaultFont ? ['font' => $defaultFont->export()] : null)->native->getSheet(0);
        $sheet->setValue('A1', $cellText instanceof PHPExcel_RichText ? $cellText->getPlainText() : (string) $cellText, 's');
        $sheet->applyStyle('A1', ['font' => $font->export(), 'alignment' => ['rotation' => $rotation]]);
        $sheet->setColumn(1, ['autoSize' => true]);
        $sheet->calculateColumnWidths();

        return $sheet->getColumn(1)['width'];
    }

    public static function getTextWidthPixelsExact($text, PHPExcel_Style_Font $font, $rotation = 0)
    {
        return self::getTextWidthPixelsApprox($text, $font, $rotation);
    }

    public static function getTextWidthPixelsApprox($columnText, ?PHPExcel_Style_Font $font = null, $rotation = 0)
    {
        $font = $font ?? new PHPExcel_Style_Font();

        return PHPExcel_Shared_Drawing::cellDimensionToPixels(self::calculateColumnWidth($font, $columnText, $rotation, $font), $font);
    }

    public static function fontSizeToPixels($fontSizeInPoints = 11)
    {
        return (int) ((4 / 3) * $fontSizeInPoints);
    }

    public static function inchSizeToPixels($sizeInInch = 1)
    {
        return $sizeInInch * 96;
    }

    public static function centimeterSizeToPixels($sizeInCm = 1)
    {
        return $sizeInCm * 37.795275591;
    }

    public static function getCharsetFromFontName($name)
    {
        return in_array($name, ['Symbol', 'Wingdings', 'Wingdings 2', 'Wingdings 3'], true) ? self::CHARSET_SYMBOL : self::CHARSET_ANSI_LATIN;
    }

    public static function getDefaultColumnWidthByFont(PHPExcel_Style_Font $font, $pPixels = false)
    {
        $pixels = (int) (8.43 * self::characterWidth($font)) + 5;

        return $pPixels ? $pixels : round($pixels / self::characterWidth($font), 8);
    }

    /** Points */
    public static function getDefaultRowHeightByFont(PHPExcel_Style_Font $font)
    {
        return round($font->getSize() * 1.36 * 4) / 4;
    }
}
