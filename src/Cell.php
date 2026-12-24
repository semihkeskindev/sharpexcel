<?php

use SharpExcel\Compat\Coordinates;

/**
 * A cell on a sheet. Value, type and style live in the engine; this object only knows the address, and any
 * number of them can be created.
 */
class PHPExcel_Cell
{
    use \SharpExcel\Compat\NotSerializable;

    const DEFAULT_RANGE = 'A1:A1';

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
            throw new PHPExcel_Calculation_Exception($this->worksheet->getTitle() . '!' . $this->coordinate . ' -> ' . $e->getMessage(), 0, $e);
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

        return ctype_digit($coordinate) || ctype_alpha($coordinate) ? $sheet . '$' . $coordinate : $sheet . self::absoluteCoordinate($coordinate);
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
        if (ctype_alpha($first) && ctype_alpha($last)) {
            return [[self::columnIndexFromString($first), 1], [self::columnIndexFromString($last), 1048576]];
        }
        if (ctype_digit($first) && ctype_digit($last)) {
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

class PHPExcel_Cell_DataType
{
    const TYPE_STRING2 = 'str';
    const TYPE_STRING = 's';
    const TYPE_FORMULA = 'f';
    const TYPE_NUMERIC = 'n';
    const TYPE_BOOL = 'b';
    const TYPE_NULL = 'null';
    const TYPE_INLINE = 'inlineStr';
    const TYPE_ERROR = 'e';

    /** @return array<string, int> error text → its number in Excel */
    public static function getErrorCodes()
    {
        return ['#NULL!' => 0, '#DIV/0!' => 1, '#VALUE!' => 2, '#REF!' => 3, '#NAME?' => 4, '#NUM!' => 5, '#N/A' => 6];
    }

    public static function dataTypeForValue($pValue = null)
    {
        return PHPExcel_Cell_DefaultValueBinder::dataTypeForValue($pValue);
    }

    /** Cuts to Excel's cell limit (32767 characters) and turns line breaks into LF. */
    public static function checkString($pValue = null)
    {
        if ($pValue instanceof PHPExcel_RichText) {
            return $pValue;
        }

        return str_replace(["\r\n", "\r"], "\n", PHPExcel_Shared_String::Substring((string) $pValue, 0, 32767));
    }

    public static function checkErrorCode($pValue = null)
    {
        $pValue = (string) $pValue;

        return isset(self::getErrorCodes()[$pValue]) ? $pValue : '#NULL!';
    }
}

/** Decides how a value given to a cell is stored. */
interface PHPExcel_Cell_IValueBinder
{
    public function bindValue(PHPExcel_Cell $cell, $value = null);
}

class PHPExcel_Cell_DefaultValueBinder implements PHPExcel_Cell_IValueBinder
{
    public function bindValue(PHPExcel_Cell $cell, $value = null)
    {
        if (is_object($value) && !$value instanceof PHPExcel_RichText) {
            $value = self::scalarValue($value);
        }
        $cell->setValueExplicit($value, static::dataTypeForValue($value));

        return true;
    }

    /**
     * Converts an object into a value that can be written to a cell: dates become text such as "2026-12-23
     * 14:30:00".
     *
     * @internal
     */
    public static function scalarValue(object $value): string
    {
        if ($value instanceof DateTimeInterface) {
            return $value->format('Y-m-d H:i:s');
        }
        if ($value instanceof \UnitEnum) {
            return (string) ($value instanceof \BackedEnum ? $value->value : $value->name);
        }
        if (!method_exists($value, '__toString')) {
            throw new PHPExcel_Exception('Objects of class ' . get_class($value) . ' cannot be stored in a cell.');
        }

        return (string) $value;
    }

    public static function dataTypeForValue($pValue = null)
    {
        if ($pValue === null) {
            return PHPExcel_Cell_DataType::TYPE_NULL;
        }
        if ($pValue === '') {
            return PHPExcel_Cell_DataType::TYPE_STRING;
        }
        if ($pValue instanceof PHPExcel_RichText) {
            return PHPExcel_Cell_DataType::TYPE_INLINE;
        }
        if (is_bool($pValue)) {
            return PHPExcel_Cell_DataType::TYPE_BOOL;
        }
        if (is_int($pValue) || is_float($pValue)) {
            return PHPExcel_Cell_DataType::TYPE_NUMERIC;
        }
        $pValue = (string) $pValue;
        if ($pValue[0] === '=' && strlen($pValue) > 1) {
            return PHPExcel_Cell_DataType::TYPE_FORMULA;
        }
        if (preg_match('/^[+\-]?(?:\d+\.?\d*|\d*\.?\d+)(?:[Ee][\-+]?\d{1,4})?$/D', $pValue)) {
            // "007" and numbers longer than 19 digits would be damaged by converting them to numbers.
            $digits = ltrim($pValue, '+-');
            if (strlen($digits) > 1 && $digits[0] === '0' && $digits[1] !== '.') {
                return PHPExcel_Cell_DataType::TYPE_STRING;
            }
            if (strpos($pValue, '.') === false && (float) $pValue > PHP_INT_MAX) {
                return PHPExcel_Cell_DataType::TYPE_STRING;
            }

            return PHPExcel_Cell_DataType::TYPE_NUMERIC;
        }

        return isset(PHPExcel_Cell_DataType::getErrorCodes()[$pValue]) ? PHPExcel_Cell_DataType::TYPE_ERROR : PHPExcel_Cell_DataType::TYPE_STRING;
    }
}

/**
 * Interprets text as if it had been typed into Excel and gives the cell a matching format: "10%", "1/2",
 * "$12.50", "14:30", "2026-12-24". Notations PHPExcel does not know, such as "12,5%" or "€1.250,00", are
 * resolved by the engine.
 */
class PHPExcel_Cell_AdvancedValueBinder extends PHPExcel_Cell_DefaultValueBinder implements PHPExcel_Cell_IValueBinder
{
    private const NUMBER = '[+\-]?(?:\d+\.?\d*|\.\d+)';

    public function bindValue(PHPExcel_Cell $cell, $value = null)
    {
        if (!is_string($value) || static::dataTypeForValue($value) !== PHPExcel_Cell_DataType::TYPE_STRING) {
            return parent::bindValue($cell, $value);
        }
        [$number, $format] = $this->parse(trim($value)) ?? [null, null];
        if ($number !== null) {
            $cell->setValueExplicit($number, PHPExcel_Cell_DataType::TYPE_NUMERIC);
            $cell->getStyle()->getNumberFormat()->setFormatCode($format);
        } else {
            $cell->getWorksheet()->native()->setValue($cell->getCoordinate(), $value, 'auto');
        }

        return true;
    }

    /** @return array{0: float, 1: string}|null the number and its format code */
    private function parse(string $value): ?array
    {
        if (preg_match('/^(' . self::NUMBER . ')\s*%$/D', $value, $m)) {
            return [(float) $m[1] / 100, PHPExcel_Style_NumberFormat::FORMAT_PERCENTAGE_00];
        }
        if (preg_match('~^([+\-]?)(?:(\d+)\s+)?(\d+)\s*/\s*(\d+)$~D', $value, $m) && (int) $m[4] !== 0) {
            $number = (int) $m[2] + $m[3] / $m[4];

            return [$m[1] === '-' ? -$number : $number, $m[2] === '' ? '??/??' : '# ??/??'];
        }
        $symbol = preg_quote(PHPExcel_Shared_String::getCurrencyCode(), '/');
        if (preg_match('/^(-?)(' . $symbol . '|\$|€) *(\d{1,3}(?:,\d{3})*|\d+)(\.\d{1,2})?$/uD', $value, $m)) {
            $format = $m[2] === '$' ? PHPExcel_Style_NumberFormat::FORMAT_CURRENCY_USD_SIMPLE
                : ($m[2] === '€' ? PHPExcel_Style_NumberFormat::FORMAT_CURRENCY_EUR_SIMPLE : '"' . $m[2] . '"#,##0.00_-');

            return [(float) ($m[1] . str_replace(',', '', $m[3]) . ($m[4] ?? '')), $format];
        }
        if (preg_match('/^(\d|[01]\d|2[0-3]):([0-5]\d)(?::([0-5]\d))?$/D', $value, $m)) {
            return [($m[1] * 3600 + $m[2] * 60 + (int) ($m[3] ?? 0)) / 86400, isset($m[3]) ? 'h:mm:ss' : 'h:mm'];
        }
        $date = PHPExcel_Shared_Date::stringToExcel($value);

        return $date === false ? null : [(float) $date, 'yyyy-mm-dd' . (strpos($value, ':') === false ? '' : ' h:mm')];
    }
}

class PHPExcel_Cell_Hyperlink
{
    /** @var PHPExcel_Worksheet|null if attached to a cell, changes are written to the sheet immediately */
    private $worksheet;

    /** @var string */
    private $coordinate = '';

    /** @var string */
    private $url;

    /** @var string */
    private $tooltip;

    public function __construct($pUrl = '', $pTooltip = '')
    {
        $this->url = (string) $pUrl;
        $this->tooltip = (string) $pTooltip;
    }

    /** @internal */
    public static function of(PHPExcel_Worksheet $worksheet, string $coordinate): self
    {
        $link = $worksheet->native()->getHyperlinks()[$coordinate] ?? ['url' => '', 'tooltip' => ''];
        $hyperlink = new self($link['url'], $link['tooltip']);
        $hyperlink->worksheet = $worksheet;
        $hyperlink->coordinate = $coordinate;

        return $hyperlink;
    }

    private function store(): self
    {
        if ($this->worksheet) {
            $this->worksheet->native()->setHyperlink($this->coordinate, $this->url, $this->tooltip);
        }

        return $this;
    }

    /** "https://...", "mailto:..." or, within the workbook, "sheet://'Sheet 2'!A1" */
    public function getUrl()
    {
        return $this->url;
    }

    public function setUrl($value = '')
    {
        $this->url = (string) $value;

        return $this->store();
    }

    public function getTooltip()
    {
        return $this->tooltip;
    }

    public function setTooltip($value = '')
    {
        $this->tooltip = (string) $value;

        return $this->store();
    }

    public function isInternal()
    {
        return strpos($this->url, 'sheet://') !== false;
    }

    public function getHashCode()
    {
        return md5($this->url . "\0" . $this->tooltip . __CLASS__);
    }
}

class PHPExcel_Cell_DataValidation
{
    const TYPE_NONE = 'none';
    const TYPE_CUSTOM = 'custom';
    const TYPE_DATE = 'date';
    const TYPE_DECIMAL = 'decimal';
    const TYPE_LIST = 'list';
    const TYPE_TEXTLENGTH = 'textLength';
    const TYPE_TIME = 'time';
    const TYPE_WHOLE = 'whole';

    const STYLE_STOP = 'stop';
    const STYLE_WARNING = 'warning';
    const STYLE_INFORMATION = 'information';

    const OPERATOR_BETWEEN = 'between';
    const OPERATOR_EQUAL = 'equal';
    const OPERATOR_GREATERTHAN = 'greaterThan';
    const OPERATOR_GREATERTHANOREQUAL = 'greaterThanOrEqual';
    const OPERATOR_LESSTHAN = 'lessThan';
    const OPERATOR_LESSTHANOREQUAL = 'lessThanOrEqual';
    const OPERATOR_NOTBETWEEN = 'notBetween';
    const OPERATOR_NOTEQUAL = 'notEqual';

    /** @var array */
    private $values = [
        'type' => self::TYPE_NONE, 'operator' => '', 'errorStyle' => self::STYLE_STOP, 'formula1' => '', 'formula2' => '',
        'errorTitle' => '', 'error' => '', 'promptTitle' => '', 'prompt' => '',
        'allowBlank' => false, 'showDropDown' => false, 'showInputMessage' => false, 'showErrorMessage' => false,
    ];

    public function __construct()
    {
    }

    /** @internal */
    public function export(): array
    {
        return $this->values;
    }

    /** @internal */
    public function import(array $values): void
    {
        if (in_array($values['type'] ?? '', [self::TYPE_NONE, self::TYPE_LIST, self::TYPE_CUSTOM], true)) {
            $values['operator'] = '';  // these types have no comparison
        }
        $this->values = array_intersect_key($values, $this->values) + $this->values;
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function getFormula1()
    {
        return $this->values['formula1'];
    }

    /** For a list: '"Yes,No"' or 'Settings!$A$1:$A$5'. */
    public function setFormula1($value = '')
    {
        return $this->set('formula1', (string) $value);
    }

    public function getFormula2()
    {
        return $this->values['formula2'];
    }

    public function setFormula2($value = '')
    {
        return $this->set('formula2', (string) $value);
    }

    public function getType()
    {
        return $this->values['type'];
    }

    public function setType($value = self::TYPE_NONE)
    {
        return $this->set('type', (string) $value);
    }

    public function getErrorStyle()
    {
        return $this->values['errorStyle'];
    }

    public function setErrorStyle($value = self::STYLE_STOP)
    {
        return $this->set('errorStyle', (string) $value);
    }

    public function getOperator()
    {
        return $this->values['operator'];
    }

    public function setOperator($value = '')
    {
        return $this->set('operator', (string) $value);
    }

    public function getAllowBlank()
    {
        return $this->values['allowBlank'];
    }

    public function setAllowBlank($value = false)
    {
        return $this->set('allowBlank', (bool) $value);
    }

    public function getShowDropDown()
    {
        return $this->values['showDropDown'];
    }

    public function setShowDropDown($value = false)
    {
        return $this->set('showDropDown', (bool) $value);
    }

    public function getShowInputMessage()
    {
        return $this->values['showInputMessage'];
    }

    public function setShowInputMessage($value = false)
    {
        return $this->set('showInputMessage', (bool) $value);
    }

    public function getShowErrorMessage()
    {
        return $this->values['showErrorMessage'];
    }

    public function setShowErrorMessage($value = false)
    {
        return $this->set('showErrorMessage', (bool) $value);
    }

    public function getErrorTitle()
    {
        return $this->values['errorTitle'];
    }

    public function setErrorTitle($value = '')
    {
        return $this->set('errorTitle', (string) $value);
    }

    public function getError()
    {
        return $this->values['error'];
    }

    public function setError($value = '')
    {
        return $this->set('error', (string) $value);
    }

    public function getPromptTitle()
    {
        return $this->values['promptTitle'];
    }

    public function setPromptTitle($value = '')
    {
        return $this->set('promptTitle', (string) $value);
    }

    public function getPrompt()
    {
        return $this->values['prompt'];
    }

    public function setPrompt($value = '')
    {
        return $this->set('prompt', (string) $value);
    }

    public function getHashCode()
    {
        return md5(serialize($this->values) . __CLASS__);
    }

    public function __clone()
    {
    }
}
