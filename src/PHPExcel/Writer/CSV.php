<?php

class PHPExcel_Writer_CSV extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Csv';

    /** @var string */
    private $delimiter = ',';

    /** @var string */
    private $enclosure = '"';

    /** @var string */
    private $lineEnding = PHP_EOL;

    /** @var int */
    private $sheetIndex = 0;

    /** @var bool */
    private $useBOM = false;

    /** @var bool */
    private $includeSeparatorLine = false;

    /** @var bool */
    private $excelCompatibility = false;

    /** @var bool */
    private $escapeFormulas = false;

    protected function options(): array
    {
        if ($this->excelCompatibility) {
            $this->setUseBOM(true)->setIncludeSeparatorLine(true)->setEnclosure('"')->setDelimiter(';')->setLineEnding("\r\n");
        }

        return parent::options() + [
            'sheet' => $this->sheetIndex, 'delimiter' => $this->delimiter, 'enclosure' => $this->enclosure, 'encloseAll' => true,
            'lineEnding' => $this->lineEnding, 'bom' => $this->useBOM, 'separatorLine' => $this->includeSeparatorLine,
            'decimalSeparator' => PHPExcel_Shared_String::getDecimalSeparator(), 'escapeFormulas' => $this->escapeFormulas,
        ];
    }

    public function getDelimiter()
    {
        return $this->delimiter;
    }

    public function setDelimiter($pValue = ',')
    {
        $this->delimiter = $pValue;

        return $this;
    }

    public function getEnclosure()
    {
        return $this->enclosure;
    }

    public function setEnclosure($pValue = '"')
    {
        $this->enclosure = $pValue == '' ? '' : $pValue;

        return $this;
    }

    public function getLineEnding()
    {
        return $this->lineEnding;
    }

    public function setLineEnding($pValue = PHP_EOL)
    {
        $this->lineEnding = $pValue;

        return $this;
    }

    public function getUseBOM()
    {
        return $this->useBOM;
    }

    /** So that Excel shows non-ASCII characters correctly. */
    public function setUseBOM($pValue = false)
    {
        $this->useBOM = (bool) $pValue;

        return $this;
    }

    public function getIncludeSeparatorLine()
    {
        return $this->includeSeparatorLine;
    }

    public function setIncludeSeparatorLine($pValue = false)
    {
        $this->includeSeparatorLine = (bool) $pValue;

        return $this;
    }

    public function getExcelCompatibility()
    {
        return $this->excelCompatibility;
    }

    /** Writes with a BOM, a "sep=;" line, semicolons and CRLF. */
    public function setExcelCompatibility($pValue = false)
    {
        $this->excelCompatibility = (bool) $pValue;

        return $this;
    }

    public function getSheetIndex()
    {
        return $this->sheetIndex;
    }

    public function setSheetIndex($pValue = 0)
    {
        $this->sheetIndex = (int) $pValue;

        return $this;
    }

    /**
     * Against formula injection: puts an apostrophe before text starting with = + - @.
     * Turn it on when writing data that comes from users to a CSV that will be opened in Excel.
     */
    public function setEscapeFormulas(bool $on = true): self
    {
        $this->escapeFormulas = $on;

        return $this;
    }
}
