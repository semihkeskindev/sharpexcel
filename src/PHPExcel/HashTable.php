<?php

/** List of objects accessed by their hash. */
class PHPExcel_HashTable
{
    /** @var array<string, PHPExcel_IComparable> */
    private $items = [];

    public function __construct($pSource = null)
    {
        $this->addFromSource($pSource);
    }

    public function addFromSource($pSource = null)
    {
        foreach ((array) $pSource as $item) {
            $this->add($item);
        }
    }

    public function add(?PHPExcel_IComparable $pSource = null)
    {
        if ($pSource && !isset($this->items[$pSource->getHashCode()])) {
            $this->items[$pSource->getHashCode()] = $pSource;
        }
    }

    public function remove(?PHPExcel_IComparable $pSource = null)
    {
        if ($pSource) {
            unset($this->items[$pSource->getHashCode()]);
        }
    }

    public function clear()
    {
        $this->items = [];
    }

    public function count()
    {
        return count($this->items);
    }

    public function getIndexForHashCode($pHashCode = '')
    {
        $index = array_search($pHashCode, array_keys($this->items), true);

        return $index === false ? -1 : $index;
    }

    public function getByIndex($pIndex = 0)
    {
        return array_values($this->items)[$pIndex] ?? null;
    }

    public function getByHashCode($pHashCode = '')
    {
        return $this->items[$pHashCode] ?? null;
    }

    public function toArray()
    {
        return $this->items;
    }

    public function __clone()
    {
    }
}
