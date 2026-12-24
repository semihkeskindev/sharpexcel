<?php

/**
 * Chart. The data comes from cell ranges; type, titles, legend and position are passed to the engine.
 * Decorations of axes and gridlines (shadow, glow, line style) are stored but not written to the file.
 */
class PHPExcel_Chart
{
    /** @var string */
    private $name;

    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var PHPExcel_Chart_Title|null */
    private $title;

    /** @var PHPExcel_Chart_Legend|null */
    private $legend;

    /** @var PHPExcel_Chart_Title|null */
    private $xAxisLabel;

    /** @var PHPExcel_Chart_Title|null */
    private $yAxisLabel;

    /** @var PHPExcel_Chart_PlotArea|null */
    private $plotArea;

    /** @var bool */
    private $plotVisibleOnly;

    /** @var string */
    private $displayBlanksAs;

    /** @var PHPExcel_Chart_Axis|null */
    private $xAxis;

    /** @var PHPExcel_Chart_Axis|null */
    private $yAxis;

    /** @var PHPExcel_Chart_GridLines|null */
    private $majorGridlines;

    /** @var PHPExcel_Chart_GridLines|null */
    private $minorGridlines;

    /** @var array{cell: string, xOffset: int, yOffset: int} */
    private $topLeft = ['cell' => 'A1', 'xOffset' => 0, 'yOffset' => 0];

    /** @var array{cell: string, xOffset: int, yOffset: int} */
    private $bottomRight = ['cell' => 'A1', 'xOffset' => 10, 'yOffset' => 10];

    public function __construct(
        $name,
        ?PHPExcel_Chart_Title $title = null,
        ?PHPExcel_Chart_Legend $legend = null,
        ?PHPExcel_Chart_PlotArea $plotArea = null,
        $plotVisibleOnly = true,
        $displayBlanksAs = '0',
        ?PHPExcel_Chart_Title $xAxisLabel = null,
        ?PHPExcel_Chart_Title $yAxisLabel = null,
        ?PHPExcel_Chart_Axis $xAxis = null,
        ?PHPExcel_Chart_Axis $yAxis = null,
        ?PHPExcel_Chart_GridLines $majorGridlines = null,
        ?PHPExcel_Chart_GridLines $minorGridlines = null
    ) {
        $this->name = $name;
        $this->title = $title;
        $this->legend = $legend;
        $this->plotArea = $plotArea;
        $this->plotVisibleOnly = $plotVisibleOnly;
        $this->displayBlanksAs = $displayBlanksAs;
        $this->xAxisLabel = $xAxisLabel;
        $this->yAxisLabel = $yAxisLabel;
        $this->xAxis = $xAxis;
        $this->yAxis = $yAxis;
        $this->majorGridlines = $majorGridlines;
        $this->minorGridlines = $minorGridlines;
    }

    /** @internal */
    public static function wrap(array $values): self
    {
        $chart = new self($values['name']);
        $chart->import($values);

        return $chart;
    }

    /** @internal */
    public function import(array $values): void
    {
        $title = static function (string $text) {
            if ($text === '') {
                return null;
            }
            // A title read from a file is a list of rich text objects in PHPExcel.
            $caption = new PHPExcel_RichText();
            $caption->createText($text);

            return new PHPExcel_Chart_Title([$caption]);
        };
        $this->name = $values['name'];
        $this->title = $title($values['title']);
        $this->xAxisLabel = $title($values['xAxisTitle']);
        $this->yAxisLabel = $title($values['yAxisTitle']);
        $this->legend = $values['legend'] === 'none' ? null : new PHPExcel_Chart_Legend($values['legend']);
        if ($values['yAxisFormat'] !== '') {
            $this->getChartAxisY()->setAxisNumberProperties($values['yAxisFormat']);
        }
        $groups = [];
        foreach ($values['series'] as $series) {
            $groups[$series['type']][] = $series;
        }
        $plots = [];
        foreach ($groups as $type => $list) {
            $plots[] = PHPExcel_Chart_DataSeries::wrap($type, $list);
        }
        $layout = new PHPExcel_Chart_Layout();
        $layout->setShowVal($values['showValues']);
        $layout->setShowPercent($values['showPercent']);
        $this->plotArea = new PHPExcel_Chart_PlotArea($layout, $plots);
        $this->topLeft['cell'] = $values['topLeft'];
        $this->bottomRight['cell'] = $values['bottomRight'];
        if ($this->worksheet) {
            $this->setWorksheet($this->worksheet);
        }
    }

