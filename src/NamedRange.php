<?php

/** A name given to a range of cells. Can be used in formulas: =SUM(Sales) */
class PHPExcel_NamedRange
{
    /** @var string */
    private $name;

    /** @var PHPExcel_Worksheet|null */
    private $worksheet;

    /** @var string */
    private $range;

    /** @var bool */
    private $localOnly;

    /** @var PHPExcel_Worksheet|null the name is only valid on this sheet */
    private $scope;

    /** @var PHPExcel|null once added to a workbook, changes are written to the engine immediately */
    private $workbook;

    public function __construct($pName, PHPExcel_Worksheet $pWorksheet, $pRange = 'A1', $pLocalOnly = false, $pScope = null)
    {
        if ($pName === null || $pRange === null) {
            throw new PHPExcel_Exception('Parameters can not be null.');
        }
        $this->name = (string) $pName;
        $this->worksheet = $pWorksheet;
        $this->range = (string) $pRange;
        $this->localOnly = (bool) $pLocalOnly;
        $this->scope = $pLocalOnly ? ($pScope ?? $pWorksheet) : null;
    }

    /**
     * The object for a defined name of the engine if it refers to a range on a single sheet, otherwise null.
     *
     * @internal
     */
    public static function wrap(PHPExcel $workbook, array $name): ?self
    {
        [$title, $range] = PHPExcel_Worksheet::extractSheetTitle($name['formula'], true);
        $worksheet = $title === '' ? null : $workbook->getSheetByName($title);
        if (!$worksheet || !preg_match('/^\$?[A-Z]{1,3}\$?\d+(?::\$?[A-Z]{1,3}\$?\d+)?$/D', $range)) {
            return null;
        }
        $scope = $name['scope'] === null ? null : $workbook->getSheet($name['scope']);
        $namedRange = new self($name['name'], $worksheet, str_replace('$', '', $range), $scope !== null, $scope);
        $namedRange->workbook = $workbook;

        return $namedRange;
    }

    /** @internal */
    public function bindTo(PHPExcel $workbook): void
    {
        $this->workbook = $workbook;
        $this->store();
    }

    private function store(): void
    {
        if (!$this->workbook || !$this->worksheet) {
            return;
        }
        $title = "'" . str_replace("'", "''", $this->worksheet->getTitle()) . "'!";
        $blocks = [];
        foreach (PHPExcel_Cell::splitRange(strtoupper(str_replace('$', '', $this->range))) as $corners) {
            $blocks[] = $title . implode(':', array_map([PHPExcel_Cell::class, 'absoluteReference'], $corners));
        }
        $scope = $this->localOnly && $this->scope && $this->scope->isAdded() ? $this->scope->native() : null;
        $this->workbook->book()->native->setName($this->name, implode(',', $blocks), $scope);
    }

    /** Deletes the old entry in the engine and writes the change. */
    private function change(string $property, $value): self
    {
        if ($this->workbook) {
            $this->workbook->removeNamedRange($this->name, $this->localOnly ? $this->scope : null);
        }
        $this->$property = $value;
        $this->store();

        return $this;
    }

    public function getName()
    {
        return $this->name;
    }

    /** Formulas that use the old name do not change. */
    public function setName($value = null)
    {
        return $value === null ? $this : $this->change('name', (string) $value);
    }

    public function getWorksheet()
    {
        return $this->worksheet;
    }

    public function setWorksheet(?PHPExcel_Worksheet $value = null)
    {
        return $value === null ? $this : $this->change('worksheet', $value);
    }

    public function getRange()
    {
        return $this->range;
    }

    public function setRange($value = null)
    {
        return $value === null ? $this : $this->change('range', (string) $value);
    }

    public function getLocalOnly()
    {
        return $this->localOnly;
    }

    public function setLocalOnly($value = false)
    {
        $scope = $value ? ($this->scope ?? $this->worksheet) : null;
        $this->change('localOnly', (bool) $value);

        return $this->change('scope', $scope);
    }

    public function getScope()
    {
        return $this->scope;
    }

    public function setScope(?PHPExcel_Worksheet $value = null)
    {
        $this->change('localOnly', $value !== null);

        return $this->change('scope', $value);
    }

    public static function resolveRange($pNamedRange, PHPExcel_Worksheet $pSheet)
    {
        return $pSheet->getParent()->getNamedRange($pNamedRange, $pSheet);
    }

    public function __clone()
    {
        $this->workbook = null;
    }
}
