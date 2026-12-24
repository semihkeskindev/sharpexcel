<?php

use SharpExcel\Compat\Coordinates;

/** Puts drop-down filter buttons on the header row. */
class PHPExcel_Worksheet_AutoFilter
{
    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var string "A1:D20" or "" */
    private $range = '';

    /** @var array<string, PHPExcel_Worksheet_AutoFilter_Column> column letter → its rules */
    private $columns = [];

    public function __construct($pRange = '', ?PHPExcel_Worksheet $pSheet = null)
    {
        $this->worksheet = $pSheet;
        $this->setRange($pRange);
    }

    /** @internal */
    public function export(): ?array
    {
        if ($this->range === '') {
            return null;
        }
        $columns = [];
        foreach ($this->columns as $letter => $column) {
            $rules = $column->export();
            if ($rules) {
                $columns[PHPExcel_Cell::columnIndexFromString($letter)] = $rules;
            }
        }

        return ['range' => $this->range, 'columns' => $columns];
    }

    /** @internal */
    public function import(?array $values): void
    {
        $this->range = $values['range'] ?? '';
        $this->columns = [];
        foreach ($values['columns'] ?? [] as $index => $rules) {
            $letter = PHPExcel_Cell::stringFromColumnIndex($index - 1);
            $this->columns[$letter] = $column = new PHPExcel_Worksheet_AutoFilter_Column($letter, $this);
            $column->import($rules);
        }
    }

    public function getParent()
    {
        return $this->worksheet;
    }

    public function setParent(?PHPExcel_Worksheet $pSheet = null)
    {
        $this->worksheet = $pSheet;

        return $this;
    }

    public function getRange()
    {
        return $this->range;
    }

    /** The rules of columns that end up outside the range are deleted; "" removes the filter. */
    public function setRange($pRange = '')
    {
        $range = (string) PHPExcel_Worksheet::extractSheetTitle((string) $pRange, true)[1];
        if ($range === '') {
            $this->range = '';
            $this->columns = [];

            return $this;
        }
        if (strpos($range, ':') === false) {
            throw new PHPExcel_Exception('Autofilter must be set on a range of cells.');
        }
        $this->range = Coordinates::normalizeRanges($range);
        [$first, $last] = PHPExcel_Cell::rangeBoundaries($this->range);
        foreach ($this->columns as $letter => $column) {
            $index = PHPExcel_Cell::columnIndexFromString($letter);
            if ($index < $first[0] || $index > $last[0]) {
                unset($this->columns[$letter]);
            }
        }

        return $this;
    }

    /** @return array<string, PHPExcel_Worksheet_AutoFilter_Column> */
    public function getColumns()
    {
        return $this->columns;
    }

    /** Position of the column within the range (starting at 0); throws if it is outside. */
    public function testColumnInRange($column)
    {
        if ($this->range === '') {
            throw new PHPExcel_Exception('No autofilter range is defined.');
        }
        $index = PHPExcel_Cell::columnIndexFromString($column);
        [$first, $last] = PHPExcel_Cell::rangeBoundaries($this->range);
        if ($index < $first[0] || $index > $last[0]) {
            throw new PHPExcel_Exception('Column is outside of current autofilter range.');
        }

        return $index - $first[0];
    }

    public function getColumnOffset($pColumn)
    {
        return $this->testColumnInRange($pColumn);
    }

    public function getColumn($pColumn)
    {
        $this->testColumnInRange($pColumn);
        $letter = strtoupper($pColumn);

        return $this->columns[$letter] ?? $this->columns[$letter] = new PHPExcel_Worksheet_AutoFilter_Column($letter, $this);
    }

    public function getColumnByOffset($pColumnOffset = 0)
    {
        [$first] = PHPExcel_Cell::rangeBoundaries($this->range);

        return $this->getColumn(PHPExcel_Cell::stringFromColumnIndex($first[0] + $pColumnOffset - 1));
    }

