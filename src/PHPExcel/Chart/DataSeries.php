<?php

/** Series drawn with the same type. */
class PHPExcel_Chart_DataSeries
{
    public const TYPE_BARCHART = 'barChart';
    public const TYPE_BARCHART_3D = 'bar3DChart';
    public const TYPE_LINECHART = 'lineChart';
    public const TYPE_LINECHART_3D = 'line3DChart';
    public const TYPE_AREACHART = 'areaChart';
    public const TYPE_AREACHART_3D = 'area3DChart';
    public const TYPE_PIECHART = 'pieChart';
    public const TYPE_PIECHART_3D = 'pie3DChart';
    public const TYPE_DOUGHTNUTCHART = 'doughnutChart';
    public const TYPE_DONUTCHART = self::TYPE_DOUGHTNUTCHART;
    public const TYPE_SCATTERCHART = 'scatterChart';
    public const TYPE_SURFACECHART = 'surfaceChart';
    public const TYPE_SURFACECHART_3D = 'surface3DChart';
    public const TYPE_RADARCHART = 'radarChart';
    public const TYPE_BUBBLECHART = 'bubbleChart';
    public const TYPE_STOCKCHART = 'stockChart';
    public const TYPE_CANDLECHART = self::TYPE_STOCKCHART;

    public const GROUPING_CLUSTERED = 'clustered';
    public const GROUPING_STACKED = 'stacked';
    public const GROUPING_PERCENT_STACKED = 'percentStacked';
    public const GROUPING_STANDARD = 'standard';

    public const DIRECTION_BAR = 'bar';
    public const DIRECTION_HORIZONTAL = self::DIRECTION_BAR;
    public const DIRECTION_COL = 'col';
    public const DIRECTION_COLUMN = self::DIRECTION_COL;
    public const DIRECTION_VERTICAL = self::DIRECTION_COL;

    public const STYLE_LINEMARKER = 'lineMarker';
    public const STYLE_SMOOTHMARKER = 'smoothMarker';
    public const STYLE_MARKER = 'marker';
    public const STYLE_FILLED = 'filled';

    /** Type in the engine → [type, grouping, direction, style] */
    private const ENGINE_TYPES = [
        'column' => [self::TYPE_BARCHART, self::GROUPING_CLUSTERED, self::DIRECTION_COL, null],
        'columnStacked' => [self::TYPE_BARCHART, self::GROUPING_STACKED, self::DIRECTION_COL, null],
        'columnPercent' => [self::TYPE_BARCHART, self::GROUPING_PERCENT_STACKED, self::DIRECTION_COL, null],
        'bar' => [self::TYPE_BARCHART, self::GROUPING_CLUSTERED, self::DIRECTION_BAR, null],
        'barStacked' => [self::TYPE_BARCHART, self::GROUPING_STACKED, self::DIRECTION_BAR, null],
        'barPercent' => [self::TYPE_BARCHART, self::GROUPING_PERCENT_STACKED, self::DIRECTION_BAR, null],
        'line' => [self::TYPE_LINECHART, self::GROUPING_STANDARD, null, null],
        'lineMarkers' => [self::TYPE_LINECHART, self::GROUPING_STANDARD, null, self::STYLE_LINEMARKER],
        'lineStacked' => [self::TYPE_LINECHART, self::GROUPING_STACKED, null, null],
        'area' => [self::TYPE_AREACHART, self::GROUPING_STANDARD, null, null],
        'areaStacked' => [self::TYPE_AREACHART, self::GROUPING_STACKED, null, null],
        'areaPercent' => [self::TYPE_AREACHART, self::GROUPING_PERCENT_STACKED, null, null],
        'pie' => [self::TYPE_PIECHART, null, null, null],
        'doughnut' => [self::TYPE_DONUTCHART, null, null, null],
        'scatter' => [self::TYPE_SCATTERCHART, null, null, self::STYLE_MARKER],
        'scatterLines' => [self::TYPE_SCATTERCHART, null, null, self::STYLE_LINEMARKER],
        'scatterSmooth' => [self::TYPE_SCATTERCHART, null, null, self::STYLE_SMOOTHMARKER],
        'radar' => [self::TYPE_RADARCHART, null, null, self::STYLE_MARKER],
        'radarFilled' => [self::TYPE_RADARCHART, null, null, self::STYLE_FILLED],
        'stock' => [self::TYPE_STOCKCHART, null, null, null],
    ];

