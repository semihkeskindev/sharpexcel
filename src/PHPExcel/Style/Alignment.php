<?php

class PHPExcel_Style_Alignment extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const HORIZONTAL_GENERAL = 'general';
    public const HORIZONTAL_LEFT = 'left';
    public const HORIZONTAL_RIGHT = 'right';
    public const HORIZONTAL_CENTER = 'center';
    public const HORIZONTAL_CENTER_CONTINUOUS = 'centerContinuous';
    public const HORIZONTAL_JUSTIFY = 'justify';
    public const HORIZONTAL_FILL = 'fill';
    public const HORIZONTAL_DISTRIBUTED = 'distributed';

    public const VERTICAL_BOTTOM = 'bottom';
    public const VERTICAL_TOP = 'top';
    public const VERTICAL_CENTER = 'center';
    public const VERTICAL_JUSTIFY = 'justify';
    public const VERTICAL_DISTRIBUTED = 'distributed';

    public const READORDER_CONTEXT = 0;
    public const READORDER_LTR = 1;
    public const READORDER_RTL = 2;

    protected const BRANCH = ['alignment'];

    public function getHorizontal()
    {
        return $this->get('horizontal');
    }

    public function setHorizontal($pValue = self::HORIZONTAL_GENERAL)
    {
        return $this->set('horizontal', $pValue == '' ? self::HORIZONTAL_GENERAL : $pValue);
    }

    public function getVertical()
    {
        return $this->get('vertical');
    }

    public function setVertical($pValue = self::VERTICAL_BOTTOM)
    {
        return $this->set('vertical', $pValue == '' ? self::VERTICAL_BOTTOM : $pValue);
    }

    public function getTextRotation()
    {
        return $this->get('rotation');
    }

    /** From -90 to 90 degrees; 255 or -165 stacks the letters vertically. */
    public function setTextRotation($pValue = 0)
    {
        $rotation = $pValue == 255 ? -165 : (int) $pValue;
        if (abs($rotation) > 90 && $rotation !== -165) {
            throw new PHPExcel_Exception('Text rotation should be a value between -90 and 90.');
        }

        return $this->set('rotation', $rotation);
    }

    public function getWrapText()
    {
        return $this->get('wrap');
    }

    public function setWrapText($pValue = false)
    {
        return $this->set('wrap', (bool) $pValue);
    }

    public function getShrinkToFit()
    {
        return $this->get('shrinkToFit');
    }

    public function setShrinkToFit($pValue = false)
    {
        return $this->set('shrinkToFit', (bool) $pValue);
    }

    public function getIndent()
    {
        return $this->get('indent');
    }

    public function setIndent($pValue = 0)
    {
        return $this->set('indent', (int) $pValue);
    }

    public function getReadorder()
    {
        return $this->get('readorder');
    }

    public function setReadorder($pValue = 0)
    {
        return $this->set('readorder', $pValue < 0 || $pValue > 2 ? 0 : (int) $pValue);
    }
}
