<?php

use SharpExcel\Compat\ArrayStyle;
use SharpExcel\Compat\Book;
use SharpExcel\Compat\DefaultStyle;
use SharpExcel\Compat\RangeStyle;
use SharpExcel\Compat\StyleStore;

/** Two objects with the same content have the same hash. */
interface PHPExcel_IComparable
{
    public function getHashCode();
}

/**
 * Common base of the style objects. For cell styles, reads and writes go directly to the engine; objects
 * created with `new` or cloned keep their values themselves.
 */
abstract class PHPExcel_Style_Supervisor
{
    /** The branch of this object in the root style */
    protected const BRANCH = [];

    /** @var StyleStore */
    protected $store;

    /** @var string[] the keys that lead from the root to this object */
    protected $path;

    /** @var PHPExcel_Style|PHPExcel_Style_Supervisor|null */
    protected $parent;

    /** @var array<string, ReflectionClass> */
    private static $classes = [];

    public function __construct($isSupervisor = false, $isConditional = false)
    {
        $this->store = new ArrayStyle([], (bool) $isConditional);
        $this->path = static::BRANCH;
    }

    /** Another style object that looks at the same store. */
    protected function part(string $class, array $path): self
    {
        $reflection = self::$classes[$class] ?? self::$classes[$class] = new ReflectionClass($class);
        $part = $reflection->newInstanceWithoutConstructor();
        $part->store = $this->store;
        $part->path = $path;
        $part->parent = $this;

        return $part;
    }

    /**
     * Values in the branch of the object.
     *
     * @internal
     */
    public function export(): array
    {
        $values = $this->store->read();
        foreach ($this->path as $key) {
            $values = $values[$key] ?? [];
        }

        return $values;
    }

    /** @return mixed null for a property not given in a conditional format */
    protected function get(string $name)
    {
        return $this->export()[$name] ?? null;
    }

    /** @return $this */
    protected function set(string $name, $value)
    {
        return $this->change([$name => $value]);
    }

    /** @return $this */
    protected function change(array $values)
    {
        $this->store->write($this->getStyleArray($values));

        return $this;
    }

    /** Wraps values into their place in the root style: ['font' => $array] for Font. */
    public function getStyleArray($array)
    {
        foreach (array_reverse($this->path) as $key) {
            $array = [$key => $array];
        }

        return $array;
    }

    public function applyFromArray($pStyles = null)
    {
        if (!is_array($pStyles)) {
            throw new PHPExcel_Exception('Invalid style array passed.');
        }

        return $this->change($pStyles);
    }

    public function bindParent($parent, $parentPropertyName = null)
    {
        $this->parent = $parent;

        return $this;
    }

    /** Is it attached to a range of cells? */
    public function getIsSupervisor()
    {
        return $this->store instanceof RangeStyle;
    }

    public function getSharedComponent()
    {
        return $this;
    }

    public function getActiveSheet()
    {
        return $this->store instanceof RangeStyle ? $this->store->worksheet : null;
    }

    public function getSelectedCells()
    {
        return $this->store instanceof RangeStyle ? $this->store->ranges : 'A1';
    }

    public function getActiveCell()
    {
        return strtok($this->getSelectedCells(), ': ');
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . static::class);
    }

    /** A clone takes the current values of the source and becomes independent of the cell. */
    public function __clone()
    {
        $conditional = $this->store instanceof ArrayStyle && $this->store->conditional;
        $this->store = new ArrayStyle($this->getStyleArray($this->export()), $conditional);
        $this->parent = null;
    }
}

