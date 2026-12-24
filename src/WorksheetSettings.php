<?php

use SharpExcel\Compat\Coordinates;
use SharpExcel\Compat\Values;

/** Paper, orientation, scale, print area and repeated titles. */
class PHPExcel_Worksheet_PageSetup
{
    use Values;

    const PAPERSIZE_LETTER = 1;
    const PAPERSIZE_LETTER_SMALL = 2;
    const PAPERSIZE_TABLOID = 3;
    const PAPERSIZE_LEDGER = 4;
    const PAPERSIZE_LEGAL = 5;
    const PAPERSIZE_STATEMENT = 6;
    const PAPERSIZE_EXECUTIVE = 7;
    const PAPERSIZE_A3 = 8;
    const PAPERSIZE_A4 = 9;
    const PAPERSIZE_A4_SMALL = 10;
    const PAPERSIZE_A5 = 11;
    const PAPERSIZE_B4 = 12;
    const PAPERSIZE_B5 = 13;
    const PAPERSIZE_FOLIO = 14;
    const PAPERSIZE_QUARTO = 15;
    const PAPERSIZE_STANDARD_1 = 16;
    const PAPERSIZE_STANDARD_2 = 17;
    const PAPERSIZE_NOTE = 18;
    const PAPERSIZE_NO9_ENVELOPE = 19;
    const PAPERSIZE_NO10_ENVELOPE = 20;
    const PAPERSIZE_NO11_ENVELOPE = 21;
    const PAPERSIZE_NO12_ENVELOPE = 22;
    const PAPERSIZE_NO14_ENVELOPE = 23;
    const PAPERSIZE_C = 24;
    const PAPERSIZE_D = 25;
    const PAPERSIZE_E = 26;
    const PAPERSIZE_DL_ENVELOPE = 27;
    const PAPERSIZE_C5_ENVELOPE = 28;
    const PAPERSIZE_C3_ENVELOPE = 29;
    const PAPERSIZE_C4_ENVELOPE = 30;
    const PAPERSIZE_C6_ENVELOPE = 31;
    const PAPERSIZE_C65_ENVELOPE = 32;
    const PAPERSIZE_B4_ENVELOPE = 33;
    const PAPERSIZE_B5_ENVELOPE = 34;
    const PAPERSIZE_B6_ENVELOPE = 35;
    const PAPERSIZE_ITALY_ENVELOPE = 36;
    const PAPERSIZE_MONARCH_ENVELOPE = 37;
    const PAPERSIZE_6_3_4_ENVELOPE = 38;
    const PAPERSIZE_US_STANDARD_FANFOLD = 39;
    const PAPERSIZE_GERMAN_STANDARD_FANFOLD = 40;
    const PAPERSIZE_GERMAN_LEGAL_FANFOLD = 41;
    const PAPERSIZE_ISO_B4 = 42;
    const PAPERSIZE_JAPANESE_DOUBLE_POSTCARD = 43;
    const PAPERSIZE_STANDARD_PAPER_1 = 44;
    const PAPERSIZE_STANDARD_PAPER_2 = 45;
    const PAPERSIZE_STANDARD_PAPER_3 = 46;
    const PAPERSIZE_INVITE_ENVELOPE = 47;
    const PAPERSIZE_LETTER_EXTRA_PAPER = 48;
    const PAPERSIZE_LEGAL_EXTRA_PAPER = 49;
    const PAPERSIZE_TABLOID_EXTRA_PAPER = 50;
    const PAPERSIZE_A4_EXTRA_PAPER = 51;
    const PAPERSIZE_LETTER_TRANSVERSE_PAPER = 52;
    const PAPERSIZE_A4_TRANSVERSE_PAPER = 53;
    const PAPERSIZE_LETTER_EXTRA_TRANSVERSE_PAPER = 54;
    const PAPERSIZE_SUPERA_SUPERA_A4_PAPER = 55;
    const PAPERSIZE_SUPERB_SUPERB_A3_PAPER = 56;
    const PAPERSIZE_LETTER_PLUS_PAPER = 57;
    const PAPERSIZE_A4_PLUS_PAPER = 58;
    const PAPERSIZE_A5_TRANSVERSE_PAPER = 59;
    const PAPERSIZE_JIS_B5_TRANSVERSE_PAPER = 60;
    const PAPERSIZE_A3_EXTRA_PAPER = 61;
    const PAPERSIZE_A5_EXTRA_PAPER = 62;
    const PAPERSIZE_ISO_B5_EXTRA_PAPER = 63;
    const PAPERSIZE_A2_PAPER = 64;
    const PAPERSIZE_A3_TRANSVERSE_PAPER = 65;
    const PAPERSIZE_A3_EXTRA_TRANSVERSE_PAPER = 66;

