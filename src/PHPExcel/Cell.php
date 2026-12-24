<?php

use SharpExcel\Compat\Coordinates;

/**
 * A cell on a sheet. Value, type and style live in the engine; this object only knows the address, and any
 * number of them can be created.
 */
class PHPExcel_Cell
{
    use \SharpExcel\Compat\NotSerializable;

    public const DEFAULT_RANGE = 'A1:A1';

    /** @var PHPExcel_Cell_IValueBinder|null */
    private static $valueBinder;

    /** @var string|null "" with the default binder: the engine decides by itself; null with any other binder */
    private static $engineType = '';

    /** @var array<int, string> */
    private static $letters = [];

    /** @var array<string, int> */
    private static $indexes = [];

    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var string */
    private $coordinate = 'A1';

    /** Cells are normally obtained with $sheet->getCell(); a cell constructed directly points to A1 of the sheet. */
    public function __construct($pValue = null, $pDataType = null, ?PHPExcel_Worksheet $pSheet = null)
    {
        $this->worksheet = $pSheet;
        if ($pValue !== null) {
            if ($pSheet === null) {
                throw new PHPExcel_Exception('A cell needs a worksheet to store its value.');
            }
            $pDataType === null ? $this->setValue($pValue) : $this->setValueExplicit($pValue, $pDataType);
        }
    }

    /** @internal */
    public static function at(PHPExcel_Worksheet $worksheet, string $coordinate): self
    {
        $cell = new self(null, null, $worksheet);
        $cell->coordinate = $coordinate;

        return $cell;
    }

    // --- Position ------------------------------------------------------------------------------------

    public function getColumn()
    {
        return rtrim($this->coordinate, '0123456789');
    }

    public function getRow()
    {
        return (int) ltrim($this->coordinate, 'A..Z');
    }

    public function getCoordinate()
    {
        return $this->coordinate;
    }

    public function getWorksheet()
    {
        return $this->worksheet;
    }

    /** PHPExcel would return the cell cache; here the cells are stored inside the engine. */
    public function getParent()
    {
        return null;
    }

    public function rebindParent(PHPExcel_Worksheet $parent)
    {
        $this->worksheet = $parent;

        return $this;
    }

    public function notifyCacheController()
    {
        return $this;
    }

    public function attach($parent)
    {
    }

    public function detach()
    {
    }

    // --- Value ------------------------------------------------------------------------------------------

    /** Raw value: numbers as float, formulas as text "=...", rich text as PHPExcel_RichText. */
    public function getValue()
    {
        $value = $this->worksheet->native()->getValue($this->coordinate);
        if (!is_array($value)) {
            return $value;
        }
        $richText = $this->worksheet->watchedRichText($this->coordinate);
        if (!$richText) {
            $richText = PHPExcel_RichText::fromRuns($value);
            $this->worksheet->watch($this->coordinate, $richText);
        }

        return $richText;
    }

    public function setValue($pValue = null)
    {
        if (self::$engineType !== null && ($pValue === null || is_scalar($pValue))) {
            $this->worksheet->native()->setValue($this->coordinate, $pValue, self::$engineType);
        } elseif (!self::getValueBinder()->bindValue($this, $pValue)) {
            throw new PHPExcel_Exception('Value could not be bound to cell.');
        }

        return $this;
    }

    public function setValueExplicit($pValue = null, $pDataType = PHPExcel_Cell_DataType::TYPE_STRING)
    {
        if ($pValue instanceof PHPExcel_RichText) {
            $this->worksheet->native()->setValue($this->coordinate, $pValue->export(), 'inlineStr');
            $this->worksheet->watch($this->coordinate, $pValue);

            return $this;
        }
        if (is_object($pValue)) {
            $pValue = PHPExcel_Cell_DefaultValueBinder::scalarValue($pValue);
        } elseif (is_array($pValue)) {
            throw new PHPExcel_Exception('Arrays cannot be stored in a cell.');
        }
        $this->worksheet->native()->setValue($this->coordinate, $pValue, (string) $pDataType);

        return $this;
    }

    public function getFormattedValue()
    {
        $this->worksheet->book()->prepared();

        return $this->worksheet->native()->getFormattedValue($this->coordinate);
    }

