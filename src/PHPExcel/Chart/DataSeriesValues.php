<?php

/** Name, categories or values of a series: "Worksheet!$B$2:$B$5" */
class PHPExcel_Chart_DataSeriesValues
{
    public const DATASERIES_TYPE_STRING = 'String';
    public const DATASERIES_TYPE_NUMBER = 'Number';

    /** @var string */
    private $dataType;

    /** @var string|null */
    private $dataSource;

    /** @var string|null */
    private $formatCode;

    /** @var string|null */
    private $pointMarker;

    /** @var int */
    private $pointCount;

    /** @var array|null null: read from the cells on demand */
    private $dataValues;

    /** @var PHPExcel|null */
    private $workbook;

    public function __construct($dataType = self::DATASERIES_TYPE_NUMBER, $dataSource = null, $formatCode = null, $pointCount = 0, $dataValues = [], $marker = null)
    {
        $this->setDataType($dataType);
        $this->dataSource = $dataSource;
        $this->formatCode = $formatCode;
        $this->pointCount = $pointCount;
        $this->dataValues = $dataValues;
        $this->pointMarker = $marker;
    }

    /** @internal cell reference or plain text */
    public static function reference(string $dataType, string $source): self
    {
        if (strpos($source, '!') === false) {
            return new self($dataType, null, null, 1, [$source]);
        }
        $range = str_replace('$', '', PHPExcel_Worksheet::extractSheetTitle($source));
        $count = preg_match('/^[A-Z]+\d+(:[A-Z]+\d+)?$/D', $range) ? array_product(PHPExcel_Cell::rangeDimension($range)) : 0;
        $values = new self($dataType, $source, null, $count);
        $values->dataValues = null;

        return $values;
    }

    /** @internal */
    public function setWorkbook(?PHPExcel $workbook): void
    {
        $this->workbook = $workbook;
    }

    /** @internal */
    public function getSourceOrText(): string
    {
        return (string) ($this->dataSource ?? ($this->dataValues[0] ?? ''));
    }

    public function getDataType()
    {
        return $this->dataType;
    }

    public function setDataType($dataType = self::DATASERIES_TYPE_NUMBER)
    {
        if (!in_array($dataType, [self::DATASERIES_TYPE_STRING, self::DATASERIES_TYPE_NUMBER], true)) {
            throw new PHPExcel_Chart_Exception('Invalid datatype for chart data series values');
        }
        $this->dataType = $dataType;

        return $this;
    }

    public function getDataSource()
    {
        return $this->dataSource;
    }

    public function setDataSource($dataSource = null, $refreshDataValues = true)
    {
        $this->dataSource = $dataSource;
        if ($refreshDataValues) {
            $this->dataValues = null;
        }

        return $this;
    }

    public function getPointMarker()
    {
        return $this->pointMarker;
    }

    public function setPointMarker($marker = null)
    {
        $this->pointMarker = $marker;

        return $this;
    }

    public function getFormatCode()
    {
        return $this->formatCode;
    }

    public function setFormatCode($formatCode = null)
    {
        $this->formatCode = $formatCode;

        return $this;
    }

    public function getPointCount()
    {
        return $this->pointCount;
    }

    public function isMultiLevelSeries()
    {
        $values = $this->getDataValues();

        return $values ? is_array(reset($values)) : null;
    }

    public function multiLevelCount()
    {
        $levels = array_map(static function ($value) {
            return is_array($value) ? count($value) : 0;
        }, $this->getDataValues());

        return $levels ? max($levels) : 0;
    }

    public function getDataValues()
    {
        if ($this->dataValues === null) {
            $this->dataValues = $this->readCells($this->workbook);
        }

        return $this->dataValues;
    }

    public function getDataValue()
    {
        $values = $this->getDataValues();

        return count($values) === 1 ? reset($values) : ($values ?: null);
    }

    public function setDataValues($dataValues = [], $refreshDataSource = true)
    {
        $this->dataValues = is_array($dataValues) ? $dataValues : [$dataValues];
        $this->pointCount = count($this->dataValues);

        return $this;
    }

    public function refresh(PHPExcel_Worksheet $worksheet, $flatten = true)
    {
        if ($this->dataSource !== null) {
            $this->dataValues = $this->readCells($worksheet->getParent());
            $this->pointCount = count($this->dataValues);
        }
    }

    private function readCells(?PHPExcel $workbook): array
    {
        [$title, $range] = PHPExcel_Worksheet::extractSheetTitle((string) $this->dataSource, true);
        $sheet = $workbook ? $workbook->getSheetByName($title) : null;

        return $sheet ? array_merge([], ...$sheet->rangeToArray($range, null, true, false)) : [];
    }
}