    /** @internal */
    public function export(): array
    {
        $series = $this->plotArea ? $this->plotArea->export() : [];
        if (!$series) {
            throw new PHPExcel_Writer_Exception("Chart '{$this->name}' has no data series.");
        }
        $layout = $this->plotArea->getLayout();
        $text = static function (?PHPExcel_Chart_Title $title) {
            return $title ? $title->getText() : '';
        };
        $chart = [
            'name' => (string) $this->name,
            'type' => $series[0]['type'],
            'title' => $text($this->title),
            'xAxisTitle' => $text($this->xAxisLabel),
            'yAxisTitle' => $text($this->yAxisLabel),
            'yAxisFormat' => $this->yAxis ? (string) $this->yAxis->customFormat() : '',
            'legend' => $this->legend ? (string) $this->legend->getPosition() : 'none',
            'showValues' => $layout && $layout->getShowVal(),
            'showPercent' => $layout && $layout->getShowPercent(),
            'series' => $series,
            'topLeft' => $this->topLeft['cell'],
        ];
        [$left, $top] = PHPExcel_Cell::rangeBoundaries($this->topLeft['cell'])[0];
        [$right, $bottom] = PHPExcel_Cell::rangeBoundaries($this->bottomRight['cell'])[0];
        if ($right <= $left || $bottom <= $top) {  // no corner given: eight columns, fifteen rows
            [$right, $bottom] = [$left + 8, $top + 15];
        }
        $chart['bottomRight'] = PHPExcel_Cell::stringFromColumnIndex($right - 1) . $bottom;

        return $chart;
    }

    public function getName()
    {
        return $this->name;
    }

    public function getWorksheet()
    {
        return $this->worksheet;
    }

    public function setWorksheet(?PHPExcel_Worksheet $pValue = null)
    {
        $this->worksheet = $pValue;
        if ($this->plotArea) {
            $this->plotArea->setWorkbook($pValue ? $pValue->getParent() : null);
        }

        return $this;
    }

    public function getTitle()
    {
        return $this->title;
    }

    public function setTitle(PHPExcel_Chart_Title $title)
    {
        $this->title = $title;

        return $this;
    }

    public function getLegend()
    {
        return $this->legend;
    }

    public function setLegend(PHPExcel_Chart_Legend $legend)
    {
        $this->legend = $legend;

        return $this;
    }

    public function getXAxisLabel()
    {
        return $this->xAxisLabel;
    }

    public function setXAxisLabel(PHPExcel_Chart_Title $label)
    {
        $this->xAxisLabel = $label;

        return $this;
    }

    public function getYAxisLabel()
    {
        return $this->yAxisLabel;
    }

    public function setYAxisLabel(PHPExcel_Chart_Title $label)
    {
        $this->yAxisLabel = $label;

        return $this;
    }

    public function getPlotArea()
    {
        return $this->plotArea;
    }

    public function getPlotVisibleOnly()
    {
        return $this->plotVisibleOnly;
    }

    public function setPlotVisibleOnly($plotVisibleOnly = true)
    {
        $this->plotVisibleOnly = $plotVisibleOnly;

        return $this;
    }

    public function getDisplayBlanksAs()
    {
        return $this->displayBlanksAs;
    }

    public function setDisplayBlanksAs($displayBlanksAs = '0')
    {
        $this->displayBlanksAs = $displayBlanksAs;

        return $this;
    }

    public function getChartAxisX()
    {
        return $this->xAxis ?? $this->xAxis = new PHPExcel_Chart_Axis();
    }

    public function getChartAxisY()
    {
        return $this->yAxis ?? $this->yAxis = new PHPExcel_Chart_Axis();
    }

    public function getMajorGridlines()
    {
        return $this->majorGridlines ?? $this->majorGridlines = new PHPExcel_Chart_GridLines();
    }

    public function getMinorGridlines()
    {
        return $this->minorGridlines ?? $this->minorGridlines = new PHPExcel_Chart_GridLines();
    }

    // --- Position: the chart starts at the top left corner of the first cell and ends at that of the second
    // ---