    /** @param PHPExcel_Worksheet_AutoFilter_Column|string $pColumn */
    public function setColumn($pColumn)
    {
        if ($pColumn instanceof PHPExcel_Worksheet_AutoFilter_Column) {
            $letter = $pColumn->getColumnIndex();
        } elseif (is_string($pColumn) && $pColumn !== '') {
            $letter = $pColumn;
        } else {
            throw new PHPExcel_Exception('Column is not within the autofilter range.');
        }
        $this->testColumnInRange($letter);
        if ($pColumn instanceof PHPExcel_Worksheet_AutoFilter_Column) {
            $pColumn->setParent($this);
        } else {
            $pColumn = new PHPExcel_Worksheet_AutoFilter_Column($letter, $this);
        }
        $this->columns[strtoupper($letter)] = $pColumn;

        return $this;
    }

    public function clearColumn($pColumn)
    {
        $this->testColumnInRange($pColumn);
        unset($this->columns[strtoupper($pColumn)]);

        return $this;
    }

    public function shiftColumn($fromColumn = null, $toColumn = null)
    {
        [$from, $to] = [strtoupper((string) $fromColumn), strtoupper((string) $toColumn)];
        if ($to !== '' && isset($this->columns[$from])) {
            $column = $this->columns[$from];
            unset($this->columns[$from]);
            $column->setColumnIndex($to);
            $column->setParent($this);
            $this->columns[$to] = $column;
        }

        return $this;
    }

    /** Hides the rows that do not match the rules. Excel does not do this by itself on opening the file. */
    public function showHideRows()
    {
        if ($this->worksheet) {
            $this->worksheet->book()->prepared();
            $this->worksheet->native()->setAutoFilter($this->export());
            $this->worksheet->native()->applyAutoFilter();
        }

        return $this;
    }

    public function __toString()
    {
        return $this->range;
    }

    public function __clone()
    {
        $this->worksheet = null;
        foreach ($this->columns as $letter => $column) {
            $this->columns[$letter] = clone $column;
            $this->columns[$letter]->setParent($this);
        }
    }
}

class PHPExcel_Worksheet_AutoFilter_Column
{
    const AUTOFILTER_FILTERTYPE_FILTER = 'filters';
    const AUTOFILTER_FILTERTYPE_CUSTOMFILTER = 'customFilters';
    const AUTOFILTER_FILTERTYPE_DYNAMICFILTER = 'dynamicFilter';
    const AUTOFILTER_FILTERTYPE_TOPTENFILTER = 'top10';

    const AUTOFILTER_COLUMN_JOIN_AND = 'and';
    const AUTOFILTER_COLUMN_JOIN_OR = 'or';

    private const TYPES = [
        self::AUTOFILTER_FILTERTYPE_FILTER, self::AUTOFILTER_FILTERTYPE_CUSTOMFILTER,
        self::AUTOFILTER_FILTERTYPE_DYNAMICFILTER, self::AUTOFILTER_FILTERTYPE_TOPTENFILTER,
    ];

    /** @var string */
    private $columnIndex;

    /** @var PHPExcel_Worksheet_AutoFilter|null */
    private $parent;

    /** @var string */
    private $filterType = self::AUTOFILTER_FILTERTYPE_FILTER;

    /** @var string */
    private $join = self::AUTOFILTER_COLUMN_JOIN_OR;

    /** @var PHPExcel_Worksheet_AutoFilter_Column_Rule[] */
    private $rules = [];

    /** @var array */
    private $attributes = [];

    public function __construct($pColumn, ?PHPExcel_Worksheet_AutoFilter $pParent = null)
    {
        $this->columnIndex = $pColumn;
        $this->parent = $pParent;
    }

