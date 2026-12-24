<?php

class PHPExcel_Worksheet_AutoFilter_Column
{
    public const AUTOFILTER_FILTERTYPE_FILTER = 'filters';
    public const AUTOFILTER_FILTERTYPE_CUSTOMFILTER = 'customFilters';
    public const AUTOFILTER_FILTERTYPE_DYNAMICFILTER = 'dynamicFilter';
    public const AUTOFILTER_FILTERTYPE_TOPTENFILTER = 'top10';

    public const AUTOFILTER_COLUMN_JOIN_AND = 'and';
    public const AUTOFILTER_COLUMN_JOIN_OR = 'or';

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
        $pColumn = strtoupper((string) $pColumn);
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
        $pJoin = strtolower((string) $pJoin);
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