    public function setTopLeftPosition($cell, $xOffset = null, $yOffset = null)
    {
        $this->topLeft['cell'] = strtoupper($cell);

        return $this->setTopLeftOffset($xOffset, $yOffset);
    }

    public function getTopLeftPosition()
    {
        return $this->topLeft;
    }

    public function getTopLeftCell()
    {
        return $this->topLeft['cell'];
    }

    public function setTopLeftCell($cell)
    {
        $this->topLeft['cell'] = strtoupper($cell);

        return $this;
    }

    /** The offset within the cell is only stored. */
    public function setTopLeftOffset($xOffset = null, $yOffset = null)
    {
        $this->topLeft['xOffset'] = $xOffset ?? $this->topLeft['xOffset'];
        $this->topLeft['yOffset'] = $yOffset ?? $this->topLeft['yOffset'];

        return $this;
    }

    public function getTopLeftOffset()
    {
        return ['X' => $this->topLeft['xOffset'], 'Y' => $this->topLeft['yOffset']];
    }

    public function setTopLeftXOffset($xOffset)
    {
        return $this->setTopLeftOffset($xOffset);
    }

    public function getTopLeftXOffset()
    {
        return $this->topLeft['xOffset'];
    }

    public function setTopLeftYOffset($yOffset)
    {
        return $this->setTopLeftOffset(null, $yOffset);
    }

    public function getTopLeftYOffset()
    {
        return $this->topLeft['yOffset'];
    }

    public function setBottomRightPosition($cell, $xOffset = null, $yOffset = null)
    {
        $this->bottomRight['cell'] = strtoupper($cell);

        return $this->setBottomRightOffset($xOffset, $yOffset);
    }

    public function getBottomRightPosition()
    {
        return $this->bottomRight;
    }

    public function setBottomRightCell($cell)
    {
        $this->bottomRight['cell'] = strtoupper($cell);

        return $this;
    }

    public function getBottomRightCell()
    {
        return $this->bottomRight['cell'];
    }

    public function setBottomRightOffset($xOffset = null, $yOffset = null)
    {
        $this->bottomRight['xOffset'] = $xOffset ?? $this->bottomRight['xOffset'];
        $this->bottomRight['yOffset'] = $yOffset ?? $this->bottomRight['yOffset'];

        return $this;
    }

    public function getBottomRightOffset()
    {
        return ['X' => $this->bottomRight['xOffset'], 'Y' => $this->bottomRight['yOffset']];
    }

    public function setBottomRightXOffset($xOffset)
    {
        return $this->setBottomRightOffset($xOffset);
    }

    public function getBottomRightXOffset()
    {
        return $this->bottomRight['xOffset'];
    }

    public function setBottomRightYOffset($yOffset)
    {
        return $this->setBottomRightOffset(null, $yOffset);
    }

    public function getBottomRightYOffset()
    {
        return $this->bottomRight['yOffset'];
    }

    public function refresh()
    {
        if ($this->worksheet && $this->plotArea) {
            $this->plotArea->refresh($this->worksheet);
        }
    }

    /** Rendering the chart as a picture is not supported. */
    public function render($outputDestination = null)
    {
        return false;
    }
}

class PHPExcel_Chart_Title
{
    /** @var string|PHPExcel_RichText|array|null */
    private $caption;

    /** @var PHPExcel_Chart_Layout|null */
    private $layout;

    public function __construct($caption = null, ?PHPExcel_Chart_Layout $layout = null)
    {
        $this->caption = $caption;
        $this->layout = $layout;
    }

    public function getCaption()
    {
        return $this->caption;
    }

    public function setCaption($caption = null)
    {
        $this->caption = $caption;

        return $this;
    }

    public function getLayout()
    {
        return $this->layout;
    }

    /** Plain text of the title; rich text and lists of runs are joined. */
    public function getText(): string
    {
        $parts = is_array($this->caption) ? $this->caption : [$this->caption];

        return implode('', array_map(static function ($part) {
            return $part instanceof PHPExcel_RichText ? $part->getPlainText() : (string) $part;
        }, $parts));
    }
}

class PHPExcel_Chart_Legend
{
    const xlLegendPositionBottom = -4107;
    const xlLegendPositionCorner = 2;
    const xlLegendPositionCustom = -4161;
    const xlLegendPositionLeft = -4131;
    const xlLegendPositionRight = -4152;
    const xlLegendPositionTop = -4160;

