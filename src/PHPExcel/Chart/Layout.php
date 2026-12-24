<?php

/** Position of the plot area, and data labels. Only showVal and showPercent are passed to the engine. */
class PHPExcel_Chart_Layout
{
    /** @var array */
    private $values;

    public function __construct($layout = [])
    {
        $this->values = array_intersect_key($layout, array_flip([
            'layoutTarget', 'xMode', 'yMode', 'x', 'y', 'w', 'h', 'showLegendKey', 'showVal', 'showCatName', 'showSerName', 'showPercent', 'showBubbleSize', 'showLeaderLines',
        ]));
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function getLayoutTarget()
    {
        return $this->values['layoutTarget'] ?? null;
    }

    public function setLayoutTarget($value)
    {
        return $this->set('layoutTarget', $value);
    }

    public function getXMode()
    {
        return $this->values['xMode'] ?? null;
    }

    public function setXMode($value)
    {
        return $this->set('xMode', $value);
    }

    public function getYMode()
    {
        return $this->values['yMode'] ?? null;
    }

    public function setYMode($value)
    {
        return $this->set('yMode', $value);
    }

    public function getXPosition()
    {
        return $this->values['x'] ?? null;
    }

    public function setXPosition($value)
    {
        return $this->set('x', $value);
    }

    public function getYPosition()
    {
        return $this->values['y'] ?? null;
    }

    public function setYPosition($value)
    {
        return $this->set('y', $value);
    }

    public function getWidth()
    {
        return $this->values['w'] ?? null;
    }

    public function setWidth($value)
    {
        return $this->set('w', $value);
    }

    public function getHeight()
    {
        return $this->values['h'] ?? null;
    }

    public function setHeight($value)
    {
        return $this->set('h', $value);
    }

    public function getShowLegendKey()
    {
        return $this->values['showLegendKey'] ?? null;
    }

    public function setShowLegendKey($value)
    {
        return $this->set('showLegendKey', $value);
    }

    public function getShowVal()
    {
        return $this->values['showVal'] ?? null;
    }

    public function setShowVal($value)
    {
        return $this->set('showVal', $value);
    }

    public function getShowCatName()
    {
        return $this->values['showCatName'] ?? null;
    }

    public function setShowCatName($value)
    {
        return $this->set('showCatName', $value);
    }

    public function getShowSerName()
    {
        return $this->values['showSerName'] ?? null;
    }

    public function setShowSerName($value)
    {
        return $this->set('showSerName', $value);
    }

    public function getShowPercent()
    {
        return $this->values['showPercent'] ?? null;
    }

    public function setShowPercent($value)
    {
        return $this->set('showPercent', $value);
    }

    public function getShowBubbleSize()
    {
        return $this->values['showBubbleSize'] ?? null;
    }

    public function setShowBubbleSize($value)
    {
        return $this->set('showBubbleSize', $value);
    }

    public function getShowLeaderLines()
    {
        return $this->values['showLeaderLines'] ?? null;
    }

    public function setShowLeaderLines($value)
    {
        return $this->set('showLeaderLines', $value);
    }
}
