<?php

use SharpExcel\Compat\Files;

class PHPExcel_Shared_File
{
    /** @var bool */
    private static $useUploadTempDirectory = false;

    public static function setUseUploadTempDirectory($useUploadTempDir = false)
    {
        self::$useUploadTempDirectory = (bool) $useUploadTempDir;
    }

    public static function getUseUploadTempDirectory()
    {
        return self::$useUploadTempDirectory;
    }

    public static function file_exists($pFilename)
    {
        return Files::exists((string) $pFilename);
    }

    public static function realpath($pFilename)
    {
        $pFilename = (string) $pFilename;

        return Files::isAllowed($pFilename) ? (realpath($pFilename) ?: $pFilename) : '';
    }

    public static function sys_get_temp_dir()
    {
        $upload = self::$useUploadTempDirectory ? (string) ini_get('upload_tmp_dir') : '';

        return $upload !== '' && is_dir($upload) ? (string) realpath($upload) : (string) realpath(sys_get_temp_dir());
    }
}
