<?php

class PHPExcel_Shared_CodePage
{
    private const NAMES = [
        0 => 'CP1252', 367 => 'ASCII', 932 => 'CP932', 936 => 'CP936', 949 => 'CP949', 950 => 'CP950', 1200 => 'UTF-16LE', 10000 => 'MAC', 10006 => 'MACGREEK', 10007 => 'MACCYRILLIC',
        10029 => 'MACCENTRALEUROPE', 10079 => 'MACICELAND', 10081 => 'MACTURKISH', 32768 => 'MAC', 32769 => 'CP1252', 65000 => 'UTF-7', 65001 => 'UTF-8',
    ];

    public static function NumberToName($codePage = 1252)
    {
        $codePage = (int) $codePage;
        if (isset(self::NAMES[$codePage])) {
            return self::NAMES[$codePage];
        }
        if ($codePage === 720) {
            throw new PHPExcel_Exception('Code page 720 not supported.');
        }
        if (($codePage >= 437 && $codePage <= 874) || ($codePage >= 1250 && $codePage <= 1258) || $codePage === 1361) {
            return 'CP' . $codePage;
        }
        throw new PHPExcel_Exception('Unknown codepage: ' . $codePage);
    }
}
