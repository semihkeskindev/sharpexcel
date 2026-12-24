<?php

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
        return $this->plotSeries[$index] ?? null;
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
