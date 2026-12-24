<?php

class PHPExcel_Style_Font extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const UNDERLINE_NONE = 'none';
    public const UNDERLINE_DOUBLE = 'double';
    public const UNDERLINE_DOUBLEACCOUNTING = 'doubleAccounting';
    public const UNDERLINE_SINGLE = 'single';
    public const UNDERLINE_SINGLEACCOUNTING = 'singleAccounting';

    protected const BRANCH = ['font'];

    public function getName()
    {
        return $this->get('name');
    }

    public function setName($pValue = 'Calibri')
    {
        return $this->set('name', $pValue == '' ? 'Calibri' : (string) $pValue);
    }

    public function getSize()
    {
        return $this->get('size');
    }

    public function setSize($pValue = 10)
    {
        return $this->set('size', $pValue == '' ? 10 : (float) $pValue);
    }

    public function getBold()
    {
        return $this->get('bold');
    }

    public function setBold($pValue = false)
    {
        return $this->set('bold', (bool) $pValue);
    }

    public function getItalic()
    {
        return $this->get('italic');
    }

    public function setItalic($pValue = false)
    {
        return $this->set('italic', (bool) $pValue);
    }

    public function getSuperScript()
    {
        return $this->get('superScript');
    }

    public function setSuperScript($pValue = false)
    {
        return $this->change(['superScript' => (bool) $pValue] + ($pValue ? ['subScript' => false] : []));
    }

    public function getSubScript()
    {
        return $this->get('subScript');
    }

    public function setSubScript($pValue = false)
    {
        return $this->change(['subScript' => (bool) $pValue] + ($pValue ? ['superScript' => false] : []));
    }

    public function getUnderline()
    {
        return $this->get('underline');
    }

    /** @param string|bool $pValue true: single underline */
    public function setUnderline($pValue = self::UNDERLINE_NONE)
    {
        if (!is_string($pValue)) {
            $pValue = $pValue ? self::UNDERLINE_SINGLE : self::UNDERLINE_NONE;
        }

        return $this->set('underline', $pValue === '' ? self::UNDERLINE_NONE : $pValue);
    }

    public function getStrikethrough()
    {
        return $this->get('strike');
    }

    public function setStrikethrough($pValue = false)
    {
        return $this->set('strike', (bool) $pValue);
    }

    public function getColor()
    {
        return $this->part(PHPExcel_Style_Color::class, array_merge($this->path, ['color']));
    }

    public function setColor(?PHPExcel_Style_Color $pValue = null)
    {
        return $this->set('color', ['argb' => $pValue ? $pValue->getARGB() : PHPExcel_Style_Color::COLOR_BLACK]);
    }
}
