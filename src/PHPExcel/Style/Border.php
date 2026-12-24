<?php

class PHPExcel_Style_Border extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const BORDER_NONE = 'none';
    const BORDER_DASHDOT = 'dashDot';
    const BORDER_DASHDOTDOT = 'dashDotDot';
    const BORDER_DASHED = 'dashed';
    const BORDER_DOTTED = 'dotted';
    const BORDER_DOUBLE = 'double';
    const BORDER_HAIR = 'hair';
    const BORDER_MEDIUM = 'medium';
    const BORDER_MEDIUMDASHDOT = 'mediumDashDot';
    const BORDER_MEDIUMDASHDOTDOT = 'mediumDashDotDot';
    const BORDER_MEDIUMDASHED = 'mediumDashed';
    const BORDER_SLANTDASHDOT = 'slantDashDot';
    const BORDER_THICK = 'thick';
    const BORDER_THIN = 'thin';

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
