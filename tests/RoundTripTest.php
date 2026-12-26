<?php

namespace SharpExcel\Tests;

use PHPExcel;
use PHPExcel_Cell_DataValidation;
use PHPExcel_Chart;
use PHPExcel_Chart_Axis;
use PHPExcel_Chart_DataSeries;
use PHPExcel_Chart_DataSeriesValues;
use PHPExcel_Chart_Layout;
use PHPExcel_Chart_Legend;
use PHPExcel_Chart_PlotArea;
use PHPExcel_Chart_Title;
use PHPExcel_DocumentProperties;
use PHPExcel_IOFactory;
use PHPExcel_NamedRange;
use PHPExcel_Style_Conditional;
use PHPExcel_Worksheet;
use PHPExcel_Worksheet_AutoFilter;
use PHPExcel_Worksheet_AutoFilter_Column as FilterColumn;
use PHPExcel_Worksheet_AutoFilter_Column_Rule as Rule;
use PHPExcel_Worksheet_PageSetup;

/** Everything that is set on a workbook is still there after it was written to a file and read again. */
final class RoundTripTest extends TestCase
{
    /** @return PHPExcel_Worksheet[] the first sheet as it is read from .xlsx and .xls */
    private static function reread(PHPExcel $workbook): array
    {
        $sheets = [];
        foreach (['Excel2007', 'Excel5'] as $type) {
            $sheets[$type] = PHPExcel_IOFactory::createReader($type)->setIncludeCharts(true)->loadString($workbook->toString($type))->getSheet(0);
        }

        return $sheets;
    }

    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet()->setTitle('Data')->fromArray([
            ['Name', 'Amount', 'Date', 'Kind', 'Rank'], ['a', 5, 45658, 'x', 1], ['b', 50, 45689, 'y', 2], ['c', 500, 46015, null, 3], ['d', 7, 46016, 'x', 4],
        ]);
    }

    /** @return array[] [filter type, "and" or "or", [[rule type, operator, value, grouping], ...]] of every filtered column */
    private static function filters(PHPExcel_Worksheet_AutoFilter $filter): array
    {
        $found = [];
        foreach ($filter->getColumns() as $letter => $column) {
            if ($column->getRules()) {
                $found[$letter] = [$column->getFilterType(), $column->getJoin(), array_map(static function (Rule $rule) {
                    return [$rule->getRuleType(), $rule->getOperator(), is_array($rule->getValue()) ? $rule->getValue() : (string) $rule->getValue(), $rule->getGrouping()];
                }, $column->getRules())];
            }
        }

        return $found;
    }

    public function testAutoFilters(): void
    {
        $sheet = self::sheet();
        $sheet->setAutoFilter('A1:E5');
        $filter = $sheet->getAutoFilter();
        foreach (['a', 'b', ''] as $value) {
            $filter->getColumn('A')->setFilterType(FilterColumn::AUTOFILTER_FILTERTYPE_FILTER)->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_EQUAL, $value);
        }
        $column = $filter->getColumn('B')->setFilterType(FilterColumn::AUTOFILTER_FILTERTYPE_CUSTOMFILTER)->setJoin(FilterColumn::AUTOFILTER_COLUMN_JOIN_AND);
        $column->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_GREATERTHAN, 6)->setRuleType(Rule::AUTOFILTER_RULETYPE_CUSTOMFILTER);
        $column->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_LESSTHAN, 400)->setRuleType(Rule::AUTOFILTER_RULETYPE_CUSTOMFILTER);
        $filter->getColumn('C')->setFilterType(FilterColumn::AUTOFILTER_FILTERTYPE_FILTER)->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_EQUAL, ['year' => 2025, 'month' => 1], Rule::AUTOFILTER_RULETYPE_DATEGROUP_MONTH)->setRuleType(Rule::AUTOFILTER_RULETYPE_DATEGROUP);
        $filter->getColumn('E')->setFilterType(FilterColumn::AUTOFILTER_FILTERTYPE_TOPTENFILTER)->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT, 25, Rule::AUTOFILTER_COLUMN_RULE_TOPTEN_BOTTOM)->setRuleType(Rule::AUTOFILTER_RULETYPE_TOPTENFILTER);
        $expected = self::filters($filter);
        self::assertSame(['A', 'B', 'C', 'E'], array_keys($expected));

        $read = PHPExcel_IOFactory::loadString($sheet->getParent()->toString())->getActiveSheet()->getAutoFilter();
        self::assertSame('A1:E5', $read->getRange());
        $actual = self::filters($read);
        sort($expected['A'][2]);
        sort($actual['A'][2]);
        self::assertEquals($expected, $actual);

        // A new range keeps the columns that are inside it; an empty one removes the filter.
        $read->setRange('B1:C5');
        self::assertSame(['B', 'C'], array_keys(self::filters($read)));
        $read->setRange('');
        self::assertSame([], $read->getColumns());
        self::assertSame('', PHPExcel_IOFactory::loadString($read->getParent()->getParent()->toString())->getActiveSheet()->getAutoFilter()->getRange());
    }

    public function testDynamicAutoFilter(): void
    {
        $sheet = self::sheet();
        $sheet->setAutoFilter('A1:E5');
        $sheet->getAutoFilter()->getColumn('C')->setFilterType(FilterColumn::AUTOFILTER_FILTERTYPE_DYNAMICFILTER)
            ->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_EQUAL, null, Rule::AUTOFILTER_RULETYPE_DYNAMIC_THISMONTH)->setRuleType(Rule::AUTOFILTER_RULETYPE_DYNAMICFILTER);
        $sheet->getAutoFilter()->getColumn('E')->setFilterType(FilterColumn::AUTOFILTER_FILTERTYPE_TOPTENFILTER)
            ->createRule()->setRule(Rule::AUTOFILTER_COLUMN_RULE_TOPTEN_BY_VALUE, 2, Rule::AUTOFILTER_COLUMN_RULE_TOPTEN_TOP)->setRuleType(Rule::AUTOFILTER_RULETYPE_TOPTENFILTER);
        $read = PHPExcel_IOFactory::loadString($sheet->getParent()->toString())->getActiveSheet()->getAutoFilter();
        self::assertSame(['dynamicFilter', 'thisMonth'], [$read->getColumn('C')->getFilterType(), $read->getColumn('C')->getRule(0)->getGrouping()]);
        self::assertSame(['byValue', 'top', '2'], [$read->getColumn('E')->getRule(0)->getOperator(), $read->getColumn('E')->getRule(0)->getGrouping(), (string) $read->getColumn('E')->getRule(0)->getValue()]);
        $read->getColumn('C')->clearRules();
        $read->showHideRows();
        self::assertSame([false, false, true, true], array_map(static function (int $row) use ($read) {
            return $read->getParent()->getRowDimension($row)->getVisible();
        }, [2, 3, 4, 5]), 'the two highest ranks');
    }

    public function testDataValidation(): void
    {
        $sheet = self::sheet();
        $sheet->getCell('B2')->getDataValidation()->setType(PHPExcel_Cell_DataValidation::TYPE_WHOLE)->setOperator('between')->setFormula1('1')->setFormula2('9')->setErrorStyle('warning')
            ->setAllowBlank(true)->setShowErrorMessage(true)->setErrorTitle('No')->setError('1 to 9')->setShowInputMessage(true)->setPromptTitle('Hint')->setPrompt('a digit');
        $sheet->getCell('D2')->getDataValidation()->setType(PHPExcel_Cell_DataValidation::TYPE_LIST)->setFormula1('"x,y,z"')->setShowDropDown(true);
        foreach (self::reread($sheet->getParent()) as $type => $read) {
            $rule = $read->getCell('B2')->getDataValidation();
            self::assertSame(['whole', 'between', '1', '9', 'warning', true, true, 'No', '1 to 9', true, 'Hint', 'a digit'], [
                $rule->getType(), $rule->getOperator(), (string) $rule->getFormula1(), (string) $rule->getFormula2(), $rule->getErrorStyle(), $rule->getAllowBlank(),
                $rule->getShowErrorMessage(), $rule->getErrorTitle(), $rule->getError(), $rule->getShowInputMessage(), $rule->getPromptTitle(), $rule->getPrompt(),
            ], $type);
            $rule = $read->getCell('D2')->getDataValidation();
            self::assertSame(['list', '"x,y,z"', ''], [$rule->getType(), $rule->getFormula1(), (string) $rule->getOperator()], $type);
            $read->insertNewRowBefore(1, 2);
            self::assertSame('whole', $read->getCell('B4')->getDataValidation()->getType());
        }
    }

    public function testConditionalFormats(): void
    {
        $sheet = self::sheet();
        $rule = static function (string $type, string $operator, string $condition, string $text = ''): PHPExcel_Style_Conditional {
            $rule = (new PHPExcel_Style_Conditional())->setConditionType($type)->setOperatorType($operator)->addCondition($condition);
            if ($text !== '') {
                $rule->setText($text);
            }
            $rule->getStyle()->getFont()->setBold(true)->getColor()->setRGB('00FF00');

            return $rule;
        };
        $sheet->getStyle('B2:B5')->setConditionalStyles([$rule(PHPExcel_Style_Conditional::CONDITION_CELLIS, PHPExcel_Style_Conditional::OPERATOR_GREATERTHAN, '10'), $rule(PHPExcel_Style_Conditional::CONDITION_EXPRESSION, '', '$B2=7')]);
        $sheet->getStyle('A2:A5')->setConditionalStyles([$rule(PHPExcel_Style_Conditional::CONDITION_CONTAINSTEXT, PHPExcel_Style_Conditional::OPERATOR_CONTAINSTEXT, 'NOT(ISERROR(SEARCH("a",A2)))', 'a')]);
        foreach (self::reread($sheet->getParent()) as $type => $read) {
            $rules = $read->getConditionalStyles('B3');
            self::assertSame([['cellIs', 'greaterThan', ['10']], ['expression', '', ['$B2=7']]], array_map(static function (PHPExcel_Style_Conditional $rule) {
                return [$rule->getConditionType(), (string) $rule->getOperatorType(), $rule->getConditions()];
            }, $rules), $type);
            self::assertSame([true, '00FF00'], [$rules[0]->getStyle()->getFont()->getBold(), $rules[0]->getStyle()->getFont()->getColor()->getRGB()], $type);
            self::assertCount(1, $read->getConditionalStyles('A5'), $type);
        }
        $read = self::reread($sheet->getParent())['Excel2007']->getConditionalStyles('A2')[0];
        self::assertSame(['containsText', 'containsText', 'a'], [$read->getConditionType(), $read->getOperatorType(), $read->getText()]);
        $sheet->getStyle('A2:A5')->setConditionalStyles([$rule(PHPExcel_Style_Conditional::CONDITION_CONTAINSTEXT, PHPExcel_Style_Conditional::OPERATOR_BEGINSWITH, '"b"')]);
        self::assertCount(1, self::reread($sheet->getParent())['Excel2007']->getConditionalStyles('A2'));
        // PHPExcel also accepts these combinations: a text operator for the value of a cell, and an operator for an expression.
        $sheet->getStyle('A2:A5')->setConditionalStyles([$rule(PHPExcel_Style_Conditional::CONDITION_CELLIS, PHPExcel_Style_Conditional::OPERATOR_ENDSWITH, '"b"'), $rule(PHPExcel_Style_Conditional::CONDITION_EXPRESSION, PHPExcel_Style_Conditional::OPERATOR_BEGINSWITH, '$A2=1')]);
        self::assertSame([['containsText', 'endsWith', 'b'], ['expression', '', null]], array_map(static function (PHPExcel_Style_Conditional $rule) {
            return [$rule->getConditionType(), $rule->getOperatorType(), $rule->getText()];
        }, self::reread($sheet->getParent())['Excel2007']->getConditionalStyles('A2')));
    }

    public function testCharts(): void
    {
        $sheet = self::sheet();
        $values = static function (string $type, string $source, int $count): PHPExcel_Chart_DataSeriesValues {
            return new PHPExcel_Chart_DataSeriesValues($type, $source, null, $count);
        };
        $types = [
            PHPExcel_Chart_DataSeries::TYPE_BARCHART => PHPExcel_Chart_DataSeries::GROUPING_CLUSTERED, PHPExcel_Chart_DataSeries::TYPE_LINECHART => PHPExcel_Chart_DataSeries::GROUPING_STANDARD,
            PHPExcel_Chart_DataSeries::TYPE_AREACHART => PHPExcel_Chart_DataSeries::GROUPING_PERCENT_STACKED, PHPExcel_Chart_DataSeries::TYPE_PIECHART => null,
            PHPExcel_Chart_DataSeries::TYPE_DONUTCHART => null, PHPExcel_Chart_DataSeries::TYPE_SCATTERCHART => null, PHPExcel_Chart_DataSeries::TYPE_RADARCHART => null,
            PHPExcel_Chart_DataSeries::TYPE_STOCKCHART => null, PHPExcel_Chart_DataSeries::TYPE_BARCHART_3D => PHPExcel_Chart_DataSeries::GROUPING_STACKED,
        ];
        foreach ($types as $type => $grouping) {
            $series = new PHPExcel_Chart_DataSeries($type, $grouping, [0], [$values('String', 'Data!$B$1', 1)], [$values('String', 'Data!$A$2:$A$5', 4)], [$values('Number', 'Data!$B$2:$B$5', 4)]);
            $layout = new PHPExcel_Chart_Layout();
            $layout->setShowVal(true);
            $axis = new PHPExcel_Chart_Axis();
            $axis->setAxisNumberProperties('0.0');
            $chart = new PHPExcel_Chart("chart $type", new PHPExcel_Chart_Title('Title'), new PHPExcel_Chart_Legend(PHPExcel_Chart_Legend::POSITION_BOTTOM), new PHPExcel_Chart_PlotArea($layout, [$series]), true, 0, new PHPExcel_Chart_Title('X'), new PHPExcel_Chart_Title('Y'), null, $axis);
            $sheet->addChart($chart->setTopLeftPosition('G2'));
        }
        $read = PHPExcel_IOFactory::createReader('Excel2007')->setIncludeCharts(true)->loadString($sheet->getParent()->toString())->getActiveSheet();
        self::assertSame(count($types), $read->getChartCount());
        foreach ($read->getChartCollection() as $i => $chart) {
            $type = array_keys($types)[$i];
            $series = $chart->getPlotArea()->getPlotGroupByIndex(0);
            self::assertSame(["chart $type", 'Title', 'b', 'G2'], [$chart->getName(), $chart->getTitle()->getCaption()[0]->getPlainText(), $chart->getLegend()->getPosition(), $chart->getTopLeftCell()], $type);
            self::assertSame(str_replace('3DChart', 'Chart', $type), $series->getPlotType());
            self::assertSame(['Data!$B$2:$B$5', [5, 50, 500, 7]], [$series->getPlotValuesByIndex(0)->getDataSource(), array_map('intval', $series->getPlotValuesByIndex(0)->getDataValues())], $type);
        }
        self::assertSame('0.0', $read->getChartByIndex(0)->getChartAxisY()->getAxisNumberFormat());
        self::assertTrue($read->getChartByIndex(0)->getPlotArea()->getLayout()->getShowVal());
        self::assertSame(['X', 'Y'], [$read->getChartByIndex(0)->getXAxisLabel()->getCaption()[0]->getPlainText(), $read->getChartByIndex(0)->getYAxisLabel()->getCaption()[0]->getPlainText()]);

        $kept = $read->getChartByIndex(0);
        $read->insertNewRowBefore(1, 3);
        self::assertSame(['G5', 'Data!$B$5:$B$8'], [$kept->getTopLeftCell(), $kept->getPlotArea()->getPlotGroupByIndex(0)->getPlotValuesByIndex(0)->getDataSource()]);
    }

    public function testSheetsAndWorkbook(): void
    {
        $sheet = self::sheet();
        $workbook = $sheet->getParent();
        $workbook->createSheet()->setTitle('Secret')->setSheetState(PHPExcel_Worksheet::SHEETSTATE_VERYHIDDEN);
        $workbook->createSheet()->setTitle('Hidden')->setSheetState(PHPExcel_Worksheet::SHEETSTATE_HIDDEN);
        $sheet->getTabColor()->setARGB('FF00FF00');
        $workbook->addNamedRange(new PHPExcel_NamedRange('Amounts', $sheet, 'B2:B5'));
        $workbook->addNamedRange(new PHPExcel_NamedRange('Local', $sheet, 'A2', true));
        $properties = $workbook->getProperties()->setCreator('Ann')->setTitle('Title')->setSubject('Subject')->setDescription('About')->setKeywords('a b')->setCategory('c')->setManager('Bob')->setCompany('Inc');
        $properties->setCustomProperty('text', 'x')->setCustomProperty('whole', 5)->setCustomProperty('half', 0.5)->setCustomProperty('yes', true)
            ->setCustomProperty('day', '2025-12-24', PHPExcel_DocumentProperties::PROPERTY_TYPE_DATE)->setCustomProperty('unsigned', 7, 'ui4');
        foreach (['Excel2007', 'Excel5'] as $type) {
            $read = PHPExcel_IOFactory::loadString($workbook->toString($type));
            self::assertSame(['visible', 'veryHidden', 'hidden'], array_map(static function (PHPExcel_Worksheet $sheet) {
                return $sheet->getSheetState();
            }, $read->getAllSheets()), $type);
            self::assertSame('00FF00', $read->getSheet(0)->getTabColor()->getRGB(), $type);
            self::assertSame(['B2:B5', 'A2'], [$read->getNamedRange('Amounts')->getRange(), $read->getNamedRange('Local', $read->getSheet(0))->getRange()], $type);
            $found = $read->getProperties();
            self::assertSame(['Ann', 'Title', 'Subject', 'About', 'a b', 'c', 'Bob', 'Inc'], [
                $found->getCreator(), $found->getTitle(), $found->getSubject(), $found->getDescription(), $found->getKeywords(), $found->getCategory(), $found->getManager(), $found->getCompany(),
            ], $type);
        }
        $found = PHPExcel_IOFactory::loadString($workbook->toString())->getProperties();
        self::assertSame(['text', 'whole', 'half', 'yes', 'day', 'unsigned'], $found->getCustomProperties());
        self::assertSame(['x', 5, 0.5, true], [$found->getCustomPropertyValue('text'), $found->getCustomPropertyValue('whole'), $found->getCustomPropertyValue('half'), $found->getCustomPropertyValue('yes')]);
        self::assertSame(['d', gmmktime(0, 0, 0, 12, 24, 2025)], [$found->getCustomPropertyType('day'), $found->getCustomPropertyValue('day')]);
    }

    public function testPageAndView(): void
    {
        $sheet = self::sheet();
        $setup = $sheet->getPageSetup()->setOrientation(PHPExcel_Worksheet_PageSetup::ORIENTATION_LANDSCAPE)->setPaperSize(PHPExcel_Worksheet_PageSetup::PAPERSIZE_A3)->setFitToWidth(1)->setFitToHeight(0);
        $setup->setRowsToRepeatAtTopByStartAndEnd(1, 2)->setColumnsToRepeatAtLeftByStartAndEnd('A', 'B')->setPrintArea('A1:D5')->setHorizontalCentered(true)->setVerticalCentered(true)->setFirstPageNumber(3);
        $sheet->getPageMargins()->setTop(1)->setLeft(0.5)->setHeader(0.25);
        $sheet->getHeaderFooter()->setOddHeader('&LLeft&CCenter')->setOddFooter('&P/&N');
        $sheet->setShowGridlines(false)->setPrintGridlines(true)->setShowRowColHeaders(false)->setRightToLeft(true)->freezePane('B2');
        $sheet->getSheetView()->setZoomScale(75);
        $sheet->setBreak('A3', PHPExcel_Worksheet::BREAK_ROW)->setBreak('C1', PHPExcel_Worksheet::BREAK_COLUMN);
        $sheet->getColumnDimension('B')->setWidth(30)->setOutlineLevel(1)->setCollapsed(true);
        $sheet->getColumnDimension('C')->setVisible(false);
        $sheet->getRowDimension(3)->setRowHeight(40)->setOutlineLevel(2)->setVisible(false);
        $sheet->setShowSummaryBelow(false)->setSelectedCells('C3:D4');
        $sheet->getProtection()->setSheet(true)->setSort(true)->setPassword('secret');
        foreach (self::reread($sheet->getParent()) as $type => $read) {
            $setup = $read->getPageSetup();
            self::assertEquals(['landscape', 8, 1, 0, [1, 2], ['A', 'B'], 'A1:D5', true, true, 3], [
                $setup->getOrientation(), $setup->getPaperSize(), $setup->getFitToWidth(), $setup->getFitToHeight(), $setup->getRowsToRepeatAtTop(), $setup->getColumnsToRepeatAtLeft(),
                $setup->getPrintArea(), $setup->getHorizontalCentered(), $setup->getVerticalCentered(), $setup->getFirstPageNumber(),
            ], $type);
            self::assertEquals([1, 0.5, 0.25], [$read->getPageMargins()->getTop(), $read->getPageMargins()->getLeft(), $read->getPageMargins()->getHeader()], $type);
            self::assertSame(['&LLeft&CCenter', '&P/&N'], [$read->getHeaderFooter()->getOddHeader(), $read->getHeaderFooter()->getOddFooter()], $type);
            self::assertSame([false, true, false, true, 'B2', 75], [$read->getShowGridlines(), $read->getPrintGridlines(), $read->getShowRowColHeaders(), $read->getRightToLeft(), $read->getFreezePane(), $read->getSheetView()->getZoomScale()], $type);
            $breaks = $read->getBreaks();
            ksort($breaks);
            self::assertSame([PHPExcel_Worksheet::BREAK_ROW, PHPExcel_Worksheet::BREAK_COLUMN], array_values($breaks), $type);
            self::assertEqualsWithDelta(30, $read->getColumnDimension('B')->getWidth(), 0.1, $type);
            self::assertSame([1, false, 2, false], [$read->getColumnDimension('B')->getOutlineLevel(), $read->getColumnDimension('C')->getVisible(), $read->getRowDimension(3)->getOutlineLevel(), $read->getRowDimension(3)->getVisible()], $type);
            self::assertSame([40.0, false], [(float) $read->getRowDimension(3)->getRowHeight(), $read->getShowSummaryBelow()], $type);
            self::assertSame([true, true, 'DAA7'], [$read->getProtection()->getSheet(), $read->getProtection()->getSort(), $read->getProtection()->getPassword()], $type);
            self::assertSame('C3:D4', $read->getSelectedCells(), $type);
        }
    }

    public function testDimensionsAwayFromTheSheet(): void
    {
        $sheet = self::sheet();
        $sheet->getColumnDimension('B')->setWidth(20);
        $copy = clone $sheet->getColumnDimension('B');
        self::assertSame($copy, $copy->setWidth(5)->setVisible(false));
        self::assertEquals([20, true, 5, false], [$sheet->getColumnDimension('B')->getWidth(), $sheet->getColumnDimension('B')->getVisible(), $copy->getWidth(), $copy->getVisible()]);
        $sheet->getStyle('A1')->getFont()->setBold(true);
        $index = $sheet->getCell('A1')->getXfIndex();
        $sheet->getColumnDimension('G')->setXfIndex($index);
        $sheet->getRowDimension(9)->setXfIndex($index);
        self::assertSame([$index, $index], [$sheet->getColumnDimension('G')->getXfIndex(), $sheet->getRowDimension(9)->getXfIndex()]);
        self::assertTrue($sheet->getStyle('G20')->getFont()->getBold());
    }
}
