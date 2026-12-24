<?php

class PHPExcel_Style_Borders extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const DIAGONAL_NONE = 0;
    public const DIAGONAL_UP = 1;
    public const DIAGONAL_DOWN = 2;
    public const DIAGONAL_BOTH = 3;

    protected const BRANCH = ['borders'];

    private function border(string $side): PHPExcel_Style_Border
    {
        return $this->part(PHPExcel_Style_Border::class, array_merge($this->path, [$side]));
    }

    public function getLeft()
    {
        return $this->border('left');
    }

    public function getRight()
    {
        return $this->border('right');
    }

    public function getTop()
    {
        return $this->border('top');
    }

    public function getBottom()
    {
        return $this->border('bottom');
    }

    public function getDiagonal()
    {
        return $this->border('diagonal');
    }

    /** All four edges of every cell in the range. */
    public function getAllBorders()
    {
        return $this->border('allborders');
    }

    /** The outline of the range. */
    public function getOutline()
    {
        return $this->border('outline');
    }

    /** The lines inside the range. */
    public function getInside()
    {
        return $this->border('inside');
    }

    public function getVertical()
    {
        return $this->border('vertical');
    }

    public function getHorizontal()
    {
        return $this->border('horizontal');
    }

    public function getDiagonalDirection()
    {
        return $this->get('diagonaldirection');
    }

    public function setDiagonalDirection($pValue = self::DIAGONAL_NONE)
    {
        return $this->set('diagonaldirection', $pValue == '' ? self::DIAGONAL_NONE : (int) $pValue);
    }
}