    const POSITION_RIGHT = 'r';
    const POSITION_LEFT = 'l';
    const POSITION_BOTTOM = 'b';
    const POSITION_TOP = 't';
    const POSITION_TOPRIGHT = 'tr';

    private const POSITIONS = [
        self::xlLegendPositionBottom => self::POSITION_BOTTOM, self::xlLegendPositionCorner => self::POSITION_TOPRIGHT,
        self::xlLegendPositionCustom => '??', self::xlLegendPositionLeft => self::POSITION_LEFT,
        self::xlLegendPositionRight => self::POSITION_RIGHT, self::xlLegendPositionTop => self::POSITION_TOP,
    ];

    /** @var string */
    private $position = self::POSITION_RIGHT;

    /** @var bool */
    private $overlay;

    /** @var PHPExcel_Chart_Layout|null */
    private $layout;

    public function __construct($position = self::POSITION_RIGHT, ?PHPExcel_Chart_Layout $layout = null, $overlay = false)
    {
        $this->setPosition($position);
        $this->layout = $layout;
        $this->overlay = (bool) $overlay;
    }

    public function getPosition()
    {
        return $this->position;
    }

    /** @return bool true if the position is valid */
    public function setPosition($position = self::POSITION_RIGHT)
    {
        if ($position === '??' || !in_array($position, self::POSITIONS, true)) {
            return false;
        }
        $this->position = $position;

        return true;
    }

    public function getPositionXL()
    {
        return array_search($this->position, self::POSITIONS, true);
    }

    public function setPositionXL($positionXL = self::xlLegendPositionRight)
    {
        if ($positionXL === self::xlLegendPositionCustom) {
            return true;  // a custom layout is not a position of its own; the last position stays
        }

        return $this->setPosition(self::POSITIONS[$positionXL] ?? '??');
    }

    public function getOverlay()
    {
        return $this->overlay;
    }

    public function setOverlay($overlay = false)
    {
        if (!is_bool($overlay)) {
            return false;
        }
        $this->overlay = $overlay;

        return true;
    }

    public function getLayout()
    {
        return $this->layout;
    }
}

/** Position of the plot area, and data labels. Only showVal and showPercent are passed to the engine. */
class PHPExcel_Chart_Layout
{
    /** @var array */
    private $values;

    public function __construct($layout = [])
    {
        $this->values = array_intersect_key($layout, array_flip([
            'layoutTarget', 'xMode', 'yMode', 'x', 'y', 'w', 'h', 'showLegendKey', 'showVal', 'showCatName', 'showSerName', 'showPercent', 'showBubbleSize', 'showLeaderLines',
        ]));
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function getLayoutTarget()
    {
        return $this->values['layoutTarget'] ?? null;
    }

    public function setLayoutTarget($value)
    {
        return $this->set('layoutTarget', $value);
    }

    public function getXMode()
    {
        return $this->values['xMode'] ?? null;
    }

    public function setXMode($value)
    {
        return $this->set('xMode', $value);
    }

    public function getYMode()
    {
        return $this->values['yMode'] ?? null;
    }

    public function setYMode($value)
    {
        return $this->set('yMode', $value);
    }

    public function getXPosition()
    {
        return $this->values['x'] ?? null;
    }

    public function setXPosition($value)
    {
        return $this->set('x', $value);
    }

    public function getYPosition()
    {
        return $this->values['y'] ?? null;
    }

    public function setYPosition($value)
    {
        return $this->set('y', $value);
    }

    public function getWidth()
    {
        return $this->values['w'] ?? null;
    }

    public function setWidth($value)
    {
        return $this->set('w', $value);
    }

    public function getHeight()
    {
        return $this->values['h'] ?? null;
    }

    public function setHeight($value)
    {
        return $this->set('h', $value);
    }

    public function getShowLegendKey()
    {
        return $this->values['showLegendKey'] ?? null;
    }

    public function setShowLegendKey($value)
    {
        return $this->set('showLegendKey', $value);
    }

    public function getShowVal()
    {
        return $this->values['showVal'] ?? null;
    }

    public function setShowVal($value)
    {
        return $this->set('showVal', $value);
    }

    public function getShowCatName()
    {
        return $this->values['showCatName'] ?? null;
    }

    public function setShowCatName($value)
    {
        return $this->set('showCatName', $value);
    }

    public function getShowSerName()
    {
        return $this->values['showSerName'] ?? null;
    }

    public function setShowSerName($value)
    {
        return $this->set('showSerName', $value);
    }

    public function getShowPercent()
    {
        return $this->values['showPercent'] ?? null;
    }

    public function setShowPercent($value)
    {
        return $this->set('showPercent', $value);
    }

    public function getShowBubbleSize()
    {
        return $this->values['showBubbleSize'] ?? null;
    }

    public function setShowBubbleSize($value)
    {
        return $this->set('showBubbleSize', $value);
    }

    public function getShowLeaderLines()
    {
        return $this->values['showLeaderLines'] ?? null;
    }

    public function setShowLeaderLines($value)
    {
        return $this->set('showLeaderLines', $value);
    }
}

/** One or more plot groups; groups of different types make a combination chart. */
class PHPExcel_Chart_PlotArea
{
    /** @var PHPExcel_Chart_Layout|null */
    private $layout;

