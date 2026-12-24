<?php

use SharpExcel\Compat\Book;

/** Font metrics; the engine estimates the width of text. */
class PHPExcel_Shared_Font
{
    public const AUTOSIZE_METHOD_APPROX = 'approx';
    public const AUTOSIZE_METHOD_EXACT = 'exact';

    public const CHARSET_ANSI_LATIN = 0x00;
    public const CHARSET_SYSTEM_DEFAULT = 0x01;
    public const CHARSET_SYMBOL = 0x02;
    public const CHARSET_ANSI_TURKISH = 0xA2;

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