    /** @internal */
    public function export(): array
    {
        if (!$this->rules) {
            return [];
        }
        $values = ['values' => [], 'dateGroups' => [], 'blank' => false, 'conditions' => [], 'and' => $this->join === self::AUTOFILTER_COLUMN_JOIN_AND, 'dynamic' => '', 'top' => null];
        foreach ($this->rules as $rule) {
            $value = $rule->getValue();
            if ($this->filterType === self::AUTOFILTER_FILTERTYPE_DYNAMICFILTER) {
                $values['dynamic'] = (string) $rule->getGrouping();
            } elseif ($this->filterType === self::AUTOFILTER_FILTERTYPE_TOPTENFILTER) {
                $values['top'] = [
                    'count' => (float) $value,
                    'percent' => $rule->getOperator() === PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT,
                    'bottom' => $rule->getGrouping() === PHPExcel_Worksheet_AutoFilter_Column_Rule::AUTOFILTER_COLUMN_RULE_TOPTEN_BOTTOM,
                ];
            } elseif ($this->filterType === self::AUTOFILTER_FILTERTYPE_CUSTOMFILTER) {
                $values['conditions'][] = ['operator' => $rule->getOperator(), 'value' => (string) $value];
            } elseif (is_array($value)) {
                $values['dateGroups'][] = array_map('intval', array_filter($value, static function ($part) {
                    return $part !== '' && $part !== null;
                }));
            } elseif ((string) $value === '') {
                $values['blank'] = true;
            } else {
                $values['values'][] = (string) $value;
            }
        }

        return $values;
    }

    /** @internal */
    public function import(array $values): void
    {
        $this->rules = [];
        $this->join = $values['and'] ? self::AUTOFILTER_COLUMN_JOIN_AND : self::AUTOFILTER_COLUMN_JOIN_OR;
        $rule = PHPExcel_Worksheet_AutoFilter_Column_Rule::class;
        if ($values['top']) {
            $this->filterType = self::AUTOFILTER_FILTERTYPE_TOPTENFILTER;
            $this->createRule()->setRuleType($rule::AUTOFILTER_RULETYPE_TOPTENFILTER)->setRule(
                $values['top']['percent'] ? $rule::AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT : $rule::AUTOFILTER_COLUMN_RULE_TOPTEN_BY_VALUE,
                $values['top']['count'],
                $values['top']['bottom'] ? $rule::AUTOFILTER_COLUMN_RULE_TOPTEN_BOTTOM : $rule::AUTOFILTER_COLUMN_RULE_TOPTEN_TOP
            );
        } elseif ($values['dynamic'] !== '') {
            $this->filterType = self::AUTOFILTER_FILTERTYPE_DYNAMICFILTER;
            $this->createRule()->setRuleType($rule::AUTOFILTER_RULETYPE_DYNAMICFILTER)->setRule($rule::AUTOFILTER_COLUMN_RULE_EQUAL, null, $values['dynamic']);
        } elseif ($values['conditions']) {
            $this->filterType = self::AUTOFILTER_FILTERTYPE_CUSTOMFILTER;
            foreach ($values['conditions'] as $condition) {
                $this->createRule()->setRuleType($rule::AUTOFILTER_RULETYPE_CUSTOMFILTER)->setRule($condition['operator'], $condition['value']);
            }
        } else {
            $this->filterType = self::AUTOFILTER_FILTERTYPE_FILTER;
            foreach (array_merge($values['blank'] ? [''] : [], $values['values']) as $value) {
                $this->createRule()->setRule($rule::AUTOFILTER_COLUMN_RULE_EQUAL, $value);
            }
            foreach ($values['dateGroups'] as $group) {
                $parts = array_keys($group);
                $this->createRule()->setRuleType($rule::AUTOFILTER_RULETYPE_DATEGROUP)->setRule($rule::AUTOFILTER_COLUMN_RULE_EQUAL, $group, end($parts));
            }
        }
    }

    public function getColumnIndex()
    {
        return $this->columnIndex;
    }

    public function setColumnIndex($pColumn)
    {
        $pColumn = strtoupper($pColumn);
        if ($this->parent) {
            $this->parent->testColumnInRange($pColumn);
        }
        $this->columnIndex = $pColumn;

        return $this;
    }

    public function getParent()
    {
        return $this->parent;
    }

    public function setParent(?PHPExcel_Worksheet_AutoFilter $pParent = null)
    {
        $this->parent = $pParent;

        return $this;
    }

    public function getFilterType()
    {
        return $this->filterType;
    }