    /** @var PHPExcel_Chart_DataSeries[] */
    private $plotSeries;

    public function __construct(?PHPExcel_Chart_Layout $layout = null, $plotSeries = [])
    {
        $this->layout = $layout;
        $this->plotSeries = $plotSeries;
    }

    /** @internal */
    public function export(): array
    {
        return array_merge([], ...array_map(static function (PHPExcel_Chart_DataSeries $series) {
            return $series->export();
        }, array_values($this->plotSeries)));
    }

    /** @internal */
    public function setWorkbook(?PHPExcel $workbook): void
    {
        foreach ($this->plotSeries as $series) {
            $series->setWorkbook($workbook);
        }
    }

    public function getLayout()
    {
        return $this->layout;
    }

    public function getPlotGroupCount()
    {
        return count($this->plotSeries);
    }

    public function getPlotSeriesCount()
    {
        return array_sum(array_map(static function (PHPExcel_Chart_DataSeries $series) {
            return $series->getPlotSeriesCount();
        }, $this->plotSeries));
    }

    public function getPlotGroup()
    {
        return $this->plotSeries;
    }

    public function getPlotGroupByIndex($index)
    {
        return $this->plotSeries[$index];
    }

    public function setPlotSeries($plotSeries = [])
    {
        $this->plotSeries = $plotSeries;

        return $this;
    }

    public function refresh(PHPExcel_Worksheet $worksheet)
    {
        foreach ($this->plotSeries as $series) {
            $series->refresh($worksheet);
        }
    }
}

/** Series drawn with the same type. */
class PHPExcel_Chart_DataSeries
{
    const TYPE_BARCHART = 'barChart';
    const TYPE_BARCHART_3D = 'bar3DChart';
    const TYPE_LINECHART = 'lineChart';
    const TYPE_LINECHART_3D = 'line3DChart';
    const TYPE_AREACHART = 'areaChart';
    const TYPE_AREACHART_3D = 'area3DChart';
    const TYPE_PIECHART = 'pieChart';
    const TYPE_PIECHART_3D = 'pie3DChart';
    const TYPE_DOUGHTNUTCHART = 'doughnutChart';
    const TYPE_DONUTCHART = self::TYPE_DOUGHTNUTCHART;
    const TYPE_SCATTERCHART = 'scatterChart';
    const TYPE_SURFACECHART = 'surfaceChart';
    const TYPE_SURFACECHART_3D = 'surface3DChart';
    const TYPE_RADARCHART = 'radarChart';
    const TYPE_BUBBLECHART = 'bubbleChart';
    const TYPE_STOCKCHART = 'stockChart';
    const TYPE_CANDLECHART = self::TYPE_STOCKCHART;

    const GROUPING_CLUSTERED = 'clustered';
    const GROUPING_STACKED = 'stacked';
    const GROUPING_PERCENT_STACKED = 'percentStacked';
    const GROUPING_STANDARD = 'standard';

    const DIRECTION_BAR = 'bar';
    const DIRECTION_HORIZONTAL = self::DIRECTION_BAR;
    const DIRECTION_COL = 'col';
    const DIRECTION_COLUMN = self::DIRECTION_COL;
    const DIRECTION_VERTICAL = self::DIRECTION_COL;

