<?php

/** Gridlines; their decorations are only stored. */
class PHPExcel_Chart_GridLines extends PHPExcel_Chart_Properties
{
    public function getObjectState()
    {
        return $this->decoration !== [];
    }

    public function setLineColorProperties($value, $alpha = 0, $type = self::EXCEL_COLOR_TYPE_STANDARD)
    {
        $this->store('lineColor', ['value' => $value, 'alpha' => $alpha, 'type' => $type]);
    }

    public function getLineColorProperty($parameter)
    {
        return $this->stored('lineColor', $parameter);
    }

    public function getGlowColor($property)
    {
        return $this->stored('glow', ['color', $property]);
    }

    public function getGlowSize()
    {
        return $this->stored('glow', 'size');
    }

    public function getLineStyleArrowParameters($arrow_selector, $property_selector)
    {
        return $this->stored('line', ['arrow', $arrow_selector, $property_selector]);
    }

    public function setSoftEdgesSize($size)
    {
        $this->store('softEdges', ['size' => $size]);
    }
}
