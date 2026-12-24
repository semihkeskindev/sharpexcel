<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Files;

interface PHPExcel_Reader_IReader
{
    public function canRead($pFilename);

    public function load($pFilename);
}

/** For reading part of a large file: cells for which it returns false are skipped. */
interface PHPExcel_Reader_IReadFilter
{
    public function readCell($column, $row, $worksheetName = '');
}

class PHPExcel_Reader_DefaultReadFilter implements PHPExcel_Reader_IReadFilter
{
    public function readCell($column, $row, $worksheetName = '')
    {
        return true;
    }
}

/** Settings shared by the readers. */
abstract class PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    /** Name of the format in the engine */
    protected const FORMAT = '';

    /** @var bool */
    protected $readDataOnly = false;

    /** @var bool */
    protected $readEmptyCells = true;

    /** @var bool */
    protected $includeCharts = false;

    /** @var string[]|null */
    protected $loadSheetsOnly;

    /** @var PHPExcel_Reader_IReadFilter */
    protected $readFilter;

    /** @var int|null */
    private $maxExpandedSize;

    public function __construct()
    {
        $this->readFilter = new PHPExcel_Reader_DefaultReadFilter();
    }

    public function getReadDataOnly()
    {
        return $this->readDataOnly;
    }

    /** true: values and formulas only; styles, pictures and comments are not read. */
    public function setReadDataOnly($pValue = false)
    {
        $this->readDataOnly = (bool) $pValue;

        return $this;
    }

    public function getReadEmptyCells()
    {
        return $this->readEmptyCells;
    }

    /** false: empty cells that only have formatting are skipped. */
    public function setReadEmptyCells($pValue = true)
    {
        $this->readEmptyCells = (bool) $pValue;

        return $this;
    }

    public function getIncludeCharts()
    {
        return $this->includeCharts;
    }

    /** Charts are always read and written back without loss; this setting is only stored. */
    public function setIncludeCharts($pValue = false)
    {
        $this->includeCharts = (bool) $pValue;

        return $this;
    }

    public function getLoadSheetsOnly()
    {
        return $this->loadSheetsOnly;
    }

    /** @param string|string[]|null $value names of the sheets to read */
    public function setLoadSheetsOnly($value = null)
    {
        if ($value === null) {
            return $this->setLoadAllSheets();
        }
        $this->loadSheetsOnly = is_array($value) ? $value : [$value];

        return $this;
    }

    public function setLoadAllSheets()
    {
        $this->loadSheetsOnly = null;

        return $this;
    }

    public function getReadFilter()
    {
        return $this->readFilter;
    }

    public function setReadFilter(PHPExcel_Reader_IReadFilter $pValue)
    {
        $this->readFilter = $pValue;

        return $this;
    }

    /**
     * Largest size the file may take up in memory once expanded (bytes). Protects against tiny files that hold
     * gigabytes; PHPExcel_Reader_Exception is thrown when it is exceeded. The default is 2 GB, and memory_limit
     * always applies as well.
     */
    public function setMaxExpandedSize(?int $bytes): self
    {
        $this->maxExpandedSize = $bytes;

        return $this;
    }

    /** Read options for the engine. */
    protected function options(): array
    {
        $options = ['dataOnly' => $this->readDataOnly, 'emptyCells' => $this->readEmptyCells];
        if ($this->loadSheetsOnly !== null) {
            $options['sheets'] = $this->loadSheetsOnly;
        }
        if ($this->maxExpandedSize !== null) {
            $options['maxExpandedSize'] = $this->maxExpandedSize;
        }
        if ($this->readFilter && get_class($this->readFilter) !== PHPExcel_Reader_DefaultReadFilter::class) {
            $filter = $this->readFilter;
            $options['filter'] = static function (int $column, int $row, string $sheet) use ($filter): bool {
                return (bool) $filter->readCell(PHPExcel_Cell::stringFromColumnIndex($column - 1), $row, $sheet);
            };
        }

        return $options;
    }

    /** Looks at the content, not at the extension. */
    public function canRead($pFilename)
    {
        if (!Files::exists((string) $pFilename)) {
            throw new PHPExcel_Reader_Exception('Could not open ' . $pFilename . ' for reading! File does not exist.');
        }

        return PHPExcel_IOFactory::identifyData(Files::read((string) $pFilename)) === substr(strrchr(static::class, '_'), 1);
    }

    public function load($pFilename)
    {
        return $this->loadString(Files::read((string) $pFilename));
    }

    /** Reads from the content instead of a file (an uploaded file, a database field...). */
    public function loadString(string $data): PHPExcel
    {
        $book = Book::open($data, static::FORMAT, $this->options());
        PHPExcel_Shared_Date::setExcelCalendar(
            $book->native->get('format')['date1904'] ? PHPExcel_Shared_Date::CALENDAR_MAC_1904 : PHPExcel_Shared_Date::CALENDAR_WINDOWS_1900
        );

        return PHPExcel::wrap($book);
    }

    /** @return string[] sheet names, without reading the cells */
    public function listWorksheetNames($pFilename)
    {
        $data = Files::read((string) $pFilename);

        return Book::translate(static function () use ($data) {
            return SharpExcel\Workbook::sheetNames($data, static::FORMAT);
        });
    }

    /** @return array[] [['worksheetName', 'lastColumnLetter', 'lastColumnIndex', 'totalRows', 'totalColumns'], ...] */
    public function listWorksheetInfo($pFilename)
    {
        $reader = clone $this;
        $reader->readDataOnly = true;
        $info = [];
        foreach ($reader->load($pFilename)->getAllSheets() as $sheet) {
            [, , $columns, $rows] = $sheet->native()->getDimension();
            if ($columns === 1 && $rows === 1 && !$sheet->cellExists('A1')) {
                $rows = 0;  // empty sheet
            }
            $info[] = [
                'worksheetName' => $sheet->getTitle(),
                'lastColumnLetter' => PHPExcel_Cell::stringFromColumnIndex($columns - 1),
                'lastColumnIndex' => $columns - 1,
                'totalRows' => $rows,
                'totalColumns' => $columns,
            ];
        }

        return $info;
    }

    /**
     * Throws if the XML contains a document type definition (DOCTYPE); that is where external entity attacks
     * come from.
     */
    public function securityScan($xml)
    {
        if (preg_match('/<\0?!\0?D\0?O\0?C\0?T\0?Y\0?P\0?E/i', $xml)) {
            throw new PHPExcel_Reader_Exception('Detected use of a document type definition in XML, spreadsheet file load() aborted to prevent XXE/XEE attacks');
        }

        return $xml;
    }

    public function securityScanFile($filestream)
    {
        return $this->securityScan(Files::read((string) $filestream));
    }

    /** Writes the sheet that was read to the sheet at position $sheetIndex of the given workbook. */
    protected function copyValues(PHPExcel_Worksheet $from, PHPExcel $into, int $sheetIndex, int $rowOffset = 0): PHPExcel
    {
        while ($into->getSheetCount() <= $sheetIndex) {
            $into->createSheet();
        }
        $target = $into->setActiveSheetIndex($sheetIndex);
        foreach ($from->native()->getCells() as $coordinate) {
            [$column, $row] = PHPExcel_Cell::coordinateFromString($coordinate);
            $target->native()->setValue($column . ($row + $rowOffset), $from->native()->getValue($coordinate), $from->native()->getType($coordinate));
        }

        return $into;
    }
}