    const STYLE_LINEMARKER = 'lineMarker';
    const STYLE_SMOOTHMARKER = 'smoothMarker';
    const STYLE_MARKER = 'marker';
    const STYLE_FILLED = 'filled';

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

/** Name, categories or values of a series: "Worksheet!$B$2:$B$5" */
class PHPExcel_Chart_DataSeriesValues
{
    const DATASERIES_TYPE_STRING = 'String';
    const DATASERIES_TYPE_NUMBER = 'Number';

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

abstract class PHPExcel_Chart_Properties
{
    const EXCEL_COLOR_TYPE_STANDARD = 'prstClr';
    const EXCEL_COLOR_TYPE_SCHEME = 'schemeClr';
    const EXCEL_COLOR_TYPE_ARGB = 'srgbClr';

    const AXIS_LABELS_LOW = 'low';
    const AXIS_LABELS_HIGH = 'high';
    const AXIS_LABELS_NEXT_TO = 'nextTo';
    const AXIS_LABELS_NONE = 'none';

    const TICK_MARK_NONE = 'none';
    const TICK_MARK_INSIDE = 'in';
    const TICK_MARK_OUTSIDE = 'out';
    const TICK_MARK_CROSS = 'cross';

    const HORIZONTAL_CROSSES_AUTOZERO = 'autoZero';
    const HORIZONTAL_CROSSES_MAXIMUM = 'max';

    const FORMAT_CODE_GENERAL = 'General';
    const FORMAT_CODE_NUMBER = '#,##0.00';
    const FORMAT_CODE_CURRENCY = '$#,##0.00';
    const FORMAT_CODE_ACCOUNTING = '_($* #,##0.00_);_($* (#,##0.00);_($* "-"??_);_(@_)';
    const FORMAT_CODE_DATE = 'm/d/yyyy';
    const FORMAT_CODE_TIME = '[$-F400]h:mm:ss AM/PM';
    const FORMAT_CODE_PERCENTAGE = '0.00%';
    const FORMAT_CODE_FRACTION = '# ?/?';
    const FORMAT_CODE_SCIENTIFIC = '0.00E+00';
    const FORMAT_CODE_TEXT = '@';
    const FORMAT_CODE_SPECIAL = '00000';

    const ORIENTATION_NORMAL = 'minMax';
    const ORIENTATION_REVERSED = 'maxMin';

    const LINE_STYLE_COMPOUND_SIMPLE = 'sng';
    const LINE_STYLE_COMPOUND_DOUBLE = 'dbl';
    const LINE_STYLE_COMPOUND_THICKTHIN = 'thickThin';
    const LINE_STYLE_COMPOUND_THINTHICK = 'thinThick';
    const LINE_STYLE_COMPOUND_TRIPLE = 'tri';
    const LINE_STYLE_DASH_SOLID = 'solid';
    const LINE_STYLE_DASH_ROUND_DOT = 'sysDot';
    const LINE_STYLE_DASH_SQUERE_DOT = 'sysDash';
    const LINE_STYPE_DASH_DASH = 'dash';
    const LINE_STYLE_DASH_DASH_DOT = 'dashDot';
    const LINE_STYLE_DASH_LONG_DASH = 'lgDash';
    const LINE_STYLE_DASH_LONG_DASH_DOT = 'lgDashDot';
    const LINE_STYLE_DASH_LONG_DASH_DOT_DOT = 'lgDashDotDot';
    const LINE_STYLE_CAP_SQUARE = 'sq';
    const LINE_STYLE_CAP_ROUND = 'rnd';
    const LINE_STYLE_CAP_FLAT = 'flat';
    const LINE_STYLE_JOIN_ROUND = 'bevel';
    const LINE_STYLE_JOIN_MITER = 'miter';
    const LINE_STYLE_JOIN_BEVEL = 'bevel';
    const LINE_STYLE_ARROW_TYPE_NOARROW = null;
    const LINE_STYLE_ARROW_TYPE_ARROW = 'triangle';
    const LINE_STYLE_ARROW_TYPE_OPEN = 'arrow';
    const LINE_STYLE_ARROW_TYPE_STEALTH = 'stealth';
    const LINE_STYLE_ARROW_TYPE_DIAMOND = 'diamond';
    const LINE_STYLE_ARROW_TYPE_OVAL = 'oval';
    const LINE_STYLE_ARROW_SIZE_1 = 1;
    const LINE_STYLE_ARROW_SIZE_2 = 2;
    const LINE_STYLE_ARROW_SIZE_3 = 3;
    const LINE_STYLE_ARROW_SIZE_4 = 4;
    const LINE_STYLE_ARROW_SIZE_5 = 5;
    const LINE_STYLE_ARROW_SIZE_6 = 6;
    const LINE_STYLE_ARROW_SIZE_7 = 7;
    const LINE_STYLE_ARROW_SIZE_8 = 8;
    const LINE_STYLE_ARROW_SIZE_9 = 9;

