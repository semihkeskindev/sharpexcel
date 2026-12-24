<?php

use SharpExcel\Compat\Book;

class PHPExcel_Style_NumberFormat extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const FORMAT_GENERAL = 'General';
    public const FORMAT_TEXT = '@';
    public const FORMAT_NUMBER = '0';
    public const FORMAT_NUMBER_00 = '0.00';
    public const FORMAT_NUMBER_COMMA_SEPARATED1 = '#,##0.00';
    public const FORMAT_NUMBER_COMMA_SEPARATED2 = '#,##0.00_-';
    public const FORMAT_PERCENTAGE = '0%';
    public const FORMAT_PERCENTAGE_00 = '0.00%';
    public const FORMAT_DATE_YYYYMMDD2 = 'yyyy-mm-dd';
    public const FORMAT_DATE_YYYYMMDD = 'yy-mm-dd';
    public const FORMAT_DATE_DDMMYYYY = 'dd/mm/yy';
    public const FORMAT_DATE_DMYSLASH = 'd/m/y';
    public const FORMAT_DATE_DMYMINUS = 'd-m-y';
    public const FORMAT_DATE_DMMINUS = 'd-m';
    public const FORMAT_DATE_MYMINUS = 'm-y';
    public const FORMAT_DATE_XLSX14 = 'mm-dd-yy';
    public const FORMAT_DATE_XLSX15 = 'd-mmm-yy';
    public const FORMAT_DATE_XLSX16 = 'd-mmm';
    public const FORMAT_DATE_XLSX17 = 'mmm-yy';
    public const FORMAT_DATE_XLSX22 = 'm/d/yy h:mm';
    public const FORMAT_DATE_DATETIME = 'd/m/y h:mm';
    public const FORMAT_DATE_TIME1 = 'h:mm AM/PM';
    public const FORMAT_DATE_TIME2 = 'h:mm:ss AM/PM';
    public const FORMAT_DATE_TIME3 = 'h:mm';
    public const FORMAT_DATE_TIME4 = 'h:mm:ss';
    public const FORMAT_DATE_TIME5 = 'mm:ss';
    public const FORMAT_DATE_TIME6 = 'h:mm:ss';
    public const FORMAT_DATE_TIME7 = 'i:s.S';
    public const FORMAT_DATE_TIME8 = 'h:mm:ss;@';
    public const FORMAT_DATE_YYYYMMDDSLASH = 'yy/mm/dd;@';
    public const FORMAT_CURRENCY_USD_SIMPLE = '"$"#,##0.00_-';
    public const FORMAT_CURRENCY_USD = '$#,##0_-';
    public const FORMAT_CURRENCY_EUR_SIMPLE = '[$EUR ]#,##0.00_-';

    protected const BRANCH = ['numberformat'];

    /** Built-in formats that Excel refers to by number (ECMA-376 18.8.30) */
    private const BUILT_IN = [
        0 => 'General', 1 => '0', 2 => '0.00', 3 => '#,##0', 4 => '#,##0.00', 9 => '0%', 10 => '0.00%', 11 => '0.00E+00',
        12 => '# ?/?', 13 => '# ??/??', 14 => 'm/d/yyyy', 15 => 'd-mmm-yy', 16 => 'd-mmm', 17 => 'mmm-yy', 18 => 'h:mm AM/PM',
        19 => 'h:mm:ss AM/PM', 20 => 'h:mm', 21 => 'h:mm:ss', 22 => 'm/d/yyyy h:mm', 37 => '#,##0 ;(#,##0)',
        38 => '#,##0 ;[Red](#,##0)', 39 => '#,##0.00;(#,##0.00)', 40 => '#,##0.00;[Red](#,##0.00)', 45 => 'mm:ss',
        46 => '[h]:mm:ss', 47 => 'mmss.0', 48 => '##0.0E+0', 49 => '@',
    ];

    public function getFormatCode()
    {
        return $this->get('code');
    }

    public function setFormatCode($pValue = self::FORMAT_GENERAL)
    {
        return $this->set('code', $pValue == '' ? self::FORMAT_GENERAL : (string) $pValue);
    }

    /** Built-in number of the format; false if it is not built in. */
    public function getBuiltInFormatCode()
    {
        return self::builtInFormatCodeIndex((string) $this->getFormatCode());
    }

    public function setBuiltInFormatCode($pValue = 0)
    {
        return $this->setFormatCode(self::builtInFormatCode($pValue));
    }

    public static function builtInFormatCode($pIndex)
    {
        return self::BUILT_IN[(int) $pIndex] ?? '';
    }

    public static function builtInFormatCodeIndex($formatCode)
    {
        return array_search($formatCode, self::BUILT_IN, true);
    }

    /**
     * Converts a number to text according to a format code. Values that are not numbers, and "General", are
     * returned as they are.
     *
     * @param callable|null $callBack receives ($text, $code) and returns the final text
     */
    public static function toFormattedString($value = '0', $format = self::FORMAT_GENERAL, $callBack = null)
    {
        if (!is_numeric($value) || $format === self::FORMAT_GENERAL || $format === self::FORMAT_TEXT) {
            return $value;
        }
        $text = Book::translate(static function () use ($value, $format) {
            return SharpExcel\Workbook::formatValue((float) $value, (string) $format, [
                'decimalSeparator' => PHPExcel_Shared_String::getDecimalSeparator(),
                'thousandsSeparator' => PHPExcel_Shared_String::getThousandsSeparator(),
                'date1904' => PHPExcel_Shared_Date::getExcelCalendar() === PHPExcel_Shared_Date::CALENDAR_MAC_1904,
                'phpStyle' => true,
            ]);
        });

        return $callBack ? $callBack($text, $format) : $text;
    }
}
