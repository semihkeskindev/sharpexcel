<?php

class PHPExcel_Style_Fill extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const FILL_NONE = 'none';
    public const FILL_SOLID = 'solid';
    public const FILL_GRADIENT_LINEAR = 'linear';
    public const FILL_GRADIENT_PATH = 'path';
    public const FILL_PATTERN_DARKDOWN = 'darkDown';
    public const FILL_PATTERN_DARKGRAY = 'darkGray';
    public const FILL_PATTERN_DARKGRID = 'darkGrid';
    public const FILL_PATTERN_DARKHORIZONTAL = 'darkHorizontal';
    public const FILL_PATTERN_DARKTRELLIS = 'darkTrellis';
    public const FILL_PATTERN_DARKUP = 'darkUp';
    public const FILL_PATTERN_DARKVERTICAL = 'darkVertical';
    public const FILL_PATTERN_GRAY0625 = 'gray0625';
    public const FILL_PATTERN_GRAY125 = 'gray125';
    public const FILL_PATTERN_LIGHTDOWN = 'lightDown';
    public const FILL_PATTERN_LIGHTGRAY = 'lightGray';
    public const FILL_PATTERN_LIGHTGRID = 'lightGrid';
    public const FILL_PATTERN_LIGHTHORIZONTAL = 'lightHorizontal';
    public const FILL_PATTERN_LIGHTTRELLIS = 'lightTrellis';
    public const FILL_PATTERN_LIGHTUP = 'lightUp';
    public const FILL_PATTERN_LIGHTVERTICAL = 'lightVertical';
    public const FILL_PATTERN_MEDIUMGRAY = 'mediumGray';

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