    public function setFilterType($pFilterType = self::AUTOFILTER_FILTERTYPE_FILTER)
    {
        if (!in_array($pFilterType, self::TYPES, true)) {
            throw new PHPExcel_Exception('Invalid filter type for column AutoFilter.');
        }
        $this->filterType = $pFilterType;

        return $this;
    }

    public function getJoin()
    {
        return $this->join;
    }

    public function setJoin($pJoin = self::AUTOFILTER_COLUMN_JOIN_OR)
    {
        $pJoin = strtolower($pJoin);
        if (!in_array($pJoin, [self::AUTOFILTER_COLUMN_JOIN_AND, self::AUTOFILTER_COLUMN_JOIN_OR], true)) {
            throw new PHPExcel_Exception('Invalid rule connection for column AutoFilter.');
        }
        $this->join = $pJoin;

        return $this;
    }

    public function setAttributes($pAttributes = [])
    {
        $this->attributes = $pAttributes;

        return $this;
    }

    public function setAttribute($pName, $pValue)
    {
        $this->attributes[$pName] = $pValue;

        return $this;
    }

    public function getAttributes()
    {
        return $this->attributes;
    }

    public function getAttribute($pName)
    {
        return $this->attributes[$pName] ?? null;
    }

    public function getRules()
    {
        return $this->rules;
    }

    public function getRule($pIndex)
    {
        return $this->rules[$pIndex] ?? $this->rules[$pIndex] = new PHPExcel_Worksheet_AutoFilter_Column_Rule($this);
    }

    public function createRule()
    {
        return $this->rules[] = new PHPExcel_Worksheet_AutoFilter_Column_Rule($this);
    }

    public function addRule(PHPExcel_Worksheet_AutoFilter_Column_Rule $pRule, $returnRule = true)
    {
        $pRule->setParent($this);
        $this->rules[] = $pRule;

        return $returnRule ? $pRule : $this;
    }

    public function deleteRule($pIndex)
    {
        if (isset($this->rules[$pIndex])) {
            unset($this->rules[$pIndex]);
            if (count($this->rules) <= 1) {
                $this->join = self::AUTOFILTER_COLUMN_JOIN_OR;
            }
        }

        return $this;
    }

    public function clearRules()
    {
        $this->rules = [];
        $this->join = self::AUTOFILTER_COLUMN_JOIN_OR;

        return $this;
    }

    public function __clone()
    {
        $this->parent = null;
        foreach ($this->rules as $i => $rule) {
            $this->rules[$i] = clone $rule;
            $this->rules[$i]->setParent($this);
        }
    }
}

class PHPExcel_Worksheet_AutoFilter_Column_Rule
{
    const AUTOFILTER_RULETYPE_FILTER = 'filter';
    const AUTOFILTER_RULETYPE_DATEGROUP = 'dateGroupItem';
    const AUTOFILTER_RULETYPE_CUSTOMFILTER = 'customFilter';
    const AUTOFILTER_RULETYPE_DYNAMICFILTER = 'dynamicFilter';
    const AUTOFILTER_RULETYPE_TOPTENFILTER = 'top10Filter';

    const AUTOFILTER_RULETYPE_DATEGROUP_YEAR = 'year';
    const AUTOFILTER_RULETYPE_DATEGROUP_MONTH = 'month';
    const AUTOFILTER_RULETYPE_DATEGROUP_DAY = 'day';
    const AUTOFILTER_RULETYPE_DATEGROUP_HOUR = 'hour';
    const AUTOFILTER_RULETYPE_DATEGROUP_MINUTE = 'minute';
    const AUTOFILTER_RULETYPE_DATEGROUP_SECOND = 'second';

