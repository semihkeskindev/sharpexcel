<?php

namespace SharpExcel\Compat;

/**
 * Style of one or more ranges on a sheet.
 *
 * @internal
 */
final class RangeStyle extends StyleStore
{
    /** @var \PHPExcel_Worksheet */
    public $worksheet;

    /** @var string "A1:B5 D4" */
    public $ranges;

    /** @var string the cell that is read */
    private $first;

    public function __construct(\PHPExcel_Worksheet $worksheet, string $ranges)
    {
        $this->worksheet = $worksheet;
        $this->ranges = $ranges;
        $corner = strtok($ranges, ': ');
        $this->first = ctype_alpha($corner) ? $corner . '1' : (ctype_digit($corner) ? 'A' . $corner : $corner);
    }

    public function read(): array
    {
        return $this->worksheet->book()->style($this->worksheet->native()->getStyleIndex($this->first));
    }

    public function write(array $changes): void
    {
        $this->worksheet->native()->applyStyle($this->ranges, $changes);
    }

    public function indexIn(Book $book): ?int
    {
        return $book === $this->worksheet->book() ? $this->worksheet->native()->getStyleIndex($this->first) : null;
    }
}