    /** The result if it is a formula, otherwise the value itself. */
    public function getCalculatedValue($resetLog = true)
    {
        $this->worksheet->book()->prepared();
        try {
            $value = $this->worksheet->native()->getCalculatedValue($this->coordinate);
        } catch (PHPExcel_Calculation_Exception $e) {
            $title = $this->worksheet->getTitle();
            $sheet = '(?:' . preg_quote($title, '/') . '|' . preg_quote("'" . str_replace("'", "''", $title) . "'", '/') . ')';
            $message = preg_replace("/^$sheet!$this->coordinate: /", '', $e->getMessage());
            throw new PHPExcel_Calculation_Exception("$title!$this->coordinate -> $message", 0, $e);
        }

        return is_array($value) ? implode('', array_column($value, 'text')) : $value;
    }

    /** Changes the result that is written to the file for the formula; it is refreshed by the next calculation. */
    public function setCalculatedValue($pValue = null)
    {
        if ($pValue !== null && $this->isFormula()) {
            $this->worksheet->native()->setCachedValue($this->coordinate, $pValue);
        }

        return $this;
    }

    public function getOldCalculatedValue()
    {
        return $this->worksheet->native()->getCachedValue($this->coordinate);
    }

    public function getDataType()
    {
        return $this->worksheet->native()->getType($this->coordinate);
    }

    public function setDataType($pDataType = PHPExcel_Cell_DataType::TYPE_STRING)
    {
        return $this->setValueExplicit($this->getValue(), $pDataType);
    }

    public function isFormula()
    {
        return $this->getDataType() === PHPExcel_Cell_DataType::TYPE_FORMULA;
    }

    /**
     * ["t" => "array", "ref" => "C1:C3"] turns the formula in the cell into an array formula.
     *
     * @param array|null $pAttributes
     */
    public function setFormulaAttributes($pAttributes)
    {
        if (is_array($pAttributes) && ($pAttributes['t'] ?? '') === 'array' && $this->isFormula()) {
            $this->worksheet->native()->setArrayFormula($pAttributes['ref'] ?? $this->coordinate, $this->getValue());
        }

        return $this;
    }

    public function getFormulaAttributes()
    {
        $range = $this->worksheet->native()->getArrayRange($this->coordinate);

        return $range === '' ? null : ['t' => 'array', 'ref' => $range];
    }

    public function __toString()
    {
        return (string) $this->getValue();
    }

    public function __clone()
    {
    }

    // --- Objects attached to the cell
    // -------------------------------------------------------------------------

    public function getStyle()
    {
        return $this->worksheet->getStyle($this->coordinate);
    }

    public function getXfIndex()
    {
        return $this->worksheet->native()->getStyleIndex($this->coordinate);
    }

    public function setXfIndex($pValue = 0)
    {
        $this->worksheet->native()->setStyleIndex($this->coordinate, (int) $pValue);

        return $this;
    }

    public function hasDataValidation()
    {
        return $this->worksheet->dataValidationExists($this->coordinate);
    }

    public function getDataValidation()
    {
        return $this->worksheet->getDataValidation($this->coordinate);
    }

    public function setDataValidation(?PHPExcel_Cell_DataValidation $pDataValidation = null)
    {
        $this->worksheet->setDataValidation($this->coordinate, $pDataValidation);

        return $this;
    }

    public function hasHyperlink()
    {
        return $this->worksheet->hyperlinkExists($this->coordinate);
    }

    public function getHyperlink()
    {
        return $this->worksheet->getHyperlink($this->coordinate);
    }

    public function setHyperlink(?PHPExcel_Cell_Hyperlink $pHyperlink = null)
    {
        $this->worksheet->setHyperlink($this->coordinate, $pHyperlink);

        return $this;
    }

    // --- Merges and ranges
    // ----------------------------------------------------------------------------------------

    /** The merge the cell is part of, or false. */
    public function getMergeRange()
    {
        foreach ($this->worksheet->native()->getMerges() as $range) {
            if ($this->isInRange($range)) {
                return $range;
            }
        }

        return false;
    }

    public function isInMergeRange()
    {
        return $this->getMergeRange() !== false;
    }

    public function isMergeRangeValueCell()
    {
        $range = $this->getMergeRange();

        return $range !== false && self::splitRange($range)[0][0] === $this->coordinate;
    }

