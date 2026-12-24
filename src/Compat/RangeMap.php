<?php

namespace SharpExcel\Compat;

/**
 * Objects attached to a cell or a range. Entries for single cells are found directly, ranges by looking at
 * their bounds; adding rules to thousands of cells one by one does not become slow.
 *
 * @internal
 */
final class RangeMap
{
    /** @var array<string, mixed> "A1" or "A1:B5 D4" → value */
    private $items = [];

    /** @var array<string, array> bounds of the keys with more than one cell */
    private $areas = [];

    public function set(string $ranges, $value): void
    {
        $key = Coordinates::normalizeRanges($ranges);
        $this->items[$key] = $value;
        if (strpbrk($key, ': ') !== false) {
            $this->areas[$key] = array_map([\PHPExcel_Cell::class, 'rangeBoundaries'], explode(' ', $key));
        }
    }

    public function remove(string $ranges): void
    {
        $key = Coordinates::normalizeRanges($ranges);
        unset($this->items[$key], $this->areas[$key]);
    }

    /** The entry of the address itself, or else of the range that covers it, or else null. */
    public function find(string $coordinate)
    {
        $key = Coordinates::normalizeRanges($coordinate);
        if (isset($this->items[$key])) {
            return $this->items[$key];
        }
        if (!$this->areas || !preg_match('/^([A-Z]+)([0-9]+)$/D', $key, $m)) {
            return null;
        }
        $column = \PHPExcel_Cell::columnIndexFromString($m[1]);
        foreach ($this->areas as $key => $blocks) {
            foreach ($blocks as [$from, $to]) {
                if ($column >= $from[0] && $column <= $to[0] && $m[2] >= $from[1] && $m[2] <= $to[1]) {
                    return $this->items[$key];
                }
            }
        }

        return null;
    }

    /** @return array<string, mixed> */
    public function all(): array
    {
        return $this->items;
    }
}
