<?php

/** What the iterators over the cells of a row and of a column have in common. */
abstract class PHPExcel_Worksheet_CellIterator
{
    /** @var PHPExcel_Worksheet|null */
    protected $subject;

    /** @var int */
    protected $position = 0;

    /** @var bool */
    protected $onlyExistingCells = false;

    /** @var array<int, true>|null positions of the existing cells, when only those are visited */
    private $existing;

    /** @var int[] first and last existing position */
    private $bounds = [0, 0];

    /** Positions of the existing cells in the range, in increasing order. */
    abstract protected function existingPositions(): array;

    public function getIterateOnlyExistingCells()
    {
        return $this->onlyExistingCells;
    }

    /** true: cells that do not exist on the sheet are skipped. */
    public function setIterateOnlyExistingCells($value = true)
    {
        $this->onlyExistingCells = (bool) $value;
        $this->existing = null;
        $this->settle(1);
    }

    protected function forgetExisting(): void
    {
        $this->existing = null;
    }

    /**
     * If it is on a cell that does not exist, moves in the given direction, and out of the range if there is no
     * cell in that direction.
     */
    protected function settle(int $direction): void
    {
        if (!$this->onlyExistingCells) {
            return;
        }
        if ($this->existing === null) {
            $positions = $this->existingPositions();
            $this->existing = array_fill_keys($positions, true);
            $this->bounds = $positions ? [$positions[0], end($positions)] : [PHP_INT_MAX, -1];
        }
        while (!isset($this->existing[$this->position])) {
            if ($direction > 0 ? $this->position > $this->bounds[1] : $this->position < $this->bounds[0]) {
                $this->position = $direction > 0 ? PHP_INT_MAX : -1;

                return;
            }
            $this->position += $direction;
        }
    }
}
