<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Chart;
use PHPExcel_Chart_DataSeries as Series;
use PHPExcel_Chart_DataSeriesValues as Values;
use PHPExcel_Chart_Exception;
use PHPExcel_Chart_Layout;
use PHPExcel_Chart_Legend;
use PHPExcel_Chart_PlotArea;
use PHPExcel_Chart_Title;
use PHPExcel_IOFactory;
use PHPExcel_Worksheet;
use SharpExcel\Tests\TestCase;

final class ChartTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet()->setTitle('Data')->fromArray([
            ['', 'Tea', 'Coffee', 'Juice', 'Water'], ['Jan', 1, 5, 3, 4], ['Feb', 2, 6, 3, 5], ['Mar', 4, 7, 2, 3],
        ], null, 'A1', true);
    }

    /** A chart with one series for each of the first columns of the sheet. */
    private static function chart(string $type, ?string $grouping = null, int $count = 2, ?string $direction = null, ?string $style = null): PHPExcel_Chart
    {
        $labels = $categories = $values = [];
        for ($i = 0; $i < $count; ++$i) {
            $column = chr(66 + $i);
            $labels[] = new Values('String', "Data!\${$column}\$1", null, 1);
            $categories[] = new Values('String', 'Data!$A$2:$A$4', null, 3);
            $values[] = new Values('Number', "Data!\${$column}\$2:\${$column}\$4", null, 3);
        }
        $series = new Series($type, $grouping, range(0, $count - 1), $labels, $categories, $values, $direction, false, $style);
        $chart = new PHPExcel_Chart('chart', new PHPExcel_Chart_Title('Drinks'), new PHPExcel_Chart_Legend(), new PHPExcel_Chart_PlotArea(null, [$series]));

        return $chart->setTopLeftPosition('F2')->setBottomRightPosition('M20');
    }

    private function savedAndLoaded(PHPExcel_Chart $chart): PHPExcel_Chart
    {
        $sheet = self::sheet();
        $sheet->addChart($chart);
        $file = $this->temporary('chart.xlsx');
        PHPExcel_IOFactory::createWriter($sheet->getParent(), 'Excel2007')->setIncludeCharts(true)->save($file);
        $loaded = PHPExcel_IOFactory::createReader('Excel2007')->setIncludeCharts(true)->load($file)->getSheetByName('Data');
        self::assertLike(1, $loaded->getChartCount());

        return $loaded->getChartByIndex(0);
    }

    public function testTypesOfCharts(): void
    {
        foreach ([
            [Series::TYPE_BARCHART, Series::GROUPING_CLUSTERED, 2, Series::DIRECTION_COL], [Series::TYPE_BARCHART, Series::GROUPING_STACKED, 2, Series::DIRECTION_COL],
            [Series::TYPE_BARCHART, Series::GROUPING_PERCENT_STACKED, 2, Series::DIRECTION_COL], [Series::TYPE_BARCHART, Series::GROUPING_CLUSTERED, 2, Series::DIRECTION_BAR],
            [Series::TYPE_BARCHART, Series::GROUPING_STACKED, 2, Series::DIRECTION_BAR], [Series::TYPE_BARCHART, Series::GROUPING_PERCENT_STACKED, 2, Series::DIRECTION_BAR],
            [Series::TYPE_LINECHART, Series::GROUPING_STANDARD, 2], [Series::TYPE_LINECHART, Series::GROUPING_STACKED, 2],
            [Series::TYPE_AREACHART, Series::GROUPING_STANDARD, 2], [Series::TYPE_AREACHART, Series::GROUPING_STACKED, 2], [Series::TYPE_AREACHART, Series::GROUPING_PERCENT_STACKED, 2],
            [Series::TYPE_PIECHART, null, 1], [Series::TYPE_DONUTCHART, null, 1], [Series::TYPE_SCATTERCHART, null, 2], [Series::TYPE_RADARCHART, null, 2, null, Series::STYLE_FILLED],
            [Series::TYPE_STOCKCHART, null, 3],
        ] as $case) {
            $chart = $this->savedAndLoaded(self::chart($case[0], $case[1], $case[2], $case[3] ?? null, $case[4] ?? null));
            $name = json_encode($case);
            self::assertLike(1, $chart->getPlotArea()->getPlotGroupCount(), $name);
            $series = $chart->getPlotArea()->getPlotGroupByIndex(0);
            self::assertSame($case[0], $series->getPlotType(), $name);
            self::assertLike($case[2], $series->getPlotSeriesCount(), $name);
            if ($case[1] !== null && $case[0] !== Series::TYPE_LINECHART) {
                self::assertSame($case[1], $series->getPlotGrouping(), $name);
            }
            if (isset($case[3])) {
                self::assertSame($case[3], $series->getPlotDirection(), $name);
            }
            self::assertSame('Data!$B$2:$B$4', str_replace("'", '', array_values($series->getPlotValues())[0]->getDataSource()), $name);
        }
    }

    public function testTitlesLegendAndPosition(): void
    {
        $chart = self::chart(Series::TYPE_BARCHART, Series::GROUPING_CLUSTERED);
        self::assertSame(['chart', 'Drinks', true, 0], [$chart->getName(), $chart->getTitle()->getCaption(), $chart->getPlotVisibleOnly(), (int) $chart->getDisplayBlanksAs()]);
        $chart->setTitle(new PHPExcel_Chart_Title('New'))->setLegend(new PHPExcel_Chart_Legend(PHPExcel_Chart_Legend::POSITION_BOTTOM, null, true))
            ->setXAxisLabel(new PHPExcel_Chart_Title('Month'))->setYAxisLabel(new PHPExcel_Chart_Title('Cups'))->setPlotVisibleOnly(false)->setDisplayBlanksAs('gap');
        self::assertSame(['New', 'b', 'Month', 'Cups', false, 'gap'], [
            $chart->getTitle()->getCaption(), $chart->getLegend()->getPosition(), $chart->getXAxisLabel()->getCaption(), $chart->getYAxisLabel()->getCaption(),
            $chart->getPlotVisibleOnly(), $chart->getDisplayBlanksAs(),
        ]);
        $chart->getTitle()->setCaption('Newer');
        self::assertSame('Newer', $chart->getTitle()->getCaption());
        self::assertNull($chart->getTitle()->getLayout());

        $chart->setTopLeftPosition('C3', 5, 6)->setBottomRightPosition('J9', 7, 8);
        self::assertLike([['cell' => 'C3', 'xOffset' => 5, 'yOffset' => 6], ['cell' => 'J9', 'xOffset' => 7, 'yOffset' => 8]], [$chart->getTopLeftPosition(), $chart->getBottomRightPosition()]);
        $chart->setTopLeftCell('D4')->setTopLeftXOffset(1)->setTopLeftYOffset(2)->setBottomRightCell('K10')->setBottomRightXOffset(3)->setBottomRightYOffset(4);
        self::assertLike(['D4', 1, 2, 'K10', 3, 4], [
            $chart->getTopLeftCell(), $chart->getTopLeftXOffset(), $chart->getTopLeftYOffset(), $chart->getBottomRightCell(), $chart->getBottomRightXOffset(), $chart->getBottomRightYOffset(),
        ]);
        $chart->setTopLeftOffset(9, 10)->setBottomRightOffset(11, 12);
        self::assertLike([['X' => 9, 'Y' => 10], ['X' => 11, 'Y' => 12]], [$chart->getTopLeftOffset(), $chart->getBottomRightOffset()]);

        $loaded = $this->savedAndLoaded($chart);
        self::assertSame(['b', 'D4', 'K10'], [$loaded->getLegend()->getPosition(), $loaded->getTopLeftPosition()['cell'], $loaded->getBottomRightPosition()['cell']]);
        self::assertStringContainsString('Newer', self::caption($loaded->getTitle()));
        self::assertStringContainsString('Month', self::caption($loaded->getXAxisLabel()));
        self::assertStringContainsString('Cups', self::caption($loaded->getYAxisLabel()));
    }

    /** A caption read from a file consists of rich text. */
    private static function caption(PHPExcel_Chart_Title $title): string
    {
        $text = '';
        foreach ((array) (is_object($title->getCaption()) ? [$title->getCaption()] : $title->getCaption()) as $part) {
            $text .= is_object($part) ? $part->getPlainText() : $part;
        }

        return $text;
    }

    public function testLegend(): void
    {
        $legend = new PHPExcel_Chart_Legend();
        self::assertSame(['r', false, null], [$legend->getPosition(), $legend->getOverlay(), $legend->getLayout()]);
        self::assertTrue($legend->setPosition(PHPExcel_Chart_Legend::POSITION_TOP));
        self::assertFalse($legend->setPosition('somewhere'));
        self::assertSame(['t', PHPExcel_Chart_Legend::xlLegendPositionTop], [$legend->getPosition(), $legend->getPositionXL()]);
        self::assertTrue($legend->setPositionXL(PHPExcel_Chart_Legend::xlLegendPositionLeft));
        self::assertFalse($legend->setPositionXL(5));
        self::assertSame('l', $legend->getPosition());
        self::assertTrue($legend->setOverlay(true));
        self::assertFalse($legend->setOverlay('yes'));
        self::assertTrue($legend->getOverlay());
    }

    public function testLayout(): void
    {
        $layout = new PHPExcel_Chart_Layout(['layoutTarget' => 'inner', 'xMode' => 'edge', 'yMode' => 'edge', 'x' => 0.1, 'y' => 0.2, 'w' => 0.3, 'h' => 0.4]);
        self::assertLike(['inner', 'edge', 'edge', 0.1, 0.2, 0.3, 0.4], [
            $layout->getLayoutTarget(), $layout->getXMode(), $layout->getYMode(), $layout->getXPosition(), $layout->getYPosition(), $layout->getWidth(), $layout->getHeight(),
        ]);
        foreach (['LayoutTarget' => 'outer', 'XMode' => 'factor', 'YMode' => 'factor', 'XPosition' => 1.5, 'YPosition' => 2.5, 'Width' => 3.5, 'Height' => 4.5] as $name => $value) {
            self::assertLike($value, $layout->{"set$name"}($value)->{"get$name"}(), $name);
        }
        foreach (['ShowLegendKey', 'ShowVal', 'ShowCatName', 'ShowSerName', 'ShowPercent', 'ShowBubbleSize', 'ShowLeaderLines'] as $name) {
            self::assertNull($layout->{"get$name"}(), $name);
            self::assertTrue($layout->{"set$name"}(true)->{"get$name"}(), $name);
        }
        $area = new PHPExcel_Chart_PlotArea($layout, []);
        self::assertSame($layout, $area->getLayout());
        self::assertLike(0, $area->getPlotSeriesCount());
    }

    public function testDataLabelsSurviveSaving(): void
    {
        $chart = self::chart(Series::TYPE_PIECHART, null, 1);
        $layout = new PHPExcel_Chart_Layout();
        $layout->setShowVal(true)->setShowPercent(true);
        $chart = new PHPExcel_Chart('chart', null, null, new PHPExcel_Chart_PlotArea($layout, $chart->getPlotArea()->getPlotGroup()));
        $loaded = $this->savedAndLoaded($chart->setTopLeftPosition('F2')->setBottomRightPosition('M20'));
        self::assertTrue((bool) $loaded->getPlotArea()->getLayout()->getShowVal());
        self::assertTrue((bool) $loaded->getPlotArea()->getLayout()->getShowPercent());
    }

    public function testDataSeries(): void
    {
        $series = self::chart(Series::TYPE_LINECHART, Series::GROUPING_STANDARD)->getPlotArea()->getPlotGroupByIndex(0);
        self::assertSame(['lineChart', 'standard', 'col', [0, 1], false], [
            $series->getPlotType(), $series->getPlotGrouping(), $series->getPlotDirection(), $series->getPlotOrder(), $series->getSmoothLine(),
        ]);
        self::assertSame('Data!$B$1', $series->getPlotLabelByIndex(0)->getDataSource());
        self::assertSame('Data!$C$2:$C$4', $series->getPlotValuesByIndex(1)->getDataSource());
        self::assertSame('Data!$A$2:$A$4', $series->getPlotCategoryByIndex(0)->getDataSource());
        self::assertFalse($series->getPlotValuesByIndex(7));
        self::assertSame([2, 2, 2], [count($series->getPlotLabels()), count($series->getPlotCategories()), count($series->getPlotValues())]);
        $series->setPlotType(Series::TYPE_BARCHART)->setPlotGrouping(Series::GROUPING_STACKED)->setPlotDirection(Series::DIRECTION_BAR)->setPlotStyle('x')->setSmoothLine(true);
        self::assertSame(['barChart', 'stacked', 'bar', 'x', true], [
            $series->getPlotType(), $series->getPlotGrouping(), $series->getPlotDirection(), $series->getPlotStyle(), $series->getSmoothLine(),
        ]);
        $area = new PHPExcel_Chart_PlotArea(null, [$series]);
        self::assertLike([1, 2], [$area->getPlotGroupCount(), $area->getPlotSeriesCount()]);
        self::assertSame([$series], $area->getPlotGroup());
        self::assertLike(0, $area->setPlotSeries([])->getPlotGroupCount());
    }

    public function testDataSeriesValues(): void
    {
        $sheet = self::sheet();
        $values = new Values('Number', 'Data!$B$2:$B$4', '0.0', 3, [], 'circle');
        self::assertLike(['Number', 'Data!$B$2:$B$4', '0.0', 3, 'circle'], [
            $values->getDataType(), $values->getDataSource(), $values->getFormatCode(), $values->getPointCount(), $values->getPointMarker(),
        ]);
        $values->refresh($sheet);
        self::assertLike([1, 2, 4], $values->getDataValues());
        self::assertLike([1, 2, 4], $values->getDataValue());
        self::assertFalse($values->isMultiLevelSeries());
        $values->setDataType('String')->setPointMarker('none')->setFormatCode('0')->setDataSource('Data!$C$2', false);
        self::assertSame(['String', 'none', '0', 'Data!$C$2'], [$values->getDataType(), $values->getPointMarker(), $values->getFormatCode(), $values->getDataSource()]);
        $values->setDataValues([5]);
        self::assertLike([[5], 5], [$values->getDataValues(), $values->getDataValue()]);
        self::assertThrows(PHPExcel_Chart_Exception::class, static function () use ($values) {
            $values->setDataType('Colour');
        }, 'Invalid datatype for chart data series values');
        $levels = new Values('String', null, null, 2, [['a', 'b'], ['c', 'd']]);
        self::assertTrue($levels->isMultiLevelSeries());
        self::assertLike(2, $levels->multiLevelCount());
    }

    public function testChartsOfASheet(): void
    {
        $sheet = self::sheet();
        self::assertFalse($sheet->getChartByIndex(0));
        self::assertFalse($sheet->getChartByName('chart'));
        $sheet->addChart($first = self::chart(Series::TYPE_LINECHART));
        $sheet->addChart($second = new PHPExcel_Chart('second'));
        self::assertLike(2, $sheet->getChartCount());
        self::assertSame([$first, $second, $second, false], [$sheet->getChartByIndex(0), $sheet->getChartByIndex(1), $sheet->getChartByIndex(null), $sheet->getChartByIndex(5)]);
        self::assertSame([$second, false], [$sheet->getChartByName('second'), $sheet->getChartByName('third')]);
        self::assertSame(['chart', 'second'], $sheet->getChartNames());
        self::assertSame($sheet, $first->getWorksheet());
        $first->refresh();
        self::assertLike([1, 2, 4], $first->getPlotArea()->getPlotGroupByIndex(0)->getPlotValuesByIndex(0)->getDataValues());
        self::assertSame([$first, $second], $sheet->getChartCollection()->getArrayCopy());
        self::assertFalse($first->render());
    }
}
