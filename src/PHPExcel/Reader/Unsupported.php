<?php

/** Old formats without a newer version: the class names exist but the files are not opened. */
abstract class PHPExcel_Reader_Unsupported extends PHPExcel_Reader_Abstract
{
    public function canRead($pFilename)
    {
        return false;
    }

    public function loadString(string $data): PHPExcel
    {
        throw new PHPExcel_Reader_Exception(substr(strrchr(static::class, '_'), 1) . ' files are not supported; save the file as .xlsx or .ods first.');
    }

    public function listWorksheetNames($pFilename)
    {
        return $this->loadString('');
    }
}
