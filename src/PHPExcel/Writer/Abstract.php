<?php

use SharpExcel\Compat\Files;

/** Settings shared by the writers. */
abstract class PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    use \SharpExcel\Compat\NotSerializable;

    /** Name of the format in the engine */
    protected const FORMAT = '';

    /** @var PHPExcel */
    protected $phpExcel;

    /** @var bool|null null: never set, charts are written */
    protected $includeCharts;

    /** @var bool */
    protected $preCalculateFormulas = true;

    /** @var bool */
    protected $useDiskCaching = false;

    /** @var string */
    protected $diskCachingDirectory = './';

    public function __construct(?PHPExcel $pPHPExcel = null)
    {
        $this->phpExcel = $pPHPExcel;
    }

    public function getIncludeCharts()
    {
        return (bool) $this->includeCharts;
    }

    /** Charts are written by default; they are left out only if false is given explicitly. */
    public function setIncludeCharts($pValue = false)
    {
        $this->includeCharts = (bool) $pValue;

        return $this;
    }

    public function getPreCalculateFormulas()
    {
        return $this->preCalculateFormulas;
    }

    /** false: formula results are not written to the file, Excel calculates them on opening. */
    public function setPreCalculateFormulas($pValue = true)
    {
        $this->preCalculateFormulas = (bool) $pValue;

        return $this;
    }

    public function getUseDiskCaching()
    {
        return $this->useDiskCaching;
    }

    /** The file is prepared in memory; this setting is only stored. */
    public function setUseDiskCaching($pValue = false, $pDirectory = null)
    {
        $this->useDiskCaching = (bool) $pValue;
        if ($pDirectory !== null) {
            if (!is_dir($pDirectory)) {
                throw new PHPExcel_Writer_Exception("Directory does not exist: $pDirectory");
            }
            $this->diskCachingDirectory = $pDirectory;
        }

        return $this;
    }

    public function getDiskCachingDirectory()
    {
        return $this->diskCachingDirectory;
    }

    public function getPHPExcel()
    {
        if (!$this->phpExcel) {
            throw new PHPExcel_Writer_Exception('No PHPExcel assigned.');
        }

        return $this->phpExcel;
    }

    public function setPHPExcel(?PHPExcel $pPHPExcel = null)
    {
        $this->phpExcel = $pPHPExcel;

        return $this;
    }

    /** Write options for the engine. */
    protected function options(): array
    {
        return ['calculate' => $this->preCalculateFormulas];
    }

    /** The content of the file: to put it directly into a database, an e-mail or an HTTP response. */
    public function toString(): string
    {
        $excel = $this->getPHPExcel();
        if ($this->includeCharts === false) {
            $excel = $this->withoutCharts($excel);
        }

        return $excel->toString(static::FORMAT, $this->options());
    }

    private function withoutCharts(PHPExcel $excel): PHPExcel
    {
        foreach ($excel->getAllSheets() as $sheet) {
            if ($sheet->getChartCount() > 0) {
                $copy = $excel->copy();
                foreach ($copy->getAllSheets() as $copied) {
                    $copied->getChartCollection()->exchangeArray([]);
                }

                return $copy;
            }
        }

        return $excel;
    }

    /** @param string $pFilename a file path or "php://output" */
    public function save($pFilename = null)
    {
        Files::write((string) $pFilename, $this->toString());
    }
}
