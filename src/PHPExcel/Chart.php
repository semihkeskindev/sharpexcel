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
        $this->topLeft['cell'] = strtoupper((string) $cell);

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
        $this->topLeft['cell'] = strtoupper((string) $cell);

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
        $this->bottomRight['cell'] = strtoupper((string) $cell);

        return $this->setBottomRightOffset($xOffset, $yOffset);
    }

    public function getBottomRightPosition()
    {
        return $this->bottomRight;
    }

    public function setBottomRightCell($cell)
    {
        $this->bottomRight['cell'] = strtoupper((string) $cell);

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