    const ORIENTATION_DEFAULT = 'default';
    const ORIENTATION_LANDSCAPE = 'landscape';
    const ORIENTATION_PORTRAIT = 'portrait';

    const SETPRINTRANGE_OVERWRITE = 'O';
    const SETPRINTRANGE_INSERT = 'I';

    /** @var array */
    private $values = [
        'orientation' => self::ORIENTATION_DEFAULT, 'paperSize' => 0, 'scale' => 100, 'fitToPage' => false, 'fitToWidth' => 1, 'fitToHeight' => 1,
        'horizontalCentered' => false, 'verticalCentered' => false, 'printGridlines' => false, 'printHeadings' => false,
        'firstPageNumber' => -1, 'printArea' => [], 'repeatRows' => null, 'repeatColumns' => null,
    ];

    public function __construct()
    {
    }

    /** If it was never set, PHPExcel's default (Letter) is returned; no paper size is written to the file. */
    public function getPaperSize()
    {
        return $this->values['paperSize'] ?: self::PAPERSIZE_LETTER;
    }

    public function setPaperSize($pValue = self::PAPERSIZE_LETTER)
    {
        return $this->set('paperSize', (int) $pValue);
    }

    public function getOrientation()
    {
        return $this->values['orientation'];
    }

    public function setOrientation($pValue = self::ORIENTATION_DEFAULT)
    {
        return $this->set('orientation', $pValue);
    }

    public function getScale()
    {
        return $this->values['scale'];
    }

    public function setScale($pValue = 100, $pUpdate = true)
    {
        if ($pValue !== null && $pValue < 0) {
            throw new PHPExcel_Exception('Scale must not be negative');
        }
        if ($pUpdate) {
            $this->values['fitToPage'] = false;
        }

        return $this->set('scale', $pValue === null ? 100 : (int) $pValue);
    }

    public function getFitToPage()
    {
        return $this->values['fitToPage'];
    }

    public function setFitToPage($pValue = true)
    {
        return $this->set('fitToPage', (bool) $pValue);
    }

    public function getFitToHeight()
    {
        return $this->values['fitToHeight'];
    }

    /** 0: no page limit in that direction. */
    public function setFitToHeight($pValue = 1, $pUpdate = true)
    {
        if ($pUpdate) {
            $this->values['fitToPage'] = true;
        }

        return $this->set('fitToHeight', (int) $pValue);
    }

    public function getFitToWidth()
    {
        return $this->values['fitToWidth'];
    }

    public function setFitToWidth($pValue = 1, $pUpdate = true)
    {
        if ($pUpdate) {
            $this->values['fitToPage'] = true;
        }

        return $this->set('fitToWidth', (int) $pValue);
    }

    public function isColumnsToRepeatAtLeftSet()
    {
        return $this->values['repeatColumns'] !== null;
    }

    /** ["A", "C"]; ["", ""] if not set */
    public function getColumnsToRepeatAtLeft()
    {
        $columns = $this->values['repeatColumns'];

        return $columns ? [PHPExcel_Cell::stringFromColumnIndex($columns[0] - 1), PHPExcel_Cell::stringFromColumnIndex($columns[1] - 1)] : ['', ''];
    }

    public function setColumnsToRepeatAtLeft($pValue = null)
    {
        return is_array($pValue) && ($pValue[0] ?? '') !== '' ? $this->setColumnsToRepeatAtLeftByStartAndEnd($pValue[0], $pValue[1]) : $this->set('repeatColumns', null);
    }

