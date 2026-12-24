<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Files;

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