    public function isInRange($pRange = 'A1:A1')
    {
        [$first, $last] = self::rangeBoundaries($pRange);
        $column = self::columnIndexFromString($this->getColumn());
        $row = $this->getRow();

        return $first[0] <= $column && $last[0] >= $column && $first[1] <= $row && $last[1] >= $row;
    }

    // --- Address calculations
    // --------------------------------------------------------------------------------------------

    /** "B7" → ["B", "7"] */
    public static function coordinateFromString($pCoordinateString = 'A1')
    {
        if (preg_match('/^(\$?[A-Z]{1,3})(\$?[0-9]{1,7})$/D', $pCoordinateString, $m)) {
            return [$m[1], $m[2]];
        }
        if (strpbrk($pCoordinateString, ':,') !== false) {
            throw new PHPExcel_Exception('Cell coordinate string can not be a range of cells');
        }
        if ($pCoordinateString === '') {
            throw new PHPExcel_Exception('Cell coordinate can not be zero-length string');
        }
        throw new PHPExcel_Exception('Invalid cell coordinate ' . $pCoordinateString);
    }

    /** "B7" → "$B$7", "Sheet1!B7" → "Sheet1!$B$7" */
    public static function absoluteCoordinate($pCoordinateString = 'A1')
    {
        [$sheet, $coordinate] = self::splitSheet($pCoordinateString);
        if (strpbrk($coordinate, ':,') !== false) {
            throw new PHPExcel_Exception('Cell coordinate string can not be a range of cells');
        }
        [$column, $row] = self::coordinateFromString($coordinate);

        return $sheet . '$' . ltrim($column, '$') . '$' . ltrim($row, '$');
    }

    /** A cell, a column ("B" → "$B") or a row ("7" → "$7"). */
    public static function absoluteReference($pCoordinateString = 'A1')
    {
        [$sheet, $coordinate] = self::splitSheet($pCoordinateString);
        if (strpbrk($coordinate, ':,') !== false) {
            throw new PHPExcel_Exception('Cell coordinate string can not be a range of cells');
        }

        return preg_match('/^(?:[A-Z]+|[0-9]+)$/Di', $coordinate) ? $sheet . '$' . $coordinate : $sheet . self::absoluteCoordinate($coordinate);
    }

    private static function splitSheet(string $reference): array
    {
        $at = strrpos($reference, '!');

        return $at === false ? ['', $reference] : [substr($reference, 0, $at + 1), substr($reference, $at + 1)];
    }

    /** "A1:B2,D4" → [["A1", "B2"], ["D4"]] */
    public static function splitRange($pRange = 'A1:A1')
    {
        $blocks = explode(',', $pRange === '' || $pRange === null ? self::DEFAULT_RANGE : $pRange);

        return array_map(static function (string $block) {
            return explode(':', $block);
        }, $blocks);
    }

    /** The reverse of splitRange. */
    public static function buildRange($pRange)
    {
        if (!is_array($pRange) || !$pRange || !is_array($pRange[0])) {
            throw new PHPExcel_Exception('Range does not contain any information');
        }

        return implode(',', array_map(static function (array $block) {
            return implode(':', $block);
        }, $pRange));
    }

    /** "B2:D5" → [[2, 2], [4, 5]] (columns start at 1). "B:D" and "2:5" work too. */
    public static function rangeBoundaries($pRange = 'A1:A1')
    {
        $corners = explode(':', strtoupper(str_replace('$', '', $pRange === '' || $pRange === null ? self::DEFAULT_RANGE : $pRange)));
        [$first, $last] = [$corners[0], $corners[1] ?? $corners[0]];
        if (preg_match('/^[A-Z]+:[A-Z]+$/D', "$first:$last")) {
            return [[self::columnIndexFromString($first), 1], [self::columnIndexFromString($last), 1048576]];
        }
        if (preg_match('/^[0-9]+:[0-9]+$/D', "$first:$last")) {
            return [[1, (int) $first], [16384, (int) $last]];
        }
        $bounds = [];
        foreach ([$first, $last] as $corner) {
            [$column, $row] = self::coordinateFromString($corner);
            $bounds[] = [self::columnIndexFromString($column), (int) $row];
        }

        return $bounds;
    }