    public function setColumnsToRepeatAtLeftByStartAndEnd($pStart = 'A', $pEnd = 'A')
    {
        return $this->set('repeatColumns', [PHPExcel_Cell::columnIndexFromString($pStart), PHPExcel_Cell::columnIndexFromString($pEnd)]);
    }

    public function isRowsToRepeatAtTopSet()
    {
        return $this->values['repeatRows'] !== null;
    }

    /** [1, 3]; [0, 0] if not set */
    public function getRowsToRepeatAtTop()
    {
        return $this->values['repeatRows'] ?? [0, 0];
    }

    public function setRowsToRepeatAtTop($pValue = null)
    {
        return is_array($pValue) && !empty($pValue[0]) ? $this->setRowsToRepeatAtTopByStartAndEnd($pValue[0], $pValue[1]) : $this->set('repeatRows', null);
    }

    public function setRowsToRepeatAtTopByStartAndEnd($pStart = 1, $pEnd = 1)
    {
        return $this->set('repeatRows', [(int) $pStart, (int) $pEnd]);
    }

    public function getHorizontalCentered()
    {
        return $this->values['horizontalCentered'];
    }

    public function setHorizontalCentered($value = false)
    {
        return $this->set('horizontalCentered', (bool) $value);
    }

    public function getVerticalCentered()
    {
        return $this->values['verticalCentered'];
    }

    public function setVerticalCentered($value = false)
    {
        return $this->set('verticalCentered', (bool) $value);
    }

    /** @param int $index 0: all of them ("A1:B5,D1:E5"), from 1 on: the individual areas */
    public function getPrintArea($index = 0)
    {
        $areas = $this->values['printArea'];
        if ($index == 0) {
            return $areas ? implode(',', $areas) : null;
        }
        if (!isset($areas[$index - 1])) {
            throw new PHPExcel_Exception('Requested Print Area does not exist');
        }

        return $areas[$index - 1];
    }

    public function isPrintAreaSet($index = 0)
    {
        return $index == 0 ? $this->values['printArea'] !== [] : isset($this->values['printArea'][$index - 1]);
    }

    public function clearPrintArea($index = 0)
    {
        $areas = $this->values['printArea'];
        unset($areas[$index - 1]);

        return $this->set('printArea', $index == 0 ? [] : array_values($areas));
    }

    /**
     * @param int $index 0: instead of all areas; positive: the area at that position; negative: counted from
     *     the end
     */
    public function setPrintArea($value, $index = 0, $method = self::SETPRINTRANGE_OVERWRITE)
    {
        if (strpos((string) $value, '!') !== false) {
            throw new PHPExcel_Exception('Cell coordinate must not specify a worksheet.');
        }
        if (strpos((string) $value, ':') === false) {
            throw new PHPExcel_Exception('Cell coordinate must be a range of cells.');
        }
        if (strpos((string) $value, '$') !== false) {
            throw new PHPExcel_Exception('Cell coordinate must not be absolute.');
        }
        $new = explode(' ', Coordinates::normalizeRanges((string) $value));
        $areas = $this->values['printArea'];
        $count = count($areas);
        if ($method === self::SETPRINTRANGE_OVERWRITE) {
            if ($index == 0) {
                return $this->set('printArea', $new);
            }
            $position = $index < 0 ? $count + $index : $index - 1;
            if (!isset($areas[$position])) {
                throw new PHPExcel_Exception('Invalid index for setting print range.');
            }
            array_splice($areas, $position, 1, $new);
        } elseif ($method === self::SETPRINTRANGE_INSERT) {
            $position = $index < 0 ? $count + $index + 1 : $index;
            if ($position < 0 || $position > $count) {
                throw new PHPExcel_Exception('Invalid index for setting print range.');
            }
            array_splice($areas, $position, 0, $new);
        } else {
            throw new PHPExcel_Exception('Invalid method for setting print range.');
        }

        return $this->set('printArea', $areas);
    }

    public function addPrintArea($value, $index = -1)
    {
        return $this->setPrintArea($value, $index, self::SETPRINTRANGE_INSERT);
    }

    public function setPrintAreaByColumnAndRow($column1, $row1, $column2, $row2, $index = 0, $method = self::SETPRINTRANGE_OVERWRITE)
    {
        return $this->setPrintArea(Coordinates::block($column1, $row1, $column2, $row2), $index, $method);
    }

