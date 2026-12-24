<?php

use SharpExcel\Compat\Coordinates;
use SharpExcel\Compat\Values;

/** Paper, orientation, scale, print area and repeated titles. */
class PHPExcel_Worksheet_PageSetup
{
    use Values;

    public const PAPERSIZE_LETTER = 1;
    public const PAPERSIZE_LETTER_SMALL = 2;
    public const PAPERSIZE_TABLOID = 3;
    public const PAPERSIZE_LEDGER = 4;
    public const PAPERSIZE_LEGAL = 5;
    public const PAPERSIZE_STATEMENT = 6;
    public const PAPERSIZE_EXECUTIVE = 7;
    public const PAPERSIZE_A3 = 8;
    public const PAPERSIZE_A4 = 9;
    public const PAPERSIZE_A4_SMALL = 10;
    public const PAPERSIZE_A5 = 11;
    public const PAPERSIZE_B4 = 12;
    public const PAPERSIZE_B5 = 13;
    public const PAPERSIZE_FOLIO = 14;
    public const PAPERSIZE_QUARTO = 15;
    public const PAPERSIZE_STANDARD_1 = 16;
    public const PAPERSIZE_STANDARD_2 = 17;
    public const PAPERSIZE_NOTE = 18;
    public const PAPERSIZE_NO9_ENVELOPE = 19;
    public const PAPERSIZE_NO10_ENVELOPE = 20;
    public const PAPERSIZE_NO11_ENVELOPE = 21;
    public const PAPERSIZE_NO12_ENVELOPE = 22;
    public const PAPERSIZE_NO14_ENVELOPE = 23;
    public const PAPERSIZE_C = 24;
    public const PAPERSIZE_D = 25;
    public const PAPERSIZE_E = 26;
    public const PAPERSIZE_DL_ENVELOPE = 27;
    public const PAPERSIZE_C5_ENVELOPE = 28;
    public const PAPERSIZE_C3_ENVELOPE = 29;
    public const PAPERSIZE_C4_ENVELOPE = 30;
    public const PAPERSIZE_C6_ENVELOPE = 31;
    public const PAPERSIZE_C65_ENVELOPE = 32;
    public const PAPERSIZE_B4_ENVELOPE = 33;
    public const PAPERSIZE_B5_ENVELOPE = 34;
    public const PAPERSIZE_B6_ENVELOPE = 35;
    public const PAPERSIZE_ITALY_ENVELOPE = 36;
    public const PAPERSIZE_MONARCH_ENVELOPE = 37;
    public const PAPERSIZE_6_3_4_ENVELOPE = 38;
    public const PAPERSIZE_US_STANDARD_FANFOLD = 39;
    public const PAPERSIZE_GERMAN_STANDARD_FANFOLD = 40;
    public const PAPERSIZE_GERMAN_LEGAL_FANFOLD = 41;
    public const PAPERSIZE_ISO_B4 = 42;
    public const PAPERSIZE_JAPANESE_DOUBLE_POSTCARD = 43;
    public const PAPERSIZE_STANDARD_PAPER_1 = 44;
    public const PAPERSIZE_STANDARD_PAPER_2 = 45;
    public const PAPERSIZE_STANDARD_PAPER_3 = 46;
    public const PAPERSIZE_INVITE_ENVELOPE = 47;
    public const PAPERSIZE_LETTER_EXTRA_PAPER = 48;
    public const PAPERSIZE_LEGAL_EXTRA_PAPER = 49;
    public const PAPERSIZE_TABLOID_EXTRA_PAPER = 50;
    public const PAPERSIZE_A4_EXTRA_PAPER = 51;
    public const PAPERSIZE_LETTER_TRANSVERSE_PAPER = 52;
    public const PAPERSIZE_A4_TRANSVERSE_PAPER = 53;
    public const PAPERSIZE_LETTER_EXTRA_TRANSVERSE_PAPER = 54;
    public const PAPERSIZE_SUPERA_SUPERA_A4_PAPER = 55;
    public const PAPERSIZE_SUPERB_SUPERB_A3_PAPER = 56;
    public const PAPERSIZE_LETTER_PLUS_PAPER = 57;
    public const PAPERSIZE_A4_PLUS_PAPER = 58;
    public const PAPERSIZE_A5_TRANSVERSE_PAPER = 59;
    public const PAPERSIZE_JIS_B5_TRANSVERSE_PAPER = 60;
    public const PAPERSIZE_A3_EXTRA_PAPER = 61;
    public const PAPERSIZE_A5_EXTRA_PAPER = 62;
    public const PAPERSIZE_ISO_B5_EXTRA_PAPER = 63;
    public const PAPERSIZE_A2_PAPER = 64;
    public const PAPERSIZE_A3_TRANSVERSE_PAPER = 65;
    public const PAPERSIZE_A3_EXTRA_TRANSVERSE_PAPER = 66;

    public const ORIENTATION_DEFAULT = 'default';
    public const ORIENTATION_LANDSCAPE = 'landscape';
    public const ORIENTATION_PORTRAIT = 'portrait';

    public const SETPRINTRANGE_OVERWRITE = 'O';
    public const SETPRINTRANGE_INSERT = 'I';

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
            $position = $index < 0 ? -$index - 1 : ($index == 0 ? $count : $index);  // -1 is the first place
            if ($position > $count) {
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
