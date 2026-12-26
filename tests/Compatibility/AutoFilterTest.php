<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Exception;
use PHPExcel_Worksheet;
use PHPExcel_Worksheet_AutoFilter;
use PHPExcel_Worksheet_AutoFilter_Column;
use PHPExcel_Worksheet_AutoFilter_Column_Rule;
use SharpExcel\Tests\TestCase;

final class AutoFilterTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        $sheet = (new PHPExcel())->getActiveSheet()->fromArray([
            ['Name', 'Amount', 'Date'], ['Ann', 10, 43831], ['Bob', 25, 43862], ['Cid', 5, 44197], ['Dan', null, 44200], ['Ann', 40, 43832],
        ]);
        $sheet->getStyle('C2:C6')->getNumberFormat()->setFormatCode('yyyy-mm-dd');
        $sheet->setAutoFilter('A1:C6');

        return $sheet;
    }

    /** Numbers of the rows that are still visible after filtering. */
    private static function visible(PHPExcel_Worksheet $sheet): string
    {
        $sheet->getAutoFilter()->showHideRows();
        $rows = [];
        for ($row = 2; $row <= 6; ++$row) {
            if ($sheet->getRowDimension($row)->getVisible()) {
                $rows[] = $row;
            }
        }

        return implode(' ', $rows);
    }

    public function testRange(): void
    {
        $sheet = self::sheet();
        $filter = $sheet->getAutoFilter();
        self::assertSame(['A1:C6', 'A1:C6', $sheet], [$filter->getRange(), (string) $filter, $filter->getParent()]);
        self::assertLike([0, 2], [$filter->testColumnInRange('A'), $filter->getColumnOffset('C')]);
        self::assertThrows(PHPExcel_Exception::class, static function () use ($filter) {
            $filter->testColumnInRange('D');
        }, 'Column is outside of current autofilter range.');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($filter) {
            $filter->setRange('A1');
        }, 'Autofilter must be set on a range of cells.');
        self::assertSame('B2:D9', $sheet->setAutoFilterByColumnAndRow(1, 2, 3, 9)->getAutoFilter()->getRange());
        self::assertSame('', $sheet->removeAutoFilter()->getAutoFilter()->getRange());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->getAutoFilter()->testColumnInRange('A');
        }, 'No autofilter range is defined.');
        $sheet->setAutoFilter($other = new PHPExcel_Worksheet_AutoFilter('A1:B2'));
        self::assertSame($other, $sheet->getAutoFilter());
    }

    public function testColumns(): void
    {
        $filter = self::sheet()->getAutoFilter();
        self::assertSame([], $filter->getColumns());
        $column = $filter->getColumn('B');
        self::assertSame(['B', $filter, 'filters', 'or'], [$column->getColumnIndex(), $column->getParent(), $column->getFilterType(), $column->getJoin()]);
        self::assertSame($column, $filter->getColumnByOffset(1));
        self::assertSame(['B'], array_keys($filter->getColumns()));
        $filter->setColumn('C')->setColumn(new PHPExcel_Worksheet_AutoFilter_Column('A'));
        self::assertSame(['A', 'B', 'C'], array_keys($filter->getColumns()));
        $filter->clearColumn('A')->shiftColumn('B', 'A');
        self::assertSame(['A', 'C'], array_keys($filter->getColumns()));
        self::assertSame('A', $column->getColumnIndex());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($filter) {
            $filter->setColumn(null);
        }, 'Column is not within the autofilter range.');

        $column->setJoin('AND')->setFilterType(PHPExcel_Worksheet_AutoFilter_Column::AUTOFILTER_FILTERTYPE_CUSTOMFILTER)->setAttributes(['val' => 5])->setAttribute('max', 7);
        self::assertLike(['and', 'customFilters', ['val' => 5, 'max' => 7], 7, null], [
            $column->getJoin(), $column->getFilterType(), $column->getAttributes(), $column->getAttribute('max'), $column->getAttribute('missing'),
        ]);
        self::assertThrows(PHPExcel_Exception::class, static function () use ($column) {
            $column->setFilterType('unknown');
        }, 'Invalid filter type for column AutoFilter.');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($column) {
            $column->setJoin('xor');
        }, 'Invalid rule connection for column AutoFilter.');
    }

    public function testRules(): void
    {
        $column = self::sheet()->getAutoFilter()->getColumn('A');
        $rule = $column->createRule();
        self::assertSame(['filter', '', 'equal', '', $column], [$rule->getRuleType(), $rule->getValue(), $rule->getOperator(), $rule->getGrouping(), $rule->getParent()]);
        $rule->setRule('greaterThan', 5, 'top')->setRuleType(PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_RULETYPE_CUSTOMFILTER);
        self::assertLike(['customFilter', 5, 'greaterThan', 'top'], [$rule->getRuleType(), $rule->getValue(), $rule->getOperator(), $rule->getGrouping()]);
        self::assertSame($rule, $column->getRule(0));
        $column->addRule($second = new PHPExcel_Worksheet_AutoFilter_Column_Rule());
        self::assertSame([$rule, $second], $column->getRules());
        self::assertSame($column, $second->getParent());
        $column->deleteRule(0);
        self::assertSame([1 => $second], $column->getRules());
        self::assertSame([], $column->clearRules()->getRules());
        $second->setValue(['year' => 2020, 'month' => 5, 'colour' => 'red']);
        self::assertLike([['year' => 2020, 'month' => 5], 'month'], [$second->getValue(), $second->getGrouping()]);
        foreach ([null, '', false] as $empty) {
            self::assertSame('equal', $second->setOperator('greaterThan')->setRule($empty, 'x')->getOperator());
        }
        foreach ([['setRuleType', 'unknown', 'Invalid rule type for column AutoFilter Rule.'], ['setOperator', 'about', 'Invalid operator for column AutoFilter Rule.'], ['setValue', ['colour' => 'red'], 'Invalid rule value for column AutoFilter Rule.'], ['setGrouping', 'century', 'Invalid rule type for column AutoFilter Rule.']] as [$method, $value, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($second, $method, $value) {
                $second->$method($value);
            }, $message);
        }
    }

    public function testFilteringByValues(): void
    {
        $sheet = self::sheet();
        $sheet->getAutoFilter()->getColumn('A')->createRule()->setRule('equal', 'Ann');
        self::assertSame('2 6', self::visible($sheet));
        $sheet->getAutoFilter()->getColumn('A')->createRule()->setRule('equal', 'Cid');
        self::assertSame('2 4 6', self::visible($sheet));
        $sheet = self::sheet();
        $sheet->getAutoFilter()->getColumn('B')->createRule()->setRule('equal', '');
        self::assertSame('5', self::visible($sheet), 'an empty value means empty cells');
    }

    public function testCustomFilters(): void
    {
        $custom = PHPExcel_Worksheet_AutoFilter_Column::AUTOFILTER_FILTERTYPE_CUSTOMFILTER;
        $type = PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_RULETYPE_CUSTOMFILTER;
        foreach ([
            ['B', 'and', [['greaterThan', 5], ['lessThan', 40]], '2 3'],
            ['B', 'and', [['greaterThanOrEqual', 5], ['lessThanOrEqual', 25]], '2 3 4'],
            ['B', 'or', [['lessThan', 10], ['equal', 40]], '4 6'],
            ['A', 'or', [['equal', 'A*']], '2 6'],
            ['A', 'or', [['equal', '?ob']], '3'],
        ] as [$letter, $join, $rules, $rows]) {
            $sheet = self::sheet();
            $column = $sheet->getAutoFilter()->getColumn($letter)->setFilterType($custom)->setJoin($join);
            foreach ($rules as [$operator, $value]) {
                $column->createRule()->setRule($operator, $value)->setRuleType($type);
            }
            self::assertSame($rows, self::visible($sheet), json_encode($rules));
        }
    }

    public function testTopTen(): void
    {
        foreach ([['top', 'byValue', 2, '3 6'], ['bottom', 'byValue', 1, '4'], ['top', 'byPercent', 50, '3 6']] as [$end, $unit, $count, $rows]) {
            $sheet = self::sheet();
            $sheet->getAutoFilter()->getColumn('B')->setFilterType(PHPExcel_Worksheet_AutoFilter_Column::AUTOFILTER_FILTERTYPE_TOPTENFILTER)->createRule()
                ->setRule($unit, $count, $end)->setRuleType(PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_RULETYPE_TOPTENFILTER);
            self::assertSame($rows, self::visible($sheet), "$end $unit $count");
        }
    }

    public function testDates(): void
    {
        $group = PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_RULETYPE_DATEGROUP;
        foreach ([[['year' => 2020], '2 3 6'], [['year' => 2020, 'month' => 1], '2 6'], [['year' => 2021, 'month' => 1, 'day' => 4], '5']] as [$date, $rows]) {
            $sheet = self::sheet();
            $sheet->getAutoFilter()->getColumn('C')->setFilterType(PHPExcel_Worksheet_AutoFilter_Column::AUTOFILTER_FILTERTYPE_FILTER)->createRule()
                ->setRule('equal', $date)->setRuleType($group);
            self::assertSame($rows, self::visible($sheet), json_encode($date));
        }
        // The month of the dates counts, whatever the year is.
        $sheet = self::sheet();
        $sheet->getAutoFilter()->getColumn('C')->setFilterType(PHPExcel_Worksheet_AutoFilter_Column::AUTOFILTER_FILTERTYPE_DYNAMICFILTER)->createRule()
            ->setRule('equal', null, PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_RULETYPE_DYNAMIC_FEBRUARY)
            ->setRuleType(PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_RULETYPE_DYNAMICFILTER);
        self::assertSame('3', self::visible($sheet));
    }

    public function testCopies(): void
    {
        $sheet = self::sheet();
        $filter = $sheet->getAutoFilter();
        $filter->getColumn('A')->createRule()->setRule('equal', 'Ann');
        $copy = clone $filter;
        $copy->getColumn('A')->getRule(0)->setValue('Bob');
        self::assertSame('Ann', $filter->getColumn('A')->getRule(0)->getValue());
        self::assertNull($copy->getParent());
        self::assertSame($copy, $copy->getColumn('A')->getParent());
        $rule = clone $filter->getColumn('A')->getRule(0);
        self::assertSame(['Ann', null], [$rule->getValue(), $rule->getParent()]);
    }
}