    public function addPrintAreaByColumnAndRow($column1, $row1, $column2, $row2, $index = -1)
    {
        return $this->setPrintArea(Coordinates::block($column1, $row1, $column2, $row2), $index, self::SETPRINTRANGE_INSERT);
    }

    public function getFirstPageNumber()
    {
        return $this->values['firstPageNumber'] < 0 ? null : $this->values['firstPageNumber'];
    }

    public function setFirstPageNumber($value = null)
    {
        return $this->set('firstPageNumber', $value === null ? -1 : (int) $value);
    }

    public function resetFirstPageNumber()
    {
        return $this->setFirstPageNumber(null);
    }
}

/** Margins (inches). */
class PHPExcel_Worksheet_PageMargins
{
    use Values;

    /** @var array */
    private $values = ['left' => 0.7, 'right' => 0.7, 'top' => 0.75, 'bottom' => 0.75, 'header' => 0.3, 'footer' => 0.3];

    public function __construct()
    {
    }

    public function getLeft()
    {
        return $this->values['left'];
    }

    public function setLeft($pValue)
    {
        return $this->set('left', (float) $pValue);
    }

    public function getRight()
    {
        return $this->values['right'];
    }

    public function setRight($pValue)
    {
        return $this->set('right', (float) $pValue);
    }

    public function getTop()
    {
        return $this->values['top'];
    }

    public function setTop($pValue)
    {
        return $this->set('top', (float) $pValue);
    }

    public function getBottom()
    {
        return $this->values['bottom'];
    }

    public function setBottom($pValue)
    {
        return $this->set('bottom', (float) $pValue);
    }

    public function getHeader()
    {
        return $this->values['header'];
    }

    public function setHeader($pValue)
    {
        return $this->set('header', (float) $pValue);
    }

    public function getFooter()
    {
        return $this->values['footer'];
    }

    public function setFooter($pValue)
    {
        return $this->set('footer', (float) $pValue);
    }
}

/** Header and footer. &L left, &C center, &R right, &P page number, &N page count, &D date, &A sheet name. */
class PHPExcel_Worksheet_HeaderFooter
{
    use Values;

    const IMAGE_HEADER_LEFT = 'LH';
    const IMAGE_HEADER_CENTER = 'CH';
    const IMAGE_HEADER_RIGHT = 'RH';
    const IMAGE_FOOTER_LEFT = 'LF';
    const IMAGE_FOOTER_CENTER = 'CF';
    const IMAGE_FOOTER_RIGHT = 'RF';

    /** @var array */
    private $values = [
        'oddHeader' => '', 'oddFooter' => '', 'evenHeader' => '', 'evenFooter' => '', 'firstHeader' => '', 'firstFooter' => '',
        'differentOddEven' => false, 'differentFirst' => false,
    ];

    /** @var bool */
    private $scaleWithDocument = true;

    /** @var bool */
    private $alignWithMargins = true;

    /** @var PHPExcel_Worksheet_HeaderFooterDrawing[] only stored, not written to the file */
    private $images = [];

    public function __construct()
    {
    }

    public function getOddHeader()
    {
        return $this->values['oddHeader'];
    }

    public function setOddHeader($pValue)
    {
        return $this->set('oddHeader', (string) $pValue);
    }

    public function getOddFooter()
    {
        return $this->values['oddFooter'];
    }

    public function setOddFooter($pValue)
    {
        return $this->set('oddFooter', (string) $pValue);
    }

    public function getEvenHeader()
    {
        return $this->values['evenHeader'];
    }

    public function setEvenHeader($pValue)
    {
        return $this->set('evenHeader', (string) $pValue);
    }

    public function getEvenFooter()
    {
        return $this->values['evenFooter'];
    }

    public function setEvenFooter($pValue)
    {
        return $this->set('evenFooter', (string) $pValue);
    }

    public function getFirstHeader()
    {
        return $this->values['firstHeader'];
    }

    public function setFirstHeader($pValue)
    {
        return $this->set('firstHeader', (string) $pValue);
    }

    public function getFirstFooter()
    {
        return $this->values['firstFooter'];
    }

