<?php

class PHPExcel_Cell_Hyperlink
{
    /** @var PHPExcel_Worksheet|null if attached to a cell, changes are written to the sheet immediately */
    private $worksheet;

    /** @var string */
    private $coordinate = '';

    /** @var string */
    private $url;

    /** @var string */
    private $tooltip;

    public function __construct($pUrl = '', $pTooltip = '')
    {
        $this->url = (string) $pUrl;
        $this->tooltip = (string) $pTooltip;
    }

    /** @internal */
    public static function of(PHPExcel_Worksheet $worksheet, string $coordinate): self
    {
        $link = $worksheet->native()->getHyperlinks()[$coordinate] ?? ['url' => '', 'tooltip' => ''];
        $hyperlink = new self($link['url'], $link['tooltip']);
        $hyperlink->worksheet = $worksheet;
        $hyperlink->coordinate = $coordinate;

        return $hyperlink;
    }

    private function store(): self
    {
        if ($this->worksheet) {
            $this->worksheet->native()->setHyperlink($this->coordinate, $this->url, $this->tooltip);
        }

        return $this;
    }

    /** "https://...", "mailto:..." or, within the workbook, "sheet://'Sheet 2'!A1" */
    public function getUrl()
    {
        return $this->url;
    }

    public function setUrl($value = '')
    {
        $this->url = (string) $value;

        return $this->store();
    }

    public function getTooltip()
    {
        return $this->tooltip;
    }

    public function setTooltip($value = '')
    {
        $this->tooltip = (string) $value;

        return $this->store();
    }

    public function isInternal()
    {
        return strpos($this->url, 'sheet://') !== false;
    }

    public function getHashCode()
    {
        return md5($this->url . "\0" . $this->tooltip . __CLASS__);
    }
}