/** .xlsx and .xlsm */
class PHPExcel_Reader_Excel2007 extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Xlsx';
}

/** .xls (Excel 97-2003; Excel 5/95 files open with their values) */
class PHPExcel_Reader_Excel5 extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Xls';
}

/** .ods */
class PHPExcel_Reader_OOCalc extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Ods';

    /** Writes only the values of the sheets, to the sheets at the same positions in an existing workbook. */
    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        foreach ($this->load($pFilename)->getAllSheets() as $index => $sheet) {
            $this->copyValues($sheet, $objPHPExcel, $index);
        }

        return $objPHPExcel;
    }
}

/**
 * .csv
 *
 * Differs from PHPExcel in that fields starting with "=" stay text instead of becoming formulas (a CSV mostly
 * comes from outside), and files that are not UTF-8 are read as windows-1252 if no encoding is given.
 */
class PHPExcel_Reader_CSV extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Csv';

    /** @var string|null */
    private $inputEncoding;

    /** @var string|null */
    private $delimiter = ',';

    /** @var string */
    private $enclosure = '"';

    /** @var int */
    private $sheetIndex = 0;

    /** @var bool */
    private $contiguous = false;

    /** @var int */
    private $contiguousRow = -1;

    public function setInputEncoding($pValue = 'UTF-8')
    {
        $this->inputEncoding = $pValue;

        return $this;
    }

    public function getInputEncoding()
    {
        return $this->inputEncoding ?? 'UTF-8';
    }

    public function getDelimiter()
    {
        return $this->delimiter;
    }

    /** null: detected from the content (comma, semicolon, tab or vertical bar). */
    public function setDelimiter($pValue = ',')
    {
        $this->delimiter = $pValue;

        return $this;
    }

    public function getEnclosure()
    {
        return $this->enclosure;
    }

    public function setEnclosure($pValue = '"')
    {
        $this->enclosure = $pValue == '' ? '"' : $pValue;

        return $this;
    }

    public function getSheetIndex()
    {
        return $this->sheetIndex;
    }

    public function setSheetIndex($pValue = 0)
    {
        $this->sheetIndex = (int) $pValue;

        return $this;
    }

    /** true: files loaded one after another are appended below each other. */
    public function setContiguous($contiguous = false)
    {
        $this->contiguous = (bool) $contiguous;
        if (!$contiguous) {
            $this->contiguousRow = -1;
        }

        return $this;
    }

    public function getContiguous()
    {
        return $this->contiguous;
    }

    public function canRead($pFilename)
    {
        return Files::exists((string) $pFilename);
    }

    public function loadString(string $data): PHPExcel
    {
        if ($this->inputEncoding !== null && !preg_match('/^UTF-?8$/i', $this->inputEncoding)) {
            $data = PHPExcel_Shared_String::ConvertEncoding($data, 'UTF-8', $this->inputEncoding);
        }
        // If the file itself states its delimiter ("sep=;"), the engine uses that.
        $declared = preg_match('/^(?:\xEF\xBB\xBF)?sep=[^\r\n]\r?\n/i', $data) === 1;
        $options = ['delimiter' => $declared ? '' : (string) $this->delimiter, 'enclosure' => $this->enclosure, 'convert' => 'data'] + $this->options();
        $book = Book::open($data, self::FORMAT, $options);
        $book->native->getSheet(0)->setTitle('Worksheet');
        $excel = PHPExcel::wrap($book);
        if (PHPExcel_Cell::engineType() !== '') {
            // Custom value binder: it is asked about every field.
            $sheet = $excel->getActiveSheet();
            foreach ($sheet->native()->getCells() as $coordinate) {
                $cell = $sheet->getCell($coordinate);
                if ($cell->getDataType() === PHPExcel_Cell_DataType::TYPE_STRING) {
                    $cell->setValue($cell->getValue());
                }
            }
        }

        return $excel;
    }

    public function listWorksheetNames($pFilename)
    {
        Files::read((string) $pFilename);

        return ['Worksheet'];
    }

    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        $sheet = $this->load($pFilename)->getActiveSheet();
        $offset = 0;
        if ($this->contiguous) {
            while ($objPHPExcel->getSheetCount() <= $this->sheetIndex) {
                $objPHPExcel->createSheet();
            }
            $offset = ($this->contiguousRow === -1 ? $objPHPExcel->getSheet($this->sheetIndex)->getHighestRow() : $this->contiguousRow) - 1;
            $this->contiguousRow = $offset + $sheet->getHighestRow() + 1;
        }

        return $this->copyValues($sheet, $objPHPExcel, $this->sheetIndex, $offset);
    }
}

/** Old formats without a newer version: the class names exist but the files are not opened. */
abstract class PHPExcel_Reader_Unsupported extends PHPExcel_Reader_Abstract
{
    public function canRead($pFilename)
    {
        return false;
    }

    public function loadString(string $data): PHPExcel
    {
        throw new PHPExcel_Reader_Exception(substr(strrchr(static::class, '_'), 1) . ' files are not supported; save the file as .xlsx or .ods first.');
    }

    public function listWorksheetNames($pFilename)
    {
        return $this->loadString('');
    }
}

/** @internal not supported */
class PHPExcel_Reader_SYLK extends PHPExcel_Reader_Unsupported implements PHPExcel_Reader_IReader
{
}

/** @internal not supported */
class PHPExcel_Reader_Gnumeric extends PHPExcel_Reader_Unsupported implements PHPExcel_Reader_IReader
{
}