class PHPExcel_Style extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    /** @var int|null */
    private $index;

    /** @internal */
    public static function ofRange(PHPExcel_Worksheet $worksheet, string $ranges): self
    {
        $style = new self();
        $style->store = new RangeStyle($worksheet, $ranges);

        return $style;
    }

    /** @internal */
    public static function ofDefault(Book $book): self
    {
        $style = new self();
        $style->store = new DefaultStyle($book);

        return $style;
    }

    /** @internal */
    public static function ofArray(array $values, bool $conditional = false): self
    {
        $style = new self();
        $style->store = new ArrayStyle($values, $conditional);

        return $style;
    }

    /** @internal */
    public function indexIn(Book $book): ?int
    {
        return $this->store->indexIn($book);
    }

    public function getParent()
    {
        return $this->getActiveSheet();
    }

    /**
     * ['font' => [...], 'fill' => [...], 'borders' => [...], 'alignment' => [...], 'numberformat' => [...],
     * 'protection' => [...]]. For a range, 'outline' applies to the outer border and 'inside' to the inner
     * lines.
     */
    public function applyFromArray($pStyles = null, $pAdvanced = true)
    {
        return parent::applyFromArray($pStyles);
    }

    public function getFont()
    {
        return $this->part(PHPExcel_Style_Font::class, ['font']);
    }

    public function setFont(PHPExcel_Style_Font $font)
    {
        return $this->set('font', $font->export());
    }

    public function getFill()
    {
        return $this->part(PHPExcel_Style_Fill::class, ['fill']);
    }

    public function getBorders()
    {
        return $this->part(PHPExcel_Style_Borders::class, ['borders']);
    }

    public function getAlignment()
    {
        return $this->part(PHPExcel_Style_Alignment::class, ['alignment']);
    }

    public function getNumberFormat()
    {
        return $this->part(PHPExcel_Style_NumberFormat::class, ['numberformat']);
    }

    public function getProtection()
    {
        return $this->part(PHPExcel_Style_Protection::class, ['protection']);
    }

    public function getQuotePrefix()
    {
        return $this->get('quotePrefix');
    }

    /** The content stays text even if it starts with "=". */
    public function setQuotePrefix($pValue)
    {
        return $this->set('quotePrefix', (bool) $pValue);
    }

    public function getConditionalStyles()
    {
        $worksheet = $this->getActiveSheet();

        return $worksheet ? $worksheet->getConditionalStyles($this->getActiveCell()) : [];
    }

    public function setConditionalStyles($pValue = null)
    {
        $worksheet = $this->getActiveSheet();
        if ($worksheet && is_array($pValue)) {
            $worksheet->setConditionalStyles($this->getSelectedCells(), $pValue);
        }

        return $this;
    }

    public function getIndex()
    {
        $worksheet = $this->getActiveSheet();

        return $worksheet ? $this->store->indexIn($worksheet->book()) : $this->index;
    }

    public function setIndex($pValue)
    {
        $this->index = $pValue;

        return $this;
    }
}

