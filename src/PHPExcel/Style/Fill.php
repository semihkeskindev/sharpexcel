<?php

class PHPExcel_Style_Fill extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const FILL_NONE = 'none';
    const FILL_SOLID = 'solid';
    const FILL_GRADIENT_LINEAR = 'linear';
    const FILL_GRADIENT_PATH = 'path';
    const FILL_PATTERN_DARKDOWN = 'darkDown';
    const FILL_PATTERN_DARKGRAY = 'darkGray';
    const FILL_PATTERN_DARKGRID = 'darkGrid';
    const FILL_PATTERN_DARKHORIZONTAL = 'darkHorizontal';
    const FILL_PATTERN_DARKTRELLIS = 'darkTrellis';
    const FILL_PATTERN_DARKUP = 'darkUp';
    const FILL_PATTERN_DARKVERTICAL = 'darkVertical';
    const FILL_PATTERN_GRAY0625 = 'gray0625';
    const FILL_PATTERN_GRAY125 = 'gray125';
    const FILL_PATTERN_LIGHTDOWN = 'lightDown';
    const FILL_PATTERN_LIGHTGRAY = 'lightGray';
    const FILL_PATTERN_LIGHTGRID = 'lightGrid';
    const FILL_PATTERN_LIGHTHORIZONTAL = 'lightHorizontal';
    const FILL_PATTERN_LIGHTTRELLIS = 'lightTrellis';
    const FILL_PATTERN_LIGHTUP = 'lightUp';
    const FILL_PATTERN_LIGHTVERTICAL = 'lightVertical';
    const FILL_PATTERN_MEDIUMGRAY = 'mediumGray';

    protected const BRANCH = ['fill'];

    public function getFillType()
    {
        return $this->get('type');
    }

    public function setFillType($pValue = self::FILL_NONE)
    {
        return $this->set('type', $pValue === '' || $pValue === null ? self::FILL_NONE : $pValue);
    }

    public function getRotation()
    {
        return $this->get('rotation');
    }

    public function setRotation($pValue = 0)
    {
        return $this->set('rotation', (float) $pValue);
    }

    public function getStartColor()
    {
        return $this->part(PHPExcel_Style_Color::class, array_merge($this->path, ['startcolor']));
    }

    public function setStartColor(?PHPExcel_Style_Color $pValue = null)
    {
        return $this->set('startcolor', ['argb' => $pValue ? $pValue->getARGB() : PHPExcel_Style_Color::COLOR_WHITE]);
    }

    public function getEndColor()
    {
        return $this->part(PHPExcel_Style_Color::class, array_merge($this->path, ['endcolor']));
    }

    public function setEndColor(?PHPExcel_Style_Color $pValue = null)
    {
        return $this->set('endcolor', ['argb' => $pValue ? $pValue->getARGB() : PHPExcel_Style_Color::COLOR_BLACK]);
    }
}