    /** @var string|null */
    private $plotType;

    /** @var string|null */
    private $plotGrouping;

    /** @var string|null */
    private $plotDirection;

    /** @var string|null */
    private $plotStyle;

    /** @var int[] plot order → key of the series */
    private $plotOrder;

    /** @var PHPExcel_Chart_DataSeriesValues[] */
    private $plotLabel;

    /** @var PHPExcel_Chart_DataSeriesValues[] */
    private $plotCategory;

    /** @var PHPExcel_Chart_DataSeriesValues[] */
    private $plotValues;

    /** @var bool|null */
    private $smoothLine;

    /** @var string[] series colors read from the file */
    private $colors = [];

    public function __construct($plotType = null, $plotGrouping = null, $plotOrder = [], $plotLabel = [], $plotCategory = [], $plotValues = [], $plotDirection = null, $smoothLine = null, $plotStyle = null)
    {
        $this->plotType = $plotType;
        $this->plotGrouping = $plotGrouping;
        $this->plotOrder = $plotOrder ?? [];
        $this->plotValues = $plotValues ?? [];
        $this->plotLabel = $plotLabel ?? [];
        $this->plotCategory = $plotCategory ?? [];
        $this->plotDirection = $plotDirection ?? self::DIRECTION_COL;
        $this->smoothLine = $smoothLine;
        $this->plotStyle = $plotStyle;
    }

    /** @internal @param array $list series in the engine */
    public static function wrap(string $type, array $list): self
    {
        [$plotType, $grouping, $direction, $style] = self::ENGINE_TYPES[$type];
        $labels = $categories = $values = $colors = [];
        foreach ($list as $i => $series) {
            $labels[$i] = PHPExcel_Chart_DataSeriesValues::reference(PHPExcel_Chart_DataSeriesValues::DATASERIES_TYPE_STRING, $series['name']);
            if ($series['categories'] !== '') {
                $categories[$i] = PHPExcel_Chart_DataSeriesValues::reference(PHPExcel_Chart_DataSeriesValues::DATASERIES_TYPE_STRING, $series['categories']);
            }
            $values[$i] = PHPExcel_Chart_DataSeriesValues::reference(PHPExcel_Chart_DataSeriesValues::DATASERIES_TYPE_NUMBER, $series['values']);
            if ($series['color'] !== null) {
                $colors[$i] = $series['color'];
            }
        }
        $group = new self($plotType, $grouping, array_keys($list), $labels, $categories, $values, $direction, $style === self::STYLE_SMOOTHMARKER, $style);
        $group->colors = $colors;

        return $group;
    }

    private function engineType(): string
    {
        $type = str_replace('3D', '', (string) $this->plotType);
        $stacked = $this->plotGrouping === self::GROUPING_STACKED ? 'Stacked' : ($this->plotGrouping === self::GROUPING_PERCENT_STACKED ? 'Percent' : '');
        switch ($type) {
            case self::TYPE_BARCHART:
                return ($this->plotDirection === self::DIRECTION_BAR ? 'bar' : 'column') . $stacked;
            case self::TYPE_AREACHART:
                return 'area' . $stacked;
            case self::TYPE_LINECHART:
                if ($stacked !== '') {
                    return 'lineStacked';
                }
                foreach ($this->plotValues as $values) {
                    if ($values->getPointMarker() !== 'none') {
                        return 'lineMarkers';
                    }
                }

                return 'line';
            case self::TYPE_SCATTERCHART:
                return $this->smoothLine || $this->plotStyle === self::STYLE_SMOOTHMARKER ? 'scatterSmooth' : ($this->plotStyle === self::STYLE_MARKER ? 'scatter' : 'scatterLines');
            case self::TYPE_RADARCHART:
                return $this->plotStyle === self::STYLE_FILLED ? 'radarFilled' : 'radar';
            case self::TYPE_PIECHART:
                return 'pie';
            case self::TYPE_DONUTCHART:
                return 'doughnut';
            case self::TYPE_STOCKCHART:
                return 'stock';
        }
        throw new PHPExcel_Writer_Exception("Chart type is not supported: '{$this->plotType}'");
    }