class PHPExcel_Style_Color extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const COLOR_BLACK = 'FF000000';
    const COLOR_WHITE = 'FFFFFFFF';
    const COLOR_RED = 'FFFF0000';
    const COLOR_DARKRED = 'FF800000';
    const COLOR_BLUE = 'FF0000FF';
    const COLOR_DARKBLUE = 'FF000080';
    const COLOR_GREEN = 'FF00FF00';
    const COLOR_DARKGREEN = 'FF008000';
    const COLOR_YELLOW = 'FFFFFF00';
    const COLOR_DARKYELLOW = 'FF808000';

    protected const BRANCH = ['color'];

    /** Excel's palette colors with the numbers 1-56 */
    private const PALETTE = [
        1 => 'FF000000', 'FFFFFFFF', 'FFFF0000', 'FF00FF00', 'FF0000FF', 'FFFFFF00', 'FFFF00FF', 'FF00FFFF',
        'FF800000', 'FF008000', 'FF000080', 'FF808000', 'FF800080', 'FF008080', 'FFC0C0C0', 'FF808080',
        'FF9999FF', 'FF993366', 'FFFFFFCC', 'FFCCFFFF', 'FF660066', 'FFFF8080', 'FF0066CC', 'FFCCCCFF',
        'FF000080', 'FFFF00FF', 'FFFFFF00', 'FF00FFFF', 'FF800080', 'FF800000', 'FF008080', 'FF0000FF',
        'FF00CCFF', 'FFCCFFFF', 'FFCCFFCC', 'FFFFFF99', 'FF99CCFF', 'FFFF99CC', 'FFCC99FF', 'FFFFCC99',
        'FF3366FF', 'FF33CCCC', 'FF99CC00', 'FFFFCC00', 'FFFF9900', 'FFFF6600', 'FF666699', 'FF969696',
        'FF003366', 'FF339966', 'FF003300', 'FF333300', 'FF993300', 'FF993366', 'FF333399', 'FF333333',
    ];

    public function __construct($pARGB = self::COLOR_BLACK, $isSupervisor = false, $isConditional = false)
    {
        parent::__construct($isSupervisor, $isConditional);
        if (!$isConditional) {
            $this->setARGB($pARGB);
        }
    }

    public function applyFromArray($pStyles = null)
    {
        if (is_array($pStyles) && isset($pStyles['rgb'])) {
            return $this->setRGB($pStyles['rgb']);
        }

        return parent::applyFromArray($pStyles);
    }

    public function getARGB()
    {
        return $this->get('argb');
    }

    public function setARGB($pValue = self::COLOR_BLACK)
    {
        return $this->set('argb', $pValue == '' ? self::COLOR_BLACK : (string) $pValue);
    }

    public function getRGB()
    {
        $argb = $this->getARGB();

        return $argb === null ? null : substr($argb, -6);
    }

    public function setRGB($pValue = '000000')
    {
        return $this->set('argb', 'FF' . ($pValue == '' ? '000000' : $pValue));
    }

    private static function component($RGB, int $offset, $hex)
    {
        $component = substr($RGB, strlen($RGB) - 6 + $offset, 2);

        return $hex ? $component : (int) hexdec($component);
    }

    public static function getRed($RGB, $hex = true)
    {
        return self::component($RGB, 0, $hex);
    }

    public static function getGreen($RGB, $hex = true)
    {
        return self::component($RGB, 2, $hex);
    }

    public static function getBlue($RGB, $hex = true)
    {
        return self::component($RGB, 4, $hex);
    }

    /** @param float $adjustPercentage from -1 (towards black) to 1 (towards white) */
    public static function changeBrightness($hex, $adjustPercentage)
    {
        $result = strlen($hex) === 8 ? substr($hex, 0, 2) : '';
        foreach ([0, 2, 4] as $offset) {
            $value = self::component($hex, $offset, false);
            $value += $adjustPercentage > 0 ? (255 - $value) * $adjustPercentage : $value * $adjustPercentage;
            $result .= sprintf('%02X', max(0, min(255, (int) $value)));
        }

        return $result;
    }

    public static function indexedColor($pIndex, $background = false)
    {
        return new self(self::PALETTE[(int) $pIndex] ?? ($background ? self::COLOR_WHITE : self::COLOR_BLACK));
    }
}

class PHPExcel_Style_Font extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const UNDERLINE_NONE = 'none';
    const UNDERLINE_DOUBLE = 'double';
    const UNDERLINE_DOUBLEACCOUNTING = 'doubleAccounting';
    const UNDERLINE_SINGLE = 'single';
    const UNDERLINE_SINGLEACCOUNTING = 'singleAccounting';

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

