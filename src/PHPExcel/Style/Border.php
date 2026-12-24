<?php

class PHPExcel_Style_Border extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const BORDER_NONE = 'none';
    public const BORDER_DASHDOT = 'dashDot';
    public const BORDER_DASHDOTDOT = 'dashDotDot';
    public const BORDER_DASHED = 'dashed';
    public const BORDER_DOTTED = 'dotted';
    public const BORDER_DOUBLE = 'double';
    public const BORDER_HAIR = 'hair';
    public const BORDER_MEDIUM = 'medium';
    public const BORDER_MEDIUMDASHDOT = 'mediumDashDot';
    public const BORDER_MEDIUMDASHDOTDOT = 'mediumDashDotDot';
    public const BORDER_MEDIUMDASHED = 'mediumDashed';
    public const BORDER_SLANTDASHDOT = 'slantDashDot';
    public const BORDER_THICK = 'thick';
    public const BORDER_THIN = 'thin';

    protected const BRANCH = ['borders', 'left'];

    /** Collective borders can only be written; reading them gives the left edge. */
    public function export(): array
    {
        $values = parent::export();

        return $values || $this->path[0] !== 'borders' ? $values : ($this->store->read()['borders']['left'] ?? []);
    }

    public function getBorderStyle()
    {
        return $this->get('style');
    }

    /** @param string|bool $pValue true: a line of medium thickness */
    public function setBorderStyle($pValue = self::BORDER_NONE)
    {
        if (is_bool($pValue)) {
            $pValue = $pValue ? self::BORDER_MEDIUM : self::BORDER_NONE;
        }

        return $this->set('style', $pValue == '' ? self::BORDER_NONE : $pValue);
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