    const SHADOW_PRESETS_NOSHADOW = null;
    const SHADOW_PRESETS_OUTER_BOTTTOM_RIGHT = 1;
    const SHADOW_PRESETS_OUTER_BOTTOM = 2;
    const SHADOW_PRESETS_OUTER_BOTTOM_LEFT = 3;
    const SHADOW_PRESETS_OUTER_RIGHT = 4;
    const SHADOW_PRESETS_OUTER_CENTER = 5;
    const SHADOW_PRESETS_OUTER_LEFT = 6;
    const SHADOW_PRESETS_OUTER_TOP_RIGHT = 7;
    const SHADOW_PRESETS_OUTER_TOP = 8;
    const SHADOW_PRESETS_OUTER_TOP_LEFT = 9;
    const SHADOW_PRESETS_INNER_BOTTTOM_RIGHT = 10;
    const SHADOW_PRESETS_INNER_BOTTOM = 11;
    const SHADOW_PRESETS_INNER_BOTTOM_LEFT = 12;
    const SHADOW_PRESETS_INNER_RIGHT = 13;
    const SHADOW_PRESETS_INNER_CENTER = 14;
    const SHADOW_PRESETS_INNER_LEFT = 15;
    const SHADOW_PRESETS_INNER_TOP_RIGHT = 16;
    const SHADOW_PRESETS_INNER_TOP = 17;
    const SHADOW_PRESETS_INNER_TOP_LEFT = 18;
    const SHADOW_PRESETS_PERSPECTIVE_BELOW = 19;
    const SHADOW_PRESETS_PERSPECTIVE_UPPER_RIGHT = 20;
    const SHADOW_PRESETS_PERSPECTIVE_UPPER_LEFT = 21;
    const SHADOW_PRESETS_PERSPECTIVE_LOWER_RIGHT = 22;
    const SHADOW_PRESETS_PERSPECTIVE_LOWER_LEFT = 23;

    /** @var array<string, array> decorations that were set; only stored */
    protected $decoration = [];

    /** @return $this */
    protected function store(string $group, array $values)
    {
        $this->decoration[$group] = array_filter($values, static function ($value) {
            return $value !== null;
        }) + ($this->decoration[$group] ?? []);

        return $this;
    }

    /** @param string|string[] $elements "size" or ["color", "value"] */
    protected function stored(string $group, $elements)
    {
        $value = $this->decoration[$group] ?? [];
        foreach ((array) $elements as $element) {
            $value = $value[$element] ?? null;
        }

        return $value;
    }

    public function setLineStyleProperties($line_width = null, $compound_type = null, $dash_type = null, $cap_type = null, $join_type = null, $head_arrow_type = null, $head_arrow_size = null, $end_arrow_type = null, $end_arrow_size = null)
    {
        return $this->store('line', [
            'width' => $line_width, 'compound' => $compound_type, 'dash' => $dash_type, 'cap' => $cap_type, 'join' => $join_type,
            'arrow' => ['head' => ['type' => $head_arrow_type, 'size' => $head_arrow_size], 'end' => ['type' => $end_arrow_type, 'size' => $end_arrow_size]],
        ]);
    }

    public function getLineStyleProperty($elements)
    {
        return $this->stored('line', $elements);
    }

    public function setShadowProperties($sh_presets, $sh_color_value = null, $sh_color_type = null, $sh_color_alpha = null, $sh_blur = null, $sh_angle = null, $sh_distance = null)
    {
        return $this->store('shadow', [
            'presets' => $sh_presets, 'color' => ['value' => $sh_color_value, 'type' => $sh_color_type, 'alpha' => $sh_color_alpha],
            'blur' => $sh_blur, 'direction' => $sh_angle, 'distance' => $sh_distance,
        ]);
    }