    const AUTOFILTER_RULETYPE_DYNAMIC_YESTERDAY = 'yesterday';
    const AUTOFILTER_RULETYPE_DYNAMIC_TODAY = 'today';
    const AUTOFILTER_RULETYPE_DYNAMIC_TOMORROW = 'tomorrow';
    const AUTOFILTER_RULETYPE_DYNAMIC_YEARTODATE = 'yearToDate';
    const AUTOFILTER_RULETYPE_DYNAMIC_THISYEAR = 'thisYear';
    const AUTOFILTER_RULETYPE_DYNAMIC_THISQUARTER = 'thisQuarter';
    const AUTOFILTER_RULETYPE_DYNAMIC_THISMONTH = 'thisMonth';
    const AUTOFILTER_RULETYPE_DYNAMIC_THISWEEK = 'thisWeek';
    const AUTOFILTER_RULETYPE_DYNAMIC_LASTYEAR = 'lastYear';
    const AUTOFILTER_RULETYPE_DYNAMIC_LASTQUARTER = 'lastQuarter';
    const AUTOFILTER_RULETYPE_DYNAMIC_LASTMONTH = 'lastMonth';
    const AUTOFILTER_RULETYPE_DYNAMIC_LASTWEEK = 'lastWeek';
    const AUTOFILTER_RULETYPE_DYNAMIC_NEXTYEAR = 'nextYear';
    const AUTOFILTER_RULETYPE_DYNAMIC_NEXTQUARTER = 'nextQuarter';
    const AUTOFILTER_RULETYPE_DYNAMIC_NEXTMONTH = 'nextMonth';
    const AUTOFILTER_RULETYPE_DYNAMIC_NEXTWEEK = 'nextWeek';
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_1 = 'M1';
    const AUTOFILTER_RULETYPE_DYNAMIC_JANUARY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_1;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_2 = 'M2';
    const AUTOFILTER_RULETYPE_DYNAMIC_FEBRUARY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_2;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_3 = 'M3';
    const AUTOFILTER_RULETYPE_DYNAMIC_MARCH = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_3;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_4 = 'M4';
    const AUTOFILTER_RULETYPE_DYNAMIC_APRIL = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_4;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_5 = 'M5';
    const AUTOFILTER_RULETYPE_DYNAMIC_MAY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_5;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_6 = 'M6';
    const AUTOFILTER_RULETYPE_DYNAMIC_JUNE = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_6;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_7 = 'M7';
    const AUTOFILTER_RULETYPE_DYNAMIC_JULY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_7;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_8 = 'M8';
    const AUTOFILTER_RULETYPE_DYNAMIC_AUGUST = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_8;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_9 = 'M9';
    const AUTOFILTER_RULETYPE_DYNAMIC_SEPTEMBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_9;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_10 = 'M10';
    const AUTOFILTER_RULETYPE_DYNAMIC_OCTOBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_10;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_11 = 'M11';
    const AUTOFILTER_RULETYPE_DYNAMIC_NOVEMBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_11;
    const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_12 = 'M12';
    const AUTOFILTER_RULETYPE_DYNAMIC_DECEMBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_12;
    const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_1 = 'Q1';
    const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_2 = 'Q2';
    const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_3 = 'Q3';
    const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_4 = 'Q4';
    const AUTOFILTER_RULETYPE_DYNAMIC_ABOVEAVERAGE = 'aboveAverage';
    const AUTOFILTER_RULETYPE_DYNAMIC_BELOWAVERAGE = 'belowAverage';

    const AUTOFILTER_COLUMN_RULE_EQUAL = 'equal';
    const AUTOFILTER_COLUMN_RULE_NOTEQUAL = 'notEqual';
    const AUTOFILTER_COLUMN_RULE_GREATERTHAN = 'greaterThan';
    const AUTOFILTER_COLUMN_RULE_GREATERTHANOREQUAL = 'greaterThanOrEqual';
    const AUTOFILTER_COLUMN_RULE_LESSTHAN = 'lessThan';
    const AUTOFILTER_COLUMN_RULE_LESSTHANOREQUAL = 'lessThanOrEqual';
    const AUTOFILTER_COLUMN_RULE_TOPTEN_BY_VALUE = 'byValue';
    const AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT = 'byPercent';
    const AUTOFILTER_COLUMN_RULE_TOPTEN_TOP = 'top';
    const AUTOFILTER_COLUMN_RULE_TOPTEN_BOTTOM = 'bottom';