class PHPExcel_Style_Fill extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const FILL_NONE = 'none';
    const FILL_SOLID = 'solid';
    const FILL_GRADIENT_LINEAR = 'linear';
    const FILL_GRADIENT_PATH = 'path';
    const FILL_PATTERN_DARKDOWN = 'darkDown';
    const FILL_PATTERN_DARKGRAY = 'darkGray';
    const FILL_PATTERN_DARKGRID = 'darkGrid';
    const FILL_PATTERN_DARKHORIZONTAL = 'darkHorizontal';
    const FILL_PATTERN_DARKTRELLIS = 'darkTrellis';
    const FILL_PATTERN_DARKUP = 'darkUp';
    const FILL_PATTERN_DARKVERTICAL = 'darkVertical';
    const FILL_PATTERN_GRAY0625 = 'gray0625';
    const FILL_PATTERN_GRAY125 = 'gray125';
    const FILL_PATTERN_LIGHTDOWN = 'lightDown';
    const FILL_PATTERN_LIGHTGRAY = 'lightGray';
    const FILL_PATTERN_LIGHTGRID = 'lightGrid';
    const FILL_PATTERN_LIGHTHORIZONTAL = 'lightHorizontal';
    const FILL_PATTERN_LIGHTTRELLIS = 'lightTrellis';
    const FILL_PATTERN_LIGHTUP = 'lightUp';
    const FILL_PATTERN_LIGHTVERTICAL = 'lightVertical';
    const FILL_PATTERN_MEDIUMGRAY = 'mediumGray';

    protected const BRANCH = ['fill'];

    public function getFillType()
    {
        return $this->get('type');
    }

    public function setFillType($pValue = self::FILL_NONE)
    {
        return $this->set('type', $pValue === '' || $pValue === null ? self::FILL_NONE : $pValue);
    }

    public function getRotation()
    {
        return $this->get('rotation');
    }

    public function setRotation($pValue = 0)
    {
        return $this->set('rotation', (float) $pValue);
    }

    public function getStartColor()
    {
        return $this->part(PHPExcel_Style_Color::class, array_merge($this->path, ['startcolor']));
    }

    public function setStartColor(?PHPExcel_Style_Color $pValue = null)
    {
        return $this->set('startcolor', ['argb' => $pValue ? $pValue->getARGB() : PHPExcel_Style_Color::COLOR_WHITE]);
    }

    public function getEndColor()
    {
        return $this->part(PHPExcel_Style_Color::class, array_merge($this->path, ['endcolor']));
    }

    public function setEndColor(?PHPExcel_Style_Color $pValue = null)
    {
        return $this->set('endcolor', ['argb' => $pValue ? $pValue->getARGB() : PHPExcel_Style_Color::COLOR_BLACK]);
    }
}

class PHPExcel_Style_Borders extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const DIAGONAL_NONE = 0;
    const DIAGONAL_UP = 1;
    const DIAGONAL_DOWN = 2;
    const DIAGONAL_BOTH = 3;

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

class PHPExcel_Style_Alignment extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const HORIZONTAL_GENERAL = 'general';
    const HORIZONTAL_LEFT = 'left';
    const HORIZONTAL_RIGHT = 'right';
    const HORIZONTAL_CENTER = 'center';
    const HORIZONTAL_CENTER_CONTINUOUS = 'centerContinuous';
    const HORIZONTAL_JUSTIFY = 'justify';
    const HORIZONTAL_FILL = 'fill';
    const HORIZONTAL_DISTRIBUTED = 'distributed';

    const VERTICAL_BOTTOM = 'bottom';
    const VERTICAL_TOP = 'top';
    const VERTICAL_CENTER = 'center';
    const VERTICAL_JUSTIFY = 'justify';
    const VERTICAL_DISTRIBUTED = 'distributed';

    const READORDER_CONTEXT = 0;
    const READORDER_LTR = 1;
    const READORDER_RTL = 2;

    protected const BRANCH = ['alignment'];

    public function getHorizontal()
    {
        return $this->get('horizontal');
    }

    public function setHorizontal($pValue = self::HORIZONTAL_GENERAL)
    {
        return $this->set('horizontal', $pValue == '' ? self::HORIZONTAL_GENERAL : $pValue);
    }

    public function getVertical()
    {
        return $this->get('vertical');
    }

    public function setVertical($pValue = self::VERTICAL_BOTTOM)
    {
        return $this->set('vertical', $pValue == '' ? self::VERTICAL_BOTTOM : $pValue);
    }

    public function getTextRotation()
    {
        return $this->get('rotation');
    }

    /** From -90 to 90 degrees; 255 or -165 stacks the letters vertically. */
    public function setTextRotation($pValue = 0)
    {
        return $this->set('rotation', $pValue == 255 ? -165 : (int) $pValue);
    }

    public function getWrapText()
    {
        return $this->get('wrap');
    }

    public function setWrapText($pValue = false)
    {
        return $this->set('wrap', (bool) $pValue);
    }

    public function getShrinkToFit()
    {
        return $this->get('shrinkToFit');
    }

    public function setShrinkToFit($pValue = false)
    {
        return $this->set('shrinkToFit', (bool) $pValue);
    }

    public function getIndent()
    {
        return $this->get('indent');
    }

    public function setIndent($pValue = 0)
    {
        return $this->set('indent', (int) $pValue);
    }

    public function getReadorder()
    {
        return $this->get('readorder');
    }

    public function setReadorder($pValue = 0)
    {
        return $this->set('readorder', $pValue < 0 || $pValue > 2 ? 0 : (int) $pValue);
    }
}

