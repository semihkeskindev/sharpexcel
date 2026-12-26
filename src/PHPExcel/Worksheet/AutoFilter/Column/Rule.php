<?php

class PHPExcel_Worksheet_AutoFilter_Column_Rule
{
    public const AUTOFILTER_RULETYPE_FILTER = 'filter';
    public const AUTOFILTER_RULETYPE_DATEGROUP = 'dateGroupItem';
    public const AUTOFILTER_RULETYPE_CUSTOMFILTER = 'customFilter';
    public const AUTOFILTER_RULETYPE_DYNAMICFILTER = 'dynamicFilter';
    public const AUTOFILTER_RULETYPE_TOPTENFILTER = 'top10Filter';

    public const AUTOFILTER_RULETYPE_DATEGROUP_YEAR = 'year';
    public const AUTOFILTER_RULETYPE_DATEGROUP_MONTH = 'month';
    public const AUTOFILTER_RULETYPE_DATEGROUP_DAY = 'day';
    public const AUTOFILTER_RULETYPE_DATEGROUP_HOUR = 'hour';
    public const AUTOFILTER_RULETYPE_DATEGROUP_MINUTE = 'minute';
    public const AUTOFILTER_RULETYPE_DATEGROUP_SECOND = 'second';

    public const AUTOFILTER_RULETYPE_DYNAMIC_YESTERDAY = 'yesterday';
    public const AUTOFILTER_RULETYPE_DYNAMIC_TODAY = 'today';
    public const AUTOFILTER_RULETYPE_DYNAMIC_TOMORROW = 'tomorrow';
    public const AUTOFILTER_RULETYPE_DYNAMIC_YEARTODATE = 'yearToDate';
    public const AUTOFILTER_RULETYPE_DYNAMIC_THISYEAR = 'thisYear';
    public const AUTOFILTER_RULETYPE_DYNAMIC_THISQUARTER = 'thisQuarter';
    public const AUTOFILTER_RULETYPE_DYNAMIC_THISMONTH = 'thisMonth';
    public const AUTOFILTER_RULETYPE_DYNAMIC_THISWEEK = 'thisWeek';
    public const AUTOFILTER_RULETYPE_DYNAMIC_LASTYEAR = 'lastYear';
    public const AUTOFILTER_RULETYPE_DYNAMIC_LASTQUARTER = 'lastQuarter';
    public const AUTOFILTER_RULETYPE_DYNAMIC_LASTMONTH = 'lastMonth';
    public const AUTOFILTER_RULETYPE_DYNAMIC_LASTWEEK = 'lastWeek';
    public const AUTOFILTER_RULETYPE_DYNAMIC_NEXTYEAR = 'nextYear';
    public const AUTOFILTER_RULETYPE_DYNAMIC_NEXTQUARTER = 'nextQuarter';
    public const AUTOFILTER_RULETYPE_DYNAMIC_NEXTMONTH = 'nextMonth';
    public const AUTOFILTER_RULETYPE_DYNAMIC_NEXTWEEK = 'nextWeek';
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_1 = 'M1';
    public const AUTOFILTER_RULETYPE_DYNAMIC_JANUARY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_1;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_2 = 'M2';
    public const AUTOFILTER_RULETYPE_DYNAMIC_FEBRUARY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_2;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_3 = 'M3';
    public const AUTOFILTER_RULETYPE_DYNAMIC_MARCH = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_3;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_4 = 'M4';
    public const AUTOFILTER_RULETYPE_DYNAMIC_APRIL = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_4;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_5 = 'M5';
    public const AUTOFILTER_RULETYPE_DYNAMIC_MAY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_5;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_6 = 'M6';
    public const AUTOFILTER_RULETYPE_DYNAMIC_JUNE = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_6;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_7 = 'M7';
    public const AUTOFILTER_RULETYPE_DYNAMIC_JULY = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_7;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_8 = 'M8';
    public const AUTOFILTER_RULETYPE_DYNAMIC_AUGUST = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_8;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_9 = 'M9';
    public const AUTOFILTER_RULETYPE_DYNAMIC_SEPTEMBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_9;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_10 = 'M10';
    public const AUTOFILTER_RULETYPE_DYNAMIC_OCTOBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_10;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_11 = 'M11';
    public const AUTOFILTER_RULETYPE_DYNAMIC_NOVEMBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_11;
    public const AUTOFILTER_RULETYPE_DYNAMIC_MONTH_12 = 'M12';
    public const AUTOFILTER_RULETYPE_DYNAMIC_DECEMBER = self::AUTOFILTER_RULETYPE_DYNAMIC_MONTH_12;
    public const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_1 = 'Q1';
    public const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_2 = 'Q2';
    public const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_3 = 'Q3';
    public const AUTOFILTER_RULETYPE_DYNAMIC_QUARTER_4 = 'Q4';
    public const AUTOFILTER_RULETYPE_DYNAMIC_ABOVEAVERAGE = 'aboveAverage';
    public const AUTOFILTER_RULETYPE_DYNAMIC_BELOWAVERAGE = 'belowAverage';