    /** "B2:D5" → [3, 4] (number of columns, rows) */
    public static function rangeDimension($pRange = 'A1:A1')
    {
        [$first, $last] = self::rangeBoundaries($pRange);

        return [$last[0] - $first[0] + 1, $last[1] - $first[1] + 1];
    }

    /** "B2:D5" → [["B", "2"], ["D", "5"]] */
    public static function getRangeBoundaries($pRange = 'A1:A1')
    {
        $corners = explode(':', strtoupper($pRange === '' || $pRange === null ? self::DEFAULT_RANGE : $pRange));

        return [self::coordinateFromString($corners[0]), self::coordinateFromString($corners[1] ?? $corners[0])];
    }

    /** "A" → 1, "AA" → 27 */
    public static function columnIndexFromString($pString = 'A')
    {
        if (isset(self::$indexes[$pString])) {
            return self::$indexes[$pString];
        }
        $letters = strtoupper((string) $pString);
        if (!preg_match('/^[A-Z]{1,3}$/D', $letters)) {
            $problem = $letters === '' ? 'empty' : (strlen($letters) > 3 ? 'longer than 3 characters' : 'other than letters A-Z: ' . $letters);
            throw new PHPExcel_Exception('Column string index can not be ' . $problem);
        }
        $index = 0;
        for ($i = 0, $length = strlen($letters); $i < $length; ++$i) {
            $index = $index * 26 + ord($letters[$i]) - 64;
        }

        return self::$indexes[$pString] = $index;
    }

    /** 0 → "A", 26 → "AA" */
    public static function stringFromColumnIndex($pColumnIndex = 0)
    {
        $pColumnIndex = (int) $pColumnIndex;
        if (isset(self::$letters[$pColumnIndex])) {
            return self::$letters[$pColumnIndex];
        }
        if ($pColumnIndex < 0) {
            throw new PHPExcel_Exception('Column index can not be negative: ' . $pColumnIndex);
        }
        $letters = '';
        for ($n = $pColumnIndex + 1; $n > 0; $n = intdiv($n - 1, 26)) {
            $letters = chr(65 + ($n - 1) % 26) . $letters;
        }
        if ($pColumnIndex < 16384) {
            self::$letters[$pColumnIndex] = $letters;
        }

        return $letters;
    }

    /** "A1:B2 D4" → ["A1", "B1", "D4"...]; in row order. */
    public static function extractAllCellReferencesInRange($pRange = 'A1')
    {
        $cells = [];
        foreach (explode(' ', Coordinates::normalizeRanges((string) $pRange)) as $block) {
            [$first, $last] = self::rangeBoundaries($block);
            if (($last[0] - $first[0] + 1) * ($last[1] - $first[1] + 1) > 5000000) {
                throw new PHPExcel_Exception('Range is too large to list its cells: ' . $block);
            }
            for ($column = $first[0]; $column <= $last[0]; ++$column) {
                for ($row = $first[1]; $row <= $last[1]; ++$row) {
                    $cells[$column * 1048577 + $row] = self::stringFromColumnIndex($column - 1) . $row;
                }
            }
        }
        ksort($cells);

        return array_values($cells);
    }

    public static function compareCells(PHPExcel_Cell $a, PHPExcel_Cell $b)
    {
        return [$a->getRow(), self::columnIndexFromString($a->getColumn())] <=> [$b->getRow(), self::columnIndexFromString($b->getColumn())];
    }

    // --- Value binder
    // -----------------------------------------------------------------------------------------------------------

    public static function getValueBinder()
    {
        return self::$valueBinder ?? self::$valueBinder = new PHPExcel_Cell_DefaultValueBinder();
    }

    public static function setValueBinder(?PHPExcel_Cell_IValueBinder $binder = null)
    {
        if ($binder === null) {
            throw new PHPExcel_Exception('A PHPExcel_Cell_IValueBinder is required for PHPExcel to function correctly.');
        }
        self::$valueBinder = $binder;
        // The engine has the default rules as well; other binders are asked about every single value.
        self::$engineType = get_class($binder) === PHPExcel_Cell_DefaultValueBinder::class ? '' : null;
    }

    /** @internal */
    public static function engineType(): ?string
    {
        return self::$engineType;
    }
}