class PHPExcel_Style_Protection extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const PROTECTION_INHERIT = 'inherit';
    const PROTECTION_PROTECTED = 'protected';
    const PROTECTION_UNPROTECTED = 'unprotected';

    protected const BRANCH = ['protection'];

    public function getLocked()
    {
        return $this->get('locked');
    }

    public function setLocked($pValue = self::PROTECTION_INHERIT)
    {
        return $this->set('locked', $pValue);
    }

    public function getHidden()
    {
        return $this->get('hidden');
    }

    public function setHidden($pValue = self::PROTECTION_INHERIT)
    {
        return $this->set('hidden', $pValue);
    }
}

class PHPExcel_Style_NumberFormat extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const FORMAT_GENERAL = 'General';
    const FORMAT_TEXT = '@';
    const FORMAT_NUMBER = '0';
    const FORMAT_NUMBER_00 = '0.00';
    const FORMAT_NUMBER_COMMA_SEPARATED1 = '#,##0.00';
    const FORMAT_NUMBER_COMMA_SEPARATED2 = '#,##0.00_-';
    const FORMAT_PERCENTAGE = '0%';
    const FORMAT_PERCENTAGE_00 = '0.00%';
    const FORMAT_DATE_YYYYMMDD2 = 'yyyy-mm-dd';
    const FORMAT_DATE_YYYYMMDD = 'yy-mm-dd';
    const FORMAT_DATE_DDMMYYYY = 'dd/mm/yy';
    const FORMAT_DATE_DMYSLASH = 'd/m/y';
    const FORMAT_DATE_DMYMINUS = 'd-m-y';
    const FORMAT_DATE_DMMINUS = 'd-m';
    const FORMAT_DATE_MYMINUS = 'm-y';
    const FORMAT_DATE_XLSX14 = 'mm-dd-yy';
    const FORMAT_DATE_XLSX15 = 'd-mmm-yy';
    const FORMAT_DATE_XLSX16 = 'd-mmm';
    const FORMAT_DATE_XLSX17 = 'mmm-yy';
    const FORMAT_DATE_XLSX22 = 'm/d/yy h:mm';
    const FORMAT_DATE_DATETIME = 'd/m/y h:mm';
    const FORMAT_DATE_TIME1 = 'h:mm AM/PM';
    const FORMAT_DATE_TIME2 = 'h:mm:ss AM/PM';
    const FORMAT_DATE_TIME3 = 'h:mm';
    const FORMAT_DATE_TIME4 = 'h:mm:ss';
    const FORMAT_DATE_TIME5 = 'mm:ss';
    const FORMAT_DATE_TIME6 = 'h:mm:ss';
    const FORMAT_DATE_TIME7 = 'i:s.S';
    const FORMAT_DATE_TIME8 = 'h:mm:ss;@';
    const FORMAT_DATE_YYYYMMDDSLASH = 'yy/mm/dd;@';
    const FORMAT_CURRENCY_USD_SIMPLE = '"$"#,##0.00_-';
    const FORMAT_CURRENCY_USD = '$#,##0_-';
    const FORMAT_CURRENCY_EUR_SIMPLE = '[$EUR ]#,##0.00_-';

    protected const BRANCH = ['numberformat'];

    /** Built-in formats that Excel refers to by number (ECMA-376 18.8.30) */
    private const BUILT_IN = [
        0 => 'General', 1 => '0', 2 => '0.00', 3 => '#,##0', 4 => '#,##0.00', 9 => '0%', 10 => '0.00%', 11 => '0.00E+00',
        12 => '# ?/?', 13 => '# ??/??', 14 => 'm/d/yyyy', 15 => 'd-mmm-yy', 16 => 'd-mmm', 17 => 'mmm-yy', 18 => 'h:mm AM/PM',
        19 => 'h:mm:ss AM/PM', 20 => 'h:mm', 21 => 'h:mm:ss', 22 => 'm/d/yyyy h:mm', 37 => '#,##0 ;(#,##0)',
        38 => '#,##0 ;[Red](#,##0)', 39 => '#,##0.00;(#,##0.00)', 40 => '#,##0.00;[Red](#,##0.00)', 45 => 'mm:ss',
        46 => '[h]:mm:ss', 47 => 'mmss.0', 48 => '##0.0E+0', 49 => '@',
    ];

    public function getFormatCode()
    {
        return $this->get('code');
    }

    public function setFormatCode($pValue = self::FORMAT_GENERAL)
    {
        return $this->set('code', $pValue == '' ? self::FORMAT_GENERAL : (string) $pValue);
    }

    /** Built-in number of the format; false if it is not built in. */
    public function getBuiltInFormatCode()
    {
        return self::builtInFormatCodeIndex((string) $this->getFormatCode());
    }

    public function setBuiltInFormatCode($pValue = 0)
    {
        return $this->setFormatCode(self::builtInFormatCode($pValue));
    }

    public static function builtInFormatCode($pIndex)
    {
        return self::BUILT_IN[(int) $pIndex] ?? '';
    }

    public static function builtInFormatCodeIndex($formatCode)
    {
        return array_search($formatCode, self::BUILT_IN, true);
    }

    /**
     * Converts a number to text according to a format code. Values that are not numbers, and "General", are
     * returned as they are.
     *
     * @param callable|null $callBack receives ($text, $code) and returns the final text
     */
    public static function toFormattedString($value = '0', $format = self::FORMAT_GENERAL, $callBack = null)
    {
        if (!is_numeric($value) || $format === self::FORMAT_GENERAL || $format === self::FORMAT_TEXT) {
            return $value;
        }
        $text = Book::translate(static function () use ($value, $format) {
            return SharpExcel\Workbook::formatValue((float) $value, (string) $format, [
                'decimalSeparator' => PHPExcel_Shared_String::getDecimalSeparator(),
                'thousandsSeparator' => PHPExcel_Shared_String::getThousandsSeparator(),
                'date1904' => PHPExcel_Shared_Date::getExcelCalendar() === PHPExcel_Shared_Date::CALENDAR_MAC_1904,
                'phpStyle' => true,
            ]);
        });

        return $callBack ? $callBack($text, $format) : $text;
    }
}