    private const RULE_TYPES = [
        self::AUTOFILTER_RULETYPE_FILTER, self::AUTOFILTER_RULETYPE_DATEGROUP, self::AUTOFILTER_RULETYPE_CUSTOMFILTER,
        self::AUTOFILTER_RULETYPE_DYNAMICFILTER, self::AUTOFILTER_RULETYPE_TOPTENFILTER,
    ];

    private const OPERATORS = [
        self::AUTOFILTER_COLUMN_RULE_EQUAL, self::AUTOFILTER_COLUMN_RULE_NOTEQUAL, self::AUTOFILTER_COLUMN_RULE_GREATERTHAN,
        self::AUTOFILTER_COLUMN_RULE_GREATERTHANOREQUAL, self::AUTOFILTER_COLUMN_RULE_LESSTHAN, self::AUTOFILTER_COLUMN_RULE_LESSTHANOREQUAL,
        self::AUTOFILTER_COLUMN_RULE_TOPTEN_BY_VALUE, self::AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT,
    ];

    /** @var PHPExcel_Worksheet_AutoFilter_Column|null */
    private $parent;

    /** @var string */
    private $ruleType = self::AUTOFILTER_RULETYPE_FILTER;

    /** @var mixed ["year" => 2026, "month" => 12] for a date group */
    private $value = '';

    /** @var string */
    private $operator = self::AUTOFILTER_COLUMN_RULE_EQUAL;

    /** @var string|null */
    private $grouping = '';

    public function __construct(?PHPExcel_Worksheet_AutoFilter_Column $pParent = null)
    {
        $this->parent = $pParent;
    }

    public function getRuleType()
    {
        return $this->ruleType;
    }

    public function setRuleType($pRuleType = self::AUTOFILTER_RULETYPE_FILTER)
    {
        if (!in_array($pRuleType, self::RULE_TYPES, true)) {
            throw new PHPExcel_Exception('Invalid rule type for column AutoFilter Rule.');
        }
        $this->ruleType = $pRuleType;

        return $this;
    }

    public function getValue()
    {
        return $this->value;
    }

    public function setValue($pValue = '')
    {
        if (is_array($pValue)) {
            $parts = array_flip(['year', 'month', 'day', 'hour', 'minute', 'second']);
            $pValue = array_intersect_key(array_change_key_case($pValue), $parts);
            if (!$pValue) {
                throw new PHPExcel_Exception('Invalid rule value for column AutoFilter Rule.');
            }
            $pValue = array_replace(array_intersect_key($parts, $pValue), $pValue);  // in the order year → second
            $given = array_filter($pValue, static function ($part) {
                return $part !== '' && $part !== null;
            });
            $this->grouping = (string) (array_keys($given) ? array_keys($given)[count($given) - 1] : '');
        }
        $this->value = $pValue;

        return $this;
    }

    public function getOperator()
    {
        return $this->operator;
    }

    public function setOperator($pOperator = self::AUTOFILTER_COLUMN_RULE_EQUAL)
    {
        if (!in_array($pOperator, self::OPERATORS, true)) {
            throw new PHPExcel_Exception('Invalid operator for column AutoFilter Rule.');
        }
        $this->operator = $pOperator;

        return $this;
    }

    public function getGrouping()
    {
        return $this->grouping;
    }

    public function setGrouping($pGrouping = null)
    {
        $this->grouping = $pGrouping;

        return $this;
    }

    public function setRule($pOperator = self::AUTOFILTER_COLUMN_RULE_EQUAL, $pValue = '', $pGrouping = null)
    {
        $this->setOperator($pOperator);
        $this->setValue($pValue);
        if ($pGrouping !== null) {
            $this->setGrouping($pGrouping);
        }

        return $this;
    }

    public function getParent()
    {
        return $this->parent;
    }

    public function setParent(?PHPExcel_Worksheet_AutoFilter_Column $pParent = null)
    {
        $this->parent = $pParent;

        return $this;
    }

    public function __clone()
    {
        $this->parent = null;
    }
}
