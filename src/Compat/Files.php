<?php

namespace SharpExcel\Compat;

/**
 * Dosya okuma ve yazma. Yalnızca yerel yollar kabul edilir: phar:// (PHP 7'de nesne enjeksiyonu),
 * http:// (sunucu içi ağa istek) ve php://filter gibi sarmalayıcılar, yolun kullanıcıdan gelmesi
 * durumunda açık oluşturur. Gerekenlere PHPExcel_Settings::allowStreamWrapper() ile izin verilir.
 *
 * @internal
 */
final class Files
{
    /** Yalnızca bellek ve standart akışlar: php://filter ve php://fd dışarıda. */
    private const STREAMS = '~^php://(?:stdin|stdout|stderr|input|output|memory|temp(?:/maxmemory:\d+)?)$~i';

    /** @var array<string, true> */
    private static $wrappers = ['file' => true];

    public static function allowWrapper(string $scheme): void
    {
        self::$wrappers[strtolower($scheme)] = true;
    }

    public static function isAllowed(string $path): bool
    {
        if (strpos($path, "\0") !== false) {
            return false;
        }
        // Tek harfli şema Windows sürücüsüdür (C:\...); data: iki eğik çizgi olmadan da çalışır.
        if (!preg_match('~^([a-z0-9+.\-]{2,}):(?://|(?<=data:))~i', $path, $m)) {
            return true;
        }

        return isset(self::$wrappers[strtolower($m[1])]) || preg_match(self::STREAMS, $path) === 1;
    }

    public static function exists(string $path): bool
    {
        return self::isAllowed($path) && ($path === 'php://stdin' || $path === 'php://input' || @is_file($path));  // open_basedir dışında uyarı verir
    }

    public static function read(string $path): string
    {
        if (!self::isAllowed($path)) {
            throw new \PHPExcel_Reader_Exception('Stream wrapper is not allowed for reading: ' . self::shown($path));
        }
        if (!self::exists($path)) {
            throw new \PHPExcel_Reader_Exception('Could not open ' . self::shown($path) . ' for reading! File does not exist.');
        }
        $bytes = @file_get_contents($path);
        if ($bytes === false) {
            throw new \PHPExcel_Reader_Exception('Could not open ' . self::shown($path) . ' for reading.');
        }

        return $bytes;
    }

    public static function write(string $path, string $bytes): void
    {
        if ($path === '' || !self::isAllowed($path)) {
            throw new \PHPExcel_Writer_Exception('Could not open ' . self::shown($path) . ' for writing.');
        }
        if (@file_put_contents($path, $bytes) !== strlen($bytes)) {
            throw new \PHPExcel_Writer_Exception('Could not write ' . self::shown($path) . '.');
        }
    }

    /** İletide yol: denetim karakterleri olmadan ve kısaltılmış. */
    private static function shown(string $path): string
    {
        return (string) preg_replace('/[\x00-\x1F\x7F]/', '?', strlen($path) > 200 ? substr($path, 0, 200) . '...' : $path);
    }
}
