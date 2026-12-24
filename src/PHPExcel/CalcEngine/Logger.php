<?php

/** No calculation log is kept; the settings are only stored. */
class PHPExcel_CalcEngine_Logger
{
    /** @var bool */
    private $write = false;

    /** @var bool */
    private $echo = false;

    public function setWriteDebugLog($pValue = false)
    {
        $this->write = (bool) $pValue;
    }

    public function getWriteDebugLog()
    {
        return $this->write;
    }

    public function setEchoDebugLog($pValue = false)
    {
        $this->echo = (bool) $pValue;
    }

    public function getEchoDebugLog()
    {
        return $this->echo;
    }

    public function writeDebugLog()
    {
    }

    public function clearLog()
    {
    }

    public function getLog()
    {
        return [];
    }
}
