<?php

class PHPExcel_Cell_DataValidation
{
    public const TYPE_NONE = 'none';
    public const TYPE_CUSTOM = 'custom';
    public const TYPE_DATE = 'date';
    public const TYPE_DECIMAL = 'decimal';
    public const TYPE_LIST = 'list';
    public const TYPE_TEXTLENGTH = 'textLength';
    public const TYPE_TIME = 'time';
    public const TYPE_WHOLE = 'whole';

    public const STYLE_STOP = 'stop';
    public const STYLE_WARNING = 'warning';
    public const STYLE_INFORMATION = 'information';

    public const OPERATOR_BETWEEN = 'between';
    public const OPERATOR_EQUAL = 'equal';
    public const OPERATOR_GREATERTHAN = 'greaterThan';
    public const OPERATOR_GREATERTHANOREQUAL = 'greaterThanOrEqual';
    public const OPERATOR_LESSTHAN = 'lessThan';
    public const OPERATOR_LESSTHANOREQUAL = 'lessThanOrEqual';
    public const OPERATOR_NOTBETWEEN = 'notBetween';
    public const OPERATOR_NOTEQUAL = 'notEqual';

    /** @var array */
    private $values = [
        'type' => self::TYPE_NONE, 'operator' => '', 'errorStyle' => self::STYLE_STOP, 'formula1' => '', 'formula2' => '',
        'errorTitle' => '', 'error' => '', 'promptTitle' => '', 'prompt' => '',
        'allowBlank' => false, 'showDropDown' => false, 'showInputMessage' => false, 'showErrorMessage' => false,
    ];

    public function __construct()
    {
    }

    /** @internal */
    public function export(): array
    {
        return $this->values;
    }

    /** @internal */
    public function import(array $values): void
    {
        if (in_array($values['type'] ?? '', [self::TYPE_NONE, self::TYPE_LIST, self::TYPE_CUSTOM], true)) {
            $values['operator'] = '';  // these types have no comparison
        }
        $this->values = array_intersect_key($values, $this->values) + $this->values;
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function getFormula1()
    {
        return $this->values['formula1'];
    }

    /** For a list: '"Yes,No"' or 'Settings!$A$1:$A$5'. */
    public function setFormula1($value = '')
    {
        return $this->set('formula1', (string) $value);
    }

    public function getFormula2()
    {
        return $this->values['formula2'];
    }

    public function setFormula2($value = '')
    {
        return $this->set('formula2', (string) $value);
    }

    public function getType()
    {
        return $this->values['type'];
    }

    public function setType($value = self::TYPE_NONE)
    {
        return $this->set('type', (string) $value);
    }

    public function getErrorStyle()
    {
        return $this->values['errorStyle'];
    }

    public function setErrorStyle($value = self::STYLE_STOP)
    {
        return $this->set('errorStyle', (string) $value);
    }

    public function getOperator()
    {
        return $this->values['operator'];
    }

    public function setOperator($value = '')
    {
        return $this->set('operator', (string) $value);
    }

    public function getAllowBlank()
    {
        return $this->values['allowBlank'];
    }

    public function setAllowBlank($value = false)
    {
        return $this->set('allowBlank', (bool) $value);
    }

    public function getShowDropDown()
    {
        return $this->values['showDropDown'];
    }

    public function setShowDropDown($value = false)
    {
        return $this->set('showDropDown', (bool) $value);
    }

    public function getShowInputMessage()
    {
        return $this->values['showInputMessage'];
    }

    public function setShowInputMessage($value = false)
    {
        return $this->set('showInputMessage', (bool) $value);
    }

    public function getShowErrorMessage()
    {
        return $this->values['showErrorMessage'];
    }

    public function setShowErrorMessage($value = false)
    {
        return $this->set('showErrorMessage', (bool) $value);
    }

    public function getErrorTitle()
    {
        return $this->values['errorTitle'];
    }

    public function setErrorTitle($value = '')
    {
        return $this->set('errorTitle', (string) $value);
    }

    public function getError()
    {
        return $this->values['error'];
    }

    public function setError($value = '')
    {
        return $this->set('error', (string) $value);
    }

    public function getPromptTitle()
    {
        return $this->values['promptTitle'];
    }

    public function setPromptTitle($value = '')
    {
        return $this->set('promptTitle', (string) $value);
    }

    public function getPrompt()
    {
        return $this->values['prompt'];
    }

    public function setPrompt($value = '')
    {
        return $this->set('prompt', (string) $value);
    }

    public function getHashCode()
    {
        return md5(serialize($this->values) . __CLASS__);
    }

    public function __clone()
    {
    }
}
