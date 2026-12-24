<?php

class PHPExcel_Worksheet_Drawing_Shadow implements PHPExcel_IComparable
{
    public const SHADOW_BOTTOM = 'b';
    public const SHADOW_BOTTOM_LEFT = 'bl';
    public const SHADOW_BOTTOM_RIGHT = 'br';
    public const SHADOW_CENTER = 'ctr';
    public const SHADOW_LEFT = 'l';
    public const SHADOW_TOP = 't';
    public const SHADOW_TOP_LEFT = 'tl';
    public const SHADOW_TOP_RIGHT = 'tr';

    /** @var array */
    private $values = ['visible' => false, 'blurRadius' => 6, 'distance' => 2, 'direction' => 0, 'alignment' => self::SHADOW_BOTTOM_RIGHT, 'alpha' => 50];

    /** @var PHPExcel_Style_Color */
    private $color;

    public function __construct()
    {
        $this->color = new PHPExcel_Style_Color();
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function getVisible()
    {
        return $this->values['visible'];
    }

    public function setVisible($pValue = false)
    {
        return $this->set('visible', (bool) $pValue);
    }

    public function getBlurRadius()
    {
        return $this->values['blurRadius'];
    }

    public function setBlurRadius($pValue = 6)
    {
        return $this->set('blurRadius', $pValue);
    }

    public function getDistance()
    {
        return $this->values['distance'];
    }

    public function setDistance($pValue = 2)
    {
        return $this->set('distance', $pValue);
    }

    public function getDirection()
    {
        return $this->values['direction'];
    }

    public function setDirection($pValue = 0)
    {
        return $this->set('direction', $pValue);
    }

    public function getAlignment()
    {
        return $this->values['alignment'];
    }

    public function setAlignment($pValue = 0)
    {
        return $this->set('alignment', $pValue);
    }

    public function getColor()
    {
        return $this->color;
    }

    public function setColor(?PHPExcel_Style_Color $pValue = null)
    {
        $this->color = $pValue ?? new PHPExcel_Style_Color();

        return $this;
    }

    public function getAlpha()
    {
        return $this->values['alpha'];
    }

    public function setAlpha($pValue = 0)
    {
        return $this->set('alpha', $pValue);
    }

    public function getHashCode()
    {
        return md5(serialize($this->values) . $this->color->getHashCode() . __CLASS__);
    }

    public function __clone()
    {
        $this->color = clone $this->color;
    }
}
