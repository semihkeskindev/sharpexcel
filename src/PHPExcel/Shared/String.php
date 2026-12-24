<?php

/** Text helpers and number separators. */
class PHPExcel_Shared_String
{
    public const STRING_REGEXP_FRACTION = '(-?)(\d+)\s+(\d+\/\d+)';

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
        }, (string) $value);
    }

    public static function ControlCharacterPHP2OOXML($value = '')
    {
        return preg_replace_callback('/[\x00-\x08\x0B\x0C\x0E-\x1F]/', static function (array $m) {
            return sprintf('_x%04X_', ord($m[0]));
        }, (string) $value);
    }

    /** Drops malformed UTF-8 sequences. */
    public static function SanitizeUTF8($value)
    {
        return self::IsUTF8($value) ? $value : self::ConvertEncoding((string) $value, 'UTF-8', 'UTF-8');
    }

    public static function IsUTF8($value = '')
    {
        return $value === '' || preg_match('/^./su', (string) $value) === 1;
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
                // PHP 7 only gives a warning for an unknown encoding and then converts the text as if it were UTF-8.
                $converted = @mb_encoding_aliases($from) === false ? false : @mb_convert_encoding($value, $to, $from);
                if ($converted !== false) {
                    return $converted;
                }
            } catch (ValueError $e) {
                // Unknown encoding (PHP 8)
            }
        }
        if (!function_exists('iconv') && !function_exists('mb_convert_encoding')) {
            throw new PHPExcel_Exception('Converting text to another encoding needs the PHP mbstring extension.');
        }
        throw new PHPExcel_Exception("Cannot convert text from $from to $to.");
    }

    public static function utf16_decode($str, $bom_be = true)
    {
        $str = (string) $str;
        if (strncmp($str, "\xFE\xFF", 2) === 0 || strncmp($str, "\xFF\xFE", 2) === 0) {
            $bom_be = $str[0] === "\xFE";
            $str = substr($str, 2);
        }

        return self::ConvertEncoding($str, 'UTF-8', $bom_be ? 'UTF-16BE' : 'UTF-16LE');
    }

    public static function CountCharacters($value, $enc = 'UTF-8')
    {
        return function_exists('mb_strlen') ? mb_strlen((string) $value, $enc) : (int) preg_match_all('/./su', (string) $value);
    }

    public static function Substring($pValue = '', $pStart = 0, $pLength = 0)
    {
        if (function_exists('mb_substr')) {
            return mb_substr((string) $pValue, (int) $pStart, $pLength, 'UTF-8');
        }
        preg_match_all('/./su', (string) $pValue, $m);

        return implode('', array_slice($m[0], (int) $pStart, $pLength));
    }

    public static function StrToUpper($pValue = '')
    {
        return function_exists('mb_convert_case') ? mb_convert_case((string) $pValue, MB_CASE_UPPER, 'UTF-8') : strtoupper((string) $pValue);
    }

    public static function StrToLower($pValue = '')
    {
        return function_exists('mb_convert_case') ? mb_convert_case((string) $pValue, MB_CASE_LOWER, 'UTF-8') : strtolower((string) $pValue);
    }

    public static function StrToTitle($pValue = '')
    {
        return function_exists('mb_convert_case') ? mb_convert_case((string) $pValue, MB_CASE_TITLE, 'UTF-8') : ucwords((string) $pValue);
    }

    public static function mb_is_upper($char)
    {
        return self::StrToLower($char) !== (string) $char;
    }

    public static function mb_str_split($string)
    {
        return preg_split('/(?<!^)(?!$)/su', (string) $string);
    }

    public static function StrCaseReverse($pValue = '')
    {
        return implode('', array_map(static function (string $char) {
            return self::mb_is_upper($char) ? self::StrToLower($char) : self::StrToUpper($char);
        }, self::mb_str_split(self::SanitizeUTF8($pValue))));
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
