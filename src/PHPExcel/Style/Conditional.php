<?php

/** Conditional formatting rule. */
class PHPExcel_Style_Conditional implements PHPExcel_IComparable
{
    public const CONDITION_NONE = 'none';
    public const CONDITION_CELLIS = 'cellIs';
    public const CONDITION_CONTAINSTEXT = 'containsText';
    public const CONDITION_EXPRESSION = 'expression';

    public const OPERATOR_NONE = '';
    public const OPERATOR_BEGINSWITH = 'beginsWith';
    public const OPERATOR_ENDSWITH = 'endsWith';
    public const OPERATOR_EQUAL = 'equal';
    public const OPERATOR_GREATERTHAN = 'greaterThan';
    public const OPERATOR_GREATERTHANOREQUAL = 'greaterThanOrEqual';
    public const OPERATOR_LESSTHAN = 'lessThan';
    public const OPERATOR_LESSTHANOREQUAL = 'lessThanOrEqual';
    public const OPERATOR_NOTEQUAL = 'notEqual';
    public const OPERATOR_CONTAINSTEXT = 'containsText';
    public const OPERATOR_NOTCONTAINS = 'notContains';
    public const OPERATOR_BETWEEN = 'between';

    /** Text rules: operator → rule type in the engine */
    private const TEXT_RULES = [
        self::OPERATOR_CONTAINSTEXT => 'containsText', self::OPERATOR_NOTCONTAINS => 'notContainsText',
        self::OPERATOR_BEGINSWITH => 'beginsWith', self::OPERATOR_ENDSWITH => 'endsWith',
    ];

    /** @var string */
    private $conditionType = self::CONDITION_NONE;

    /** @var string */
    private $operatorType = self::OPERATOR_NONE;

    /** @var string|null */
    private $text;

    /** @var array */
    private $condition = [];

    /** @var PHPExcel_Style */
    private $style;

    /** @var array properties read from the file that this class does not expose (color scale, icon set...) */
    private $extra = [];

    public function __construct()
    {
        $this->style = PHPExcel_Style::ofArray([], true);
    }

    /** @internal */
    public function export(): array
    {
        $rule = [
            'type' => $this->conditionType,
            'formulas' => array_map('strval', array_values($this->condition)),
            'text' => (string) $this->text,
            'style' => $this->style->export(),
        ] + $this->extra;
        $comparesCell = $this->conditionType === self::CONDITION_CELLIS;
        if ($this->conditionType === self::CONDITION_CONTAINSTEXT || ($comparesCell && isset(self::TEXT_RULES[$this->operatorType]))) {
            $rule['type'] = self::TEXT_RULES[$this->operatorType] ?? 'containsText';
            if ($rule['text'] === '' && $rule['formulas']) {
                $rule['text'] = trim($rule['formulas'][0], '"');
            }
            $rule['formulas'] = [];
        } elseif ($comparesCell && $this->operatorType !== self::OPERATOR_NONE) {
            $rule['operator'] = $this->operatorType;
        }

        return $rule;
    }

    /** @internal */
    public function import(array $values): void
    {
        $operator = array_search($values['type'], self::TEXT_RULES, true);
        $this->conditionType = $operator === false ? $values['type'] : self::CONDITION_CONTAINSTEXT;
        $this->operatorType = $operator === false ? ($values['type'] === self::CONDITION_CELLIS ? $values['operator'] : self::OPERATOR_NONE) : $operator;
        $this->condition = $values['formulas'];
        $this->text = $values['text'] === '' ? null : $values['text'];
        $this->style = PHPExcel_Style::ofArray($values['style'], true);
        $this->extra = array_diff_key($values, array_flip(['type', 'operator', 'formulas', 'text', 'style']));
    }

    public function getConditionType()
    {
        return $this->conditionType;
    }

    public function setConditionType($pValue = self::CONDITION_NONE)
    {
        $this->conditionType = (string) $pValue;

        return $this;
    }

    public function getOperatorType()
    {
        return $this->operatorType;
    }

    public function setOperatorType($pValue = self::OPERATOR_NONE)
    {
        $this->operatorType = (string) $pValue;

        return $this;
    }

    public function getText()
    {
        return $this->text;
    }

    public function setText($value = null)
    {
        $this->text = $value;

        return $this;
    }

    public function getCondition()
    {
        return $this->condition[0] ?? null;
    }

    public function setCondition($pValue = '')
    {
        return $this->setConditions($pValue);
    }

    public function getConditions()
    {
        return $this->condition;
    }

    /** @param string|string[] $pValue formulas without "="; two of them for "between" */
    public function setConditions($pValue)
    {
        $this->condition = is_array($pValue) ? array_values($pValue) : [$pValue];

        return $this;
    }

    public function addCondition($pValue = '')
    {
        $this->condition[] = $pValue;

        return $this;
    }

    public function getStyle()
    {
        return $this->style;
    }

    public function setStyle(?PHPExcel_Style $pValue = null)
    {
        $this->style = $pValue ?? PHPExcel_Style::ofArray([], true);

        return $this;
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . __CLASS__);
    }

    public function __clone()
    {
        $this->style = clone $this->style;
    }
}
