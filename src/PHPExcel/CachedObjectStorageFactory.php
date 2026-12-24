<?php

/** So that the cache settings of old code run without errors; none of them has any effect. */
class PHPExcel_CachedObjectStorageFactory
{
    public const cache_in_memory = 'Memory';
    public const cache_in_memory_gzip = 'MemoryGZip';
    public const cache_in_memory_serialized = 'MemorySerialized';
    public const cache_igbinary = 'Igbinary';
    public const cache_to_discISAM = 'DiscISAM';
    public const cache_to_apc = 'APC';
    public const cache_to_memcache = 'Memcache';
    public const cache_to_phpTemp = 'PHPTemp';
    public const cache_to_wincache = 'Wincache';
    public const cache_to_sqlite = 'SQLite';
    public const cache_to_sqlite3 = 'SQLite3';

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