    public function setFirstFooter($pValue)
    {
        return $this->set('firstFooter', (string) $pValue);
    }

    public function getDifferentOddEven()
    {
        return $this->values['differentOddEven'];
    }

    public function setDifferentOddEven($pValue = false)
    {
        return $this->set('differentOddEven', (bool) $pValue);
    }

    public function getDifferentFirst()
    {
        return $this->values['differentFirst'];
    }

    public function setDifferentFirst($pValue = false)
    {
        return $this->set('differentFirst', (bool) $pValue);
    }

    public function getScaleWithDocument()
    {
        return $this->scaleWithDocument;
    }

    public function setScaleWithDocument($pValue = true)
    {
        $this->scaleWithDocument = (bool) $pValue;

        return $this;
    }

    public function getAlignWithMargins()
    {
        return $this->alignWithMargins;
    }

    public function setAlignWithMargins($pValue = true)
    {
        $this->alignWithMargins = (bool) $pValue;

        return $this;
    }

    public function addImage(?PHPExcel_Worksheet_HeaderFooterDrawing $image = null, $location = self::IMAGE_HEADER_LEFT)
    {
        $this->images[$location] = $image;

        return $this;
    }

    public function removeImage($location = self::IMAGE_HEADER_LEFT)
    {
        unset($this->images[$location]);

        return $this;
    }

    public function setImages($images)
    {
        if (!is_array($images)) {
            throw new PHPExcel_Exception('Invalid parameter!');
        }
        $this->images = $images;

        return $this;
    }

    public function getImages()
    {
        return $this->images;
    }
}

/** Zoom and view mode. */
class PHPExcel_Worksheet_SheetView
{
    use Values;

    const SHEETVIEW_NORMAL = 'normal';
    const SHEETVIEW_PAGE_LAYOUT = 'pageLayout';
    const SHEETVIEW_PAGE_BREAK_PREVIEW = 'pageBreakPreview';

    /** @var array */
    private $values = ['zoomScale' => 100, 'viewMode' => self::SHEETVIEW_NORMAL];

    /** @var int */
    private $zoomScaleNormal = 100;

    public function __construct()
    {
    }

    public function getZoomScale()
    {
        return $this->values['zoomScale'];
    }

    public function setZoomScale($pValue = 100)
    {
        if ($pValue !== null && $pValue < 1) {
            throw new PHPExcel_Exception('Scale must be greater than or equal to 1.');
        }

        return $this->set('zoomScale', $pValue === null ? 100 : (int) $pValue);
    }

    public function getZoomScaleNormal()
    {
        return $this->zoomScaleNormal;
    }

    public function setZoomScaleNormal($pValue = 100)
    {
        if ($pValue !== null && $pValue < 1) {
            throw new PHPExcel_Exception('Scale must be greater than or equal to 1.');
        }
        $this->zoomScaleNormal = $pValue;

        return $this;
    }

    public function getView()
    {
        return $this->values['viewMode'];
    }

    public function setView($pValue = null)
    {
        return $this->set('viewMode', $pValue ?? self::SHEETVIEW_NORMAL);
    }
}

/**
 * Sheet protection. setSheet(true) turns protection on; for the other settings true forbids the operation.
 * The password prevents editing; it does not encrypt the content.
 */
class PHPExcel_Worksheet_Protection
{
    use Values;

    /** @var array */
    private $values = [
        'sheet' => false, 'objects' => false, 'scenarios' => false, 'formatCells' => false, 'formatColumns' => false, 'formatRows' => false,
        'insertColumns' => false, 'insertRows' => false, 'insertHyperlinks' => false, 'deleteColumns' => false, 'deleteRows' => false,
        'selectLockedCells' => false, 'sort' => false, 'autoFilter' => false, 'pivotTables' => false, 'selectUnlockedCells' => false, 'password' => '',
    ];

    public function __construct()
    {
    }

    public function isProtectionEnabled()
    {
        return in_array(true, $this->values, true);
    }

    public function getSheet()
    {
        return $this->values['sheet'];
    }

    public function setSheet($pValue = false)
    {
        return $this->set('sheet', (bool) $pValue);
    }

    public function getObjects()
    {
        return $this->values['objects'];
    }