/** Conditional formatting rule. */
class PHPExcel_Style_Conditional implements PHPExcel_IComparable
{
    const CONDITION_NONE = 'none';
    const CONDITION_CELLIS = 'cellIs';
    const CONDITION_CONTAINSTEXT = 'containsText';
    const CONDITION_EXPRESSION = 'expression';

    const OPERATOR_NONE = '';
    const OPERATOR_BEGINSWITH = 'beginsWith';
    const OPERATOR_ENDSWITH = 'endsWith';
    const OPERATOR_EQUAL = 'equal';
    const OPERATOR_GREATERTHAN = 'greaterThan';
    const OPERATOR_GREATERTHANOREQUAL = 'greaterThanOrEqual';
    const OPERATOR_LESSTHAN = 'lessThan';
    const OPERATOR_LESSTHANOREQUAL = 'lessThanOrEqual';
    const OPERATOR_NOTEQUAL = 'notEqual';
    const OPERATOR_CONTAINSTEXT = 'containsText';
    const OPERATOR_NOTCONTAINS = 'notContains';
    const OPERATOR_BETWEEN = 'between';

    /** Text rules: operator → rule type in the engine */
    private const TEXT_RULES = [
        self::OPERATOR_CONTAINSTEXT => 'containsText', self::OPERATOR_NOTCONTAINS => 'notContainsText',
        self::OPERATOR_BEGINSWITH => 'beginsWith', self::OPERATOR_ENDSWITH => 'endsWith',
    ];

