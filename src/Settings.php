<?php

use SharpExcel\Compat\Files;

/** Settings for the whole process. */
class PHPExcel_Settings
{
    const PCLZIP = 'PHPExcel_Shared_ZipArchive';
    const ZIPARCHIVE = 'ZipArchive';

    const CHART_RENDERER_JPGRAPH = 'jpgraph';

    const PDF_RENDERER_TCPDF = 'tcPDF';
    const PDF_RENDERER_DOMPDF = 'DomPDF';
    const PDF_RENDERER_MPDF = 'mPDF';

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

    /** The language in which formulas are written: with "tr", TOPLA, EĞER and semicolons. */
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

/** So that the cache settings of old code run without errors; none of them has any effect. */
class PHPExcel_CachedObjectStorageFactory
{
    const cache_in_memory = 'Memory';
    const cache_in_memory_gzip = 'MemoryGZip';
    const cache_in_memory_serialized = 'MemorySerialized';
    const cache_igbinary = 'Igbinary';
    const cache_to_discISAM = 'DiscISAM';
    const cache_to_apc = 'APC';
    const cache_to_memcache = 'Memcache';
    const cache_to_phpTemp = 'PHPTemp';
    const cache_to_wincache = 'Wincache';
    const cache_to_sqlite = 'SQLite';
    const cache_to_sqlite3 = 'SQLite3';

    /** @var string|null */
    private static $method;

    public static function getCacheStorageMethod()
    {
        return self::$method;
    }

    public static function getCacheStorageClass()
    {
        return self::$method === null ? null : 'PHPExcel_CachedObjectStorage_' . self::$method;
    }

    public static function getAllCacheStorageMethods()
    {
        return array_values((new ReflectionClass(self::class))->getConstants());
    }

    public static function getCacheStorageMethods()
    {
        return self::getAllCacheStorageMethods();
    }

    public static function initialize($method = self::cache_in_memory, $arguments = [])
    {
        if (!in_array($method, self::getAllCacheStorageMethods(), true)) {
            return false;
        }
        self::$method = $method;

        return true;
    }

    public static function getInstance(PHPExcel_Worksheet $parent)
    {
        return null;
    }

    public static function finalize()
    {
        self::$method = null;
    }
}

/** Composer loads the classes; a call to Register() in old code does no harm. */
class PHPExcel_Autoloader
{
    public static function register()
    {
        return true;
    }

    public static function load($pClassName)
    {
        return class_exists($pClassName);
    }
}

/** List of objects accessed by their hash. */
class PHPExcel_HashTable
{
    /** @var array<string, PHPExcel_IComparable> */
    private $items = [];

    public function __construct($pSource = null)
    {
        $this->addFromSource($pSource);
    }

    public function addFromSource($pSource = null)
    {
        foreach ((array) $pSource as $item) {
            $this->add($item);
        }
    }

    public function add(?PHPExcel_IComparable $pSource = null)
    {
        if ($pSource && !isset($this->items[$pSource->getHashCode()])) {
            $this->items[$pSource->getHashCode()] = $pSource;
        }
    }

    public function remove(?PHPExcel_IComparable $pSource = null)
    {
        if ($pSource) {
            unset($this->items[$pSource->getHashCode()]);
        }
    }

    public function clear()
    {
        $this->items = [];
    }

    public function count()
    {
        return count($this->items);
    }

    public function getIndexForHashCode($pHashCode = '')
    {
        $index = array_search($pHashCode, array_keys($this->items), true);

        return $index === false ? -1 : $index;
    }

    public function getByIndex($pIndex = 0)
    {
        return array_values($this->items)[$pIndex] ?? null;
    }

    public function getByHashCode($pHashCode = '')
    {
        return $this->items[$pHashCode] ?? null;
    }

    public function toArray()
    {
        return $this->items;
    }

    public function __clone()
    {
    }
}
