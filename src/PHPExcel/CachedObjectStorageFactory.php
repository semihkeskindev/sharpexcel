<?php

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
