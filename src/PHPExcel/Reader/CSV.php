<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Files;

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
