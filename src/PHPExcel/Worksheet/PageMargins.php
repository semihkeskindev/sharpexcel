<?php

use SharpExcel\Compat\Values;

/** Margins (inches). */
class PHPExcel_Worksheet_PageMargins
{
    use Values;

    /** @var array */
    private $values = ['left' => 0.7, 'right' => 0.7, 'top' => 0.75, 'bottom' => 0.75, 'header' => 0.3, 'footer' => 0.3];

    public function __construct()
    {
    }

    public function getLeft()
    {
        return $this->values['left'];
    }

    public function setLeft($pValue)
    {
        return $this->set('left', (float) $pValue);
    }

    public function getRight()
    {
        return $this->values['right'];
    }

    public function setRight($pValue)
    {
        return $this->set('right', (float) $pValue);
    }

    public function getTop()
    {
        return $this->values['top'];
    }

    public function setTop($pValue)
    {
        return $this->set('top', (float) $pValue);
    }

    public function getBottom()
    {
        return $this->values['bottom'];
    }

    public function setBottom($pValue)
    {
        return $this->set('bottom', (float) $pValue);
    }

    public function getHeader()
    {
        return $this->values['header'];
    }

    public function setHeader($pValue)
    {
        return $this->set('header', (float) $pValue);
    }

    public function getFooter()
    {
        return $this->values['footer'];
    }

    public function setFooter($pValue)
    {
        return $this->set('footer', (float) $pValue);
    }
}