    public function setObjects($pValue = false)
    {
        return $this->set('objects', (bool) $pValue);
    }

    public function getScenarios()
    {
        return $this->values['scenarios'];
    }

    public function setScenarios($pValue = false)
    {
        return $this->set('scenarios', (bool) $pValue);
    }

    public function getFormatCells()
    {
        return $this->values['formatCells'];
    }

    public function setFormatCells($pValue = false)
    {
        return $this->set('formatCells', (bool) $pValue);
    }

    public function getFormatColumns()
    {
        return $this->values['formatColumns'];
    }

    public function setFormatColumns($pValue = false)
    {
        return $this->set('formatColumns', (bool) $pValue);
    }

    public function getFormatRows()
    {
        return $this->values['formatRows'];
    }

    public function setFormatRows($pValue = false)
    {
        return $this->set('formatRows', (bool) $pValue);
    }

    public function getInsertColumns()
    {
        return $this->values['insertColumns'];
    }

    public function setInsertColumns($pValue = false)
    {
        return $this->set('insertColumns', (bool) $pValue);
    }

    public function getInsertRows()
    {
        return $this->values['insertRows'];
    }

    public function setInsertRows($pValue = false)
    {
        return $this->set('insertRows', (bool) $pValue);
    }

    public function getInsertHyperlinks()
    {
        return $this->values['insertHyperlinks'];
    }

    public function setInsertHyperlinks($pValue = false)
    {
        return $this->set('insertHyperlinks', (bool) $pValue);
    }

    public function getDeleteColumns()
    {
        return $this->values['deleteColumns'];
    }

    public function setDeleteColumns($pValue = false)
    {
        return $this->set('deleteColumns', (bool) $pValue);
    }

    public function getDeleteRows()
    {
        return $this->values['deleteRows'];
    }

    public function setDeleteRows($pValue = false)
    {
        return $this->set('deleteRows', (bool) $pValue);
    }

    public function getSelectLockedCells()
    {
        return $this->values['selectLockedCells'];
    }

    public function setSelectLockedCells($pValue = false)
    {
        return $this->set('selectLockedCells', (bool) $pValue);
    }

    public function getSort()
    {
        return $this->values['sort'];
    }

    public function setSort($pValue = false)
    {
        return $this->set('sort', (bool) $pValue);
    }

    public function getAutoFilter()
    {
        return $this->values['autoFilter'];
    }

    public function setAutoFilter($pValue = false)
    {
        return $this->set('autoFilter', (bool) $pValue);
    }

    public function getPivotTables()
    {
        return $this->values['pivotTables'];
    }

    public function setPivotTables($pValue = false)
    {
        return $this->set('pivotTables', (bool) $pValue);
    }

    public function getSelectUnlockedCells()
    {
        return $this->values['selectUnlockedCells'];
    }

    public function setSelectUnlockedCells($pValue = false)
    {
        return $this->set('selectUnlockedCells', (bool) $pValue);
    }

    /** 16-bit hash of the password. */
    public function getPassword()
    {
        return $this->values['password'];
    }

    public function setPassword($pValue = '', $pAlreadyHashed = false)
    {
        return $this->set('password', PHPExcel_Shared_PasswordHasher::stored($pValue, $pAlreadyHashed));
    }
}

/** What row and column properties have in common; if attached to a sheet, the values live in the engine. */
abstract class PHPExcel_Worksheet_Dimension
{
    /** @var PHPExcel_Worksheet|null */
    protected $worksheet;

    /** @var int|null number starting at 1; null is the default of the sheet */
    protected $index;

    /** @var array while not attached to a sheet */
    protected $values = [];

    public function __construct($initialValue = null)
    {
    }

    /** @internal */
    public static function of(PHPExcel_Worksheet $worksheet, ?int $index): self
    {
        $dimension = new static();
        $dimension->worksheet = $worksheet;
        $dimension->index = $index;

        return $dimension;
    }

    abstract protected function read(): array;

    abstract protected function write(array $values): void;

    protected function get(string $name, $default)
    {
        return ($this->worksheet ? $this->read() : $this->values)[$name] ?? $default;
    }

    /** @return $this */
    protected function set(string $name, $value)
    {
        if ($this->worksheet) {
            $this->write([$name => $value]);
        } else {
            $this->values[$name] = $value;
        }

        return $this;
    }

