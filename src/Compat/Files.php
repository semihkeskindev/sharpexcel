<?php

namespace SharpExcel\Compat;

/**
 * Reading and writing files. Only local paths are accepted: wrappers such as phar:// (object injection in PHP
 * 7), http:// (requests into the server's network) and php://filter open a hole when the path comes from the
 * user. The ones you need are allowed with PHPExcel_Settings::allowStreamWrapper().
 *
 * @internal
 */
final class Files
{
    /** Only memory and the standard streams: php://filter and php://fd are left out. */
    private const STREAMS = '~^php://(?:stdin|stdout|stderr|input|output|memory|temp(?:/maxmemory:\d+)?)$~i';

    /** A one-letter scheme is a Windows drive (C:\...); data: works without two slashes as well. */
    private const SCHEME = '~^([a-z0-9+.\-]{2,}):(?://|(?<=data:))~i';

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
        if (!preg_match(self::SCHEME, $path, $m)) {
            return true;
        }

        return isset(self::$wrappers[strtolower($m[1])]) || preg_match(self::STREAMS, $path) === 1;
    }

    public static function exists(string $path): bool
    {
        if (!self::isAllowed($path)) {
            return false;
        }
        if (@is_file($path) || in_array($path, ['php://stdin', 'php://input'], true)) {  // warns when outside open_basedir
            return true;
        }
        // Most wrappers (http://, compress.zlib://...) cannot answer is_file().
        $stream = self::isWrapped($path) ? @fopen($path, 'rb') : false;

        return $stream !== false && fclose($stream);
    }

    /** Not a file on this computer. Devices and pipes count as local files: is_file() refuses them. */
    private static function isWrapped(string $path): bool
    {
        return preg_match(self::SCHEME, $path) === 1 && strncasecmp($path, 'file:', 5) !== 0;
    }

    public static function read(string $path): string
    {
        if (!self::isAllowed($path)) {
            throw new \PHPExcel_Reader_Exception('Stream wrapper is not allowed for reading: ' . self::shown($path));
        }
        if (!self::isWrapped($path) && !self::exists($path)) {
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

    /** The path as shown in messages: shortened and without control characters. */
    private static function shown(string $path): string
    {
        return (string) preg_replace('/[\x00-\x1F\x7F]/', '?', strlen($path) > 200 ? substr($path, 0, 200) . '...' : $path);
    }
}