    /** @internal */
    public function export(): array
    {
        $type = $this->engineType();
        $list = [];
        foreach ($this->plotOrder ?: array_keys($this->plotValues) as $i) {
            if (!isset($this->plotValues[$i])) {
                continue;
            }
            $source = (string) $this->plotValues[$i]->getDataSource();
            if ($source === '') {
                throw new PHPExcel_Writer_Exception('Chart series need a cell range such as Worksheet!$B$2:$B$5.');
            }
            $list[] = [
                'name' => isset($this->plotLabel[$i]) ? $this->plotLabel[$i]->getSourceOrText() : '',
                'categories' => isset($this->plotCategory[$i]) ? (string) $this->plotCategory[$i]->getDataSource() : (isset($this->plotCategory[0]) ? (string) $this->plotCategory[0]->getDataSource() : ''),
                'values' => $source,
                'color' => $this->colors[$i] ?? null,
                'type' => $type,
            ];
        }

        return $list;
    }

    /** @internal */
    public function setWorkbook(?PHPExcel $workbook): void
    {
        foreach ([$this->plotLabel, $this->plotCategory, $this->plotValues] as $list) {
            foreach ($list as $values) {
                if ($values instanceof PHPExcel_Chart_DataSeriesValues) {
                    $values->setWorkbook($workbook);
                }
            }
        }
    }

    public function getPlotType()
    {
        return $this->plotType;
    }

    public function setPlotType($plotType = '')
    {
        $this->plotType = $plotType;

        return $this;
    }

    public function getPlotGrouping()
    {
        return $this->plotGrouping;
    }

    public function setPlotGrouping($groupingType = null)
    {
        $this->plotGrouping = $groupingType;

        return $this;
    }

    public function getPlotDirection()
    {
        return $this->plotDirection;
    }

    public function setPlotDirection($plotDirection = null)
    {
        $this->plotDirection = $plotDirection;

        return $this;
    }

    public function getPlotOrder()
    {
        return $this->plotOrder;
    }

    public function getPlotLabels()
    {
        return $this->plotLabel;
    }

    public function getPlotLabelByIndex($index)
    {
        return self::byIndex($this->plotLabel, $index);
    }

    public function getPlotCategories()
    {
        return $this->plotCategory;
    }

    public function getPlotCategoryByIndex($index)
    {
        return self::byIndex($this->plotCategory, $index);
    }

    public function getPlotStyle()
    {
        return $this->plotStyle;
    }

    public function setPlotStyle($plotStyle = null)
    {
        $this->plotStyle = $plotStyle;

        return $this;
    }

    public function getPlotValues()
    {
        return $this->plotValues;
    }

    public function getPlotValuesByIndex($index)
    {
        return self::byIndex($this->plotValues, $index);
    }

    private static function byIndex(array $list, $index)
    {
        return $list[$index] ?? (array_values($list)[$index] ?? false);
    }

    public function getPlotSeriesCount()
    {
        return count($this->plotValues);
    }

    public function getSmoothLine()
    {
        return $this->smoothLine;
    }

    public function setSmoothLine($smoothLine = true)
    {
        $this->smoothLine = $smoothLine;

        return $this;
    }

    public function refresh(PHPExcel_Worksheet $worksheet)
    {
        foreach ([$this->plotLabel, $this->plotCategory, $this->plotValues] as $list) {
            foreach ($list as $values) {
                if ($values instanceof PHPExcel_Chart_DataSeriesValues) {
                    $values->refresh($worksheet);
                }
            }
        }
    }
}