    public function getVisible()
    {
        return $this->get('visible', true);
    }

    public function setVisible($pValue = true)
    {
        return $this->set('visible', (bool) $pValue);
    }

    public function getOutlineLevel()
    {
        return $this->get('outlineLevel', 0);
    }

    /** Outline level: 0-7 */
    public function setOutlineLevel($pValue)
    {
        if ($pValue < 0 || $pValue > 7) {
            throw new PHPExcel_Exception('Outline level must range between 0 and 7.');
        }

        return $this->set('outlineLevel', (int) $pValue);
    }

    public function getCollapsed()
    {
        return $this->get('collapsed', false);
    }

    public function setCollapsed($pValue = true)
    {
        return $this->set('collapsed', (bool) $pValue);
    }

    public function getXfIndex()
    {
        return $this->get('style', 0);
    }

    public function setXfIndex($pValue = 0)
    {
        return $this->set('style', (int) $pValue);
    }

    public function __clone()
    {
        if ($this->worksheet) {
            $this->values = $this->read();
            $this->worksheet = null;
        }
    }
}

class PHPExcel_Worksheet_RowDimension extends PHPExcel_Worksheet_Dimension
{
    public function __construct($pIndex = 0)
    {
        parent::__construct();
        $this->index = (int) $pIndex;
    }

    protected function read(): array
    {
        $sheet = $this->worksheet->native();

        return $this->index === null ? ['height' => $sheet->get('sheet')['defaultRowHeight']] : $sheet->getRow($this->index);
    }

    protected function write(array $values): void
    {
        $sheet = $this->worksheet->native();
        if ($this->index !== null) {
            $sheet->setRow($this->index, $values);
        } elseif (isset($values['height'])) {
            $sheet->set('sheet', ['defaultRowHeight' => $values['height']]);
        }
    }

    public function getRowIndex()
    {
        return $this->index;
    }

    public function setRowIndex($pValue)
    {
        $this->index = (int) $pValue;

        return $this;
    }

    /** Points; -1 is automatic */
    public function getRowHeight()
    {
        return $this->get('height', -1);
    }

    public function setRowHeight($pValue = -1)
    {
        return $this->set('height', (float) $pValue);
    }

    /** For the default row height: are the rows that were not set hidden? */
    public function getZeroHeight()
    {
        return $this->values['zeroHeight'] ?? false;
    }

    /** Only stored, not written to the file. */
    public function setZeroHeight($pValue = false)
    {
        $this->values['zeroHeight'] = (bool) $pValue;

        return $this;
    }
}

class PHPExcel_Worksheet_ColumnDimension extends PHPExcel_Worksheet_Dimension
{
    public function __construct($pIndex = 'A')
    {
        parent::__construct();
        $this->index = PHPExcel_Cell::columnIndexFromString($pIndex);
    }

    protected function read(): array
    {
        $sheet = $this->worksheet->native();

        return $this->index === null ? ['width' => $sheet->get('sheet')['defaultColumnWidth']] : $sheet->getColumn($this->index);
    }

    protected function write(array $values): void
    {
        $sheet = $this->worksheet->native();
        if ($this->index !== null) {
            $sheet->setColumn($this->index, $values);
        } elseif (isset($values['width'])) {
            $sheet->set('sheet', ['defaultColumnWidth' => $values['width']]);
        }
    }

    public function getColumnIndex()
    {
        return $this->index === null ? null : PHPExcel_Cell::stringFromColumnIndex($this->index - 1);
    }

    public function setColumnIndex($pValue)
    {
        $this->index = PHPExcel_Cell::columnIndexFromString($pValue);

        return $this;
    }

    /** Width in characters; -1 is the default */
    public function getWidth()
    {
        return $this->get('width', -1);
    }

    public function setWidth($pValue = -1)
    {
        return $this->set('width', (float) $pValue);
    }

    public function getAutoSize()
    {
        return $this->get('autoSize', false);
    }

    /** The width is calculated from the content when the file is written. */
    public function setAutoSize($pValue = false)
    {
        return $this->set('autoSize', (bool) $pValue);
    }
}