    public function getShadowProperty($elements)
    {
        return $this->stored('shadow', $elements);
    }

    public function setGlowProperties($size, $color_value = null, $color_alpha = null, $color_type = null)
    {
        return $this->store('glow', ['size' => $size, 'color' => ['value' => $color_value, 'alpha' => $color_alpha, 'type' => $color_type]]);
    }

    public function getSoftEdgesSize()
    {
        return $this->stored('softEdges', 'size');
    }
}

/** Chart axis. Only the number format of the value axis is passed to the engine. */
class PHPExcel_Chart_Axis extends PHPExcel_Chart_Properties
{
    /** @var string|null */
    private $formatCode;

    /** @internal */
    public function customFormat(): ?string
    {
        return $this->formatCode;
    }

    public function setAxisNumberProperties($format_code)
    {
        $this->formatCode = (string) $format_code;
    }

    public function getAxisNumberFormat()
    {
        return $this->formatCode ?? self::FORMAT_CODE_GENERAL;
    }

    public function getAxisNumberSourceLinked()
    {
        return $this->formatCode === null ? '1' : '0';
    }

    public function setAxisOptionsProperties($axis_labels, $horizontal_crosses_value = null, $horizontal_crosses = null, $axis_orientation = null, $major_tmt = null, $minor_tmt = null, $minimum = null, $maximum = null, $major_unit = null, $minor_unit = null)
    {
        $this->store('options', [
            'axis_labels' => $axis_labels, 'horizontal_crosses_value' => $horizontal_crosses_value, 'horizontal_crosses' => $horizontal_crosses,
            'orientation' => $axis_orientation, 'major_tick_mark' => $major_tmt, 'minor_tick_mark' => $minor_tmt,
            'minimum' => $minimum, 'maximum' => $maximum, 'major_unit' => $major_unit, 'minor_unit' => $minor_unit,
        ]);
    }

    public function getAxisOptionsProperty($property)
    {
        return $this->stored('options', $property);
    }

    public function setAxisOrientation($orientation)
    {
        $this->store('options', ['orientation' => $orientation]);
    }

    public function setFillParameters($color, $alpha = 0, $type = self::EXCEL_COLOR_TYPE_ARGB)
    {
        $this->store('fill', ['value' => $color, 'alpha' => $alpha, 'type' => $type]);
    }

    public function getFillProperty($property)
    {
        return $this->stored('fill', $property);
    }

    public function setLineParameters($color, $alpha = 0, $type = self::EXCEL_COLOR_TYPE_ARGB)
    {
        $this->store('lineColor', ['value' => $color, 'alpha' => $alpha, 'type' => $type]);
    }

    public function getLineProperty($property)
    {
        return $this->stored('lineColor', $property);
    }

    public function getLineStyleArrowWidth($arrow)
    {
        return $this->stored('line', ['arrow', $arrow, 'size']);
    }

    public function getLineStyleArrowLength($arrow)
    {
        return $this->stored('line', ['arrow', $arrow, 'size']);
    }

    public function getGlowProperty($property)
    {
        return $this->stored('glow', $property);
    }

    public function setSoftEdges($size)
    {
        $this->store('softEdges', ['size' => $size]);
    }
}

/** Gridlines; their decorations are only stored. */
class PHPExcel_Chart_GridLines extends PHPExcel_Chart_Properties
{
    public function getObjectState()
    {
        return $this->decoration !== [];
    }

    public function setLineColorProperties($value, $alpha = 0, $type = self::EXCEL_COLOR_TYPE_STANDARD)
    {
        $this->store('lineColor', ['value' => $value, 'alpha' => $alpha, 'type' => $type]);
    }

    public function getLineColorProperty($parameter)
    {
        return $this->stored('lineColor', $parameter);
    }

    public function getGlowColor($property)
    {
        return $this->stored('glow', ['color', $property]);
    }

    public function getGlowSize()
    {
        return $this->stored('glow', 'size');
    }

    public function getLineStyleArrowParameters($arrow_selector, $property_selector)
    {
        return $this->stored('line', ['arrow', $arrow_selector, $property_selector]);
    }

    public function setSoftEdgesSize($size)
    {
        $this->store('softEdges', ['size' => $size]);
    }
}