    /** @var string */
    private $conditionType = self::CONDITION_NONE;

    /** @var string */
    private $operatorType = self::OPERATOR_NONE;

    /** @var string|null */
    private $text;

    /** @var array */
    private $condition = [];

    /** @var PHPExcel_Style */
    private $style;

    /** @var array properties read from the file that this class does not expose (color scale, icon set...) */
    private $extra = [];

    public function __construct()
    {
        $this->style = PHPExcel_Style::ofArray([], true);
    }

    /** @internal */
    public function export(): array
    {
        $rule = [
            'type' => $this->conditionType,
            'formulas' => array_map('strval', array_values($this->condition)),
            'text' => (string) $this->text,
            'style' => $this->style->export(),
        ] + $this->extra;
        if ($this->conditionType === self::CONDITION_CONTAINSTEXT) {
            $rule['type'] = self::TEXT_RULES[$this->operatorType] ?? 'containsText';
            if ($rule['text'] === '' && $rule['formulas']) {
                $rule['text'] = trim($rule['formulas'][0], '"');
            }
            $rule['formulas'] = [];
        } elseif ($this->operatorType !== self::OPERATOR_NONE) {
            $rule['operator'] = $this->operatorType;
        }

        return $rule;
    }

    /** @internal */
    public function import(array $values): void
    {
        $operator = array_search($values['type'], self::TEXT_RULES, true);
        $this->conditionType = $operator === false ? $values['type'] : self::CONDITION_CONTAINSTEXT;
        $this->operatorType = $operator === false ? ($values['type'] === self::CONDITION_CELLIS ? $values['operator'] : self::OPERATOR_NONE) : $operator;
        $this->condition = $values['formulas'];
        $this->text = $values['text'] === '' ? null : $values['text'];
        $this->style = PHPExcel_Style::ofArray($values['style'], true);
        $this->extra = array_diff_key($values, array_flip(['type', 'operator', 'formulas', 'text', 'style']));
    }

    public function getConditionType()
    {
        return $this->conditionType;
    }

    public function setConditionType($pValue = self::CONDITION_NONE)
    {
        $this->conditionType = (string) $pValue;

        return $this;
    }

    public function getOperatorType()
    {
        return $this->operatorType;
    }

    public function setOperatorType($pValue = self::OPERATOR_NONE)
    {
        $this->operatorType = (string) $pValue;

        return $this;
    }

    public function getText()
    {
        return $this->text;
    }

    public function setText($value = null)
    {
        $this->text = $value;

        return $this;
    }

    public function getCondition()
    {
        return $this->condition[0] ?? null;
    }

    public function setCondition($pValue = '')
    {
        return $this->setConditions($pValue);
    }

    public function getConditions()
    {
        return $this->condition;
    }

    /** @param string|string[] $pValue formulas without "="; two of them for "between" */
    public function setConditions($pValue)
    {
        $this->condition = is_array($pValue) ? array_values($pValue) : [$pValue];

        return $this;
    }

    public function addCondition($pValue = '')
    {
        $this->condition[] = $pValue;

        return $this;
    }

    public function getStyle()
    {
        return $this->style;
    }

    public function setStyle(?PHPExcel_Style $pValue = null)
    {
        $this->style = $pValue ?? PHPExcel_Style::ofArray([], true);

        return $this;
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . __CLASS__);
    }

    public function __clone()
    {
        $this->style = clone $this->style;
    }
}