    public const AUTOFILTER_COLUMN_RULE_EQUAL = 'equal';
    public const AUTOFILTER_COLUMN_RULE_NOTEQUAL = 'notEqual';
    public const AUTOFILTER_COLUMN_RULE_GREATERTHAN = 'greaterThan';
    public const AUTOFILTER_COLUMN_RULE_GREATERTHANOREQUAL = 'greaterThanOrEqual';
    public const AUTOFILTER_COLUMN_RULE_LESSTHAN = 'lessThan';
    public const AUTOFILTER_COLUMN_RULE_LESSTHANOREQUAL = 'lessThanOrEqual';
    public const AUTOFILTER_COLUMN_RULE_TOPTEN_BY_VALUE = 'byValue';
    public const AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT = 'byPercent';
    public const AUTOFILTER_COLUMN_RULE_TOPTEN_TOP = 'top';
    public const AUTOFILTER_COLUMN_RULE_TOPTEN_BOTTOM = 'bottom';

    private const RULE_TYPES = [
        self::AUTOFILTER_RULETYPE_FILTER, self::AUTOFILTER_RULETYPE_DATEGROUP, self::AUTOFILTER_RULETYPE_CUSTOMFILTER,
        self::AUTOFILTER_RULETYPE_DYNAMICFILTER, self::AUTOFILTER_RULETYPE_TOPTENFILTER,
    ];

    private const OPERATORS = [
        self::AUTOFILTER_COLUMN_RULE_EQUAL, self::AUTOFILTER_COLUMN_RULE_NOTEQUAL, self::AUTOFILTER_COLUMN_RULE_GREATERTHAN,
        self::AUTOFILTER_COLUMN_RULE_GREATERTHANOREQUAL, self::AUTOFILTER_COLUMN_RULE_LESSTHAN, self::AUTOFILTER_COLUMN_RULE_LESSTHANOREQUAL,
        self::AUTOFILTER_COLUMN_RULE_TOPTEN_BY_VALUE, self::AUTOFILTER_COLUMN_RULE_TOPTEN_PERCENT,
    ];

    private const GROUPINGS = '/^(year|month|day|hour|minute|second|top|bottom|M([1-9]|1[0-2])|Q[1-4]|yesterday|today|tomorrow|yearToDate'
        . '|(this|last|next)(Year|Quarter|Month|Week)|(above|below)Average)$/D';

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
        $operator = $pOperator ?: self::AUTOFILTER_COLUMN_RULE_EQUAL;
        if (!in_array($operator, self::OPERATORS, true)) {
            throw new PHPExcel_Exception('Invalid operator for column AutoFilter Rule.');
        }
        $this->operator = $operator;

        return $this;
    }

    public function getGrouping()
    {
        return $this->grouping;
    }

    public function setGrouping($pGrouping = null)
    {
        if ($pGrouping !== null && !preg_match(self::GROUPINGS, (string) $pGrouping)) {
            throw new PHPExcel_Exception('Invalid rule type for column AutoFilter Rule.');
        }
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
