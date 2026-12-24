<?php

/** Chart axis. Only the number format of the value axis is passed to the engine. */
class PHPExcel_Chart_Axis extends PHPExcel_Chart_Properties
{
    /** @var string|null */
    private $formatCode;

    /** @internal */
    public function customFormat(): ?string
    {
        return $this->formatCode;
    }

    public function setAxisNumberProperties($format_code)
    {
        $this->formatCode = (string) $format_code;
    }

    public function getAxisNumberFormat()
    {
        return $this->formatCode ?? self::FORMAT_CODE_GENERAL;
    }

    public function getAxisNumberSourceLinked()
    {
        return $this->formatCode === null ? '1' : '0';
    }

    public function setAxisOptionsProperties($axis_labels, $horizontal_crosses_value = null, $horizontal_crosses = null, $axis_orientation = null, $major_tmt = null, $minor_tmt = null, $minimum = null, $maximum = null, $major_unit = null, $minor_unit = null)
    {
        $this->store('options', [
            'axis_labels' => $axis_labels, 'horizontal_crosses_value' => $horizontal_crosses_value, 'horizontal_crosses' => $horizontal_crosses,
            'orientation' => $axis_orientation, 'major_tick_mark' => $major_tmt, 'minor_tick_mark' => $minor_tmt,
            'minimum' => $minimum, 'maximum' => $maximum, 'major_unit' => $major_unit, 'minor_unit' => $minor_unit,
        ]);
    }

    public function getAxisOptionsProperty($property)
    {
        return $this->stored('options', $property);
    }

    public function setAxisOrientation($orientation)
    {
        $this->store('options', ['orientation' => $orientation]);
    }

    public function setFillParameters($color, $alpha = 0, $type = self::EXCEL_COLOR_TYPE_ARGB)
    {
        $this->store('fill', ['value' => $color, 'alpha' => $alpha, 'type' => $type]);
    }

    public function getFillProperty($property)
    {
        return $this->stored('fill', $property);
    }

    public function setLineParameters($color, $alpha = 0, $type = self::EXCEL_COLOR_TYPE_ARGB)
    {
        $this->store('lineColor', ['value' => $color, 'alpha' => $alpha, 'type' => $type]);
    }

    public function getLineProperty($property)
    {
        return $this->stored('lineColor', $property);
    }

    public function getLineStyleArrowWidth($arrow)
    {
        return $this->stored('line', ['arrow', $arrow, 'size']);
    }

    public function getLineStyleArrowLength($arrow)
    {
        return $this->stored('line', ['arrow', $arrow, 'size']);
    }

    public function getGlowProperty($property)
    {
        return $this->stored('glow', $property);
    }

    public function setSoftEdges($size)
    {
        $this->store('softEdges', ['size' => $size]);
    }
}
