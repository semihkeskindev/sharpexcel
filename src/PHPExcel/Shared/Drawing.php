<?php

use SharpExcel\Compat\Files;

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
