<?php

use SharpExcel\Compat\Files;

/** Settings for the whole process. */
class PHPExcel_Settings
{
    public const PCLZIP = 'PHPExcel_Shared_ZipArchive';
    public const ZIPARCHIVE = 'ZipArchive';

    public const CHART_RENDERER_JPGRAPH = 'jpgraph';

    public const PDF_RENDERER_TCPDF = 'tcPDF';
    public const PDF_RENDERER_DOMPDF = 'DomPDF';
    public const PDF_RENDERER_MPDF = 'mPDF';

    /** @var string */
    private static $zipClass = self::ZIPARCHIVE;

    /** @var string|null */
    private static $chartRendererName;

    /** @var string|null */
    private static $chartRendererPath;

    /** @var string|null */
    private static $pdfRendererName;

    /** @var string|null */
    private static $pdfRendererPath;

    /** @var int|null */
    private static $libXmlLoaderOptions;

    /**
     * A stream wrapper to accept besides local paths when reading and writing files: "s3", "vfs"...
     * All of them are off by default; do not allow phar and http where the path comes from the user.
     */
    public static function allowStreamWrapper(string $scheme): void
    {
        Files::allowWrapper($scheme);
    }

    /** The engine handles ZIP itself; this setting is only stored. */
    public static function setZipClass($zipClass)
    {
        if ($zipClass !== self::PCLZIP && $zipClass !== self::ZIPARCHIVE) {
            return false;
        }
        self::$zipClass = $zipClass;

        return true;
    }

    public static function getZipClass()
    {
        return self::$zipClass;
    }

    public static function getCacheStorageMethod()
    {
        return PHPExcel_CachedObjectStorageFactory::getCacheStorageMethod();
    }

    public static function getCacheStorageClass()
    {
        return PHPExcel_CachedObjectStorageFactory::getCacheStorageClass();
    }

    /** Cells already live outside PHP's memory, in the engine; the choice of cache changes nothing. */
    public static function setCacheStorageMethod($method = PHPExcel_CachedObjectStorageFactory::cache_in_memory, $arguments = [])
    {
        return PHPExcel_CachedObjectStorageFactory::initialize($method, $arguments);
    }

    /** The language of PHPExcel_Calculation::_translateFormulaToLocale(): with "de", SUMME, WENN and semicolons. */
    public static function setLocale($locale = 'en_us')
    {
        return PHPExcel_Calculation::getInstance()->setLocale($locale);
    }

    /** Rendering charts as pictures is not supported; the setting is only stored. */
    public static function setChartRenderer($libraryName, $libraryBaseDir)
    {
        return self::setChartRendererName($libraryName) && self::setChartRendererPath($libraryBaseDir);
    }

    public static function setChartRendererName($libraryName)
    {
        if ($libraryName !== self::CHART_RENDERER_JPGRAPH) {
            return false;
        }
        self::$chartRendererName = $libraryName;

        return true;
    }

    public static function setChartRendererPath($libraryBaseDir)
    {
        if (!is_dir($libraryBaseDir)) {
            return false;
        }
        self::$chartRendererPath = $libraryBaseDir;

        return true;
    }

    public static function getChartRendererName()
    {
        return self::$chartRendererName;
    }

    public static function getChartRendererPath()
    {
        return self::$chartRendererPath;
    }

    /** The library has to be installed with Composer; $libraryBaseDir is not used. */
    public static function setPdfRenderer($libraryName, $libraryBaseDir)
    {
        return self::setPdfRendererName($libraryName) && self::setPdfRendererPath($libraryBaseDir);
    }

    public static function setPdfRendererName($libraryName)
    {
        if (!in_array($libraryName, [self::PDF_RENDERER_TCPDF, self::PDF_RENDERER_DOMPDF, self::PDF_RENDERER_MPDF], true)) {
            return false;
        }
        self::$pdfRendererName = $libraryName;

        return true;
    }

    public static function setPdfRendererPath($libraryBaseDir)
    {
        self::$pdfRendererPath = $libraryBaseDir;

        return true;
    }

    public static function getPdfRendererName()
    {
        return self::$pdfRendererName;
    }

    public static function getPdfRendererPath()
    {
        return self::$pdfRendererPath;
    }

    /** The engine reads XML with a parser of its own; no setting can turn external entities on. */
    public static function setLibXmlLoaderOptions($options = null)
    {
        self::$libXmlLoaderOptions = $options;
    }

    public static function getLibXmlLoaderOptions()
    {
        return self::$libXmlLoaderOptions ?? (defined('LIBXML_NONET') ? LIBXML_NONET : 0);
    }
}
