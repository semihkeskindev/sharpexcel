<?php

/** What row and column properties have in common; if attached to a sheet, the values live in the engine. */
abstract class PHPExcel_Worksheet_Dimension
{
    /** @var PHPExcel_Worksheet|null */
    protected $worksheet;

    /** @var int|null number starting at 1; null is the default of the sheet */
    protected $index;

    /** @var array while not attached to a sheet */
    protected $values = [];

    public function __construct($initialValue = null)
    {
    }

    /** @internal */
    public static function of(PHPExcel_Worksheet $worksheet, ?int $index): self
    {
        $dimension = new static();
        $dimension->worksheet = $worksheet;
        $dimension->index = $index;

        return $dimension;
    }

    abstract protected function read(): array;

    abstract protected function write(array $values): void;

    protected function get(string $name, $default)
    {
        return ($this->worksheet ? $this->read() : $this->values)[$name] ?? $default;
    }

    /** @return $this */
    protected function set(string $name, $value)
    {
        if ($this->worksheet) {
            $this->write([$name => $value]);
        } else {
            $this->values[$name] = $value;
        }

        return $this;
    }

    public function getVisible()
    {
        return $this->get('visible', true);
    }

    public function setVisible($pValue = true)
    {
        return $this->set('visible', (bool) $pValue);
    }

    public function getOutlineLevel()
    {
        return $this->get('outlineLevel', 0);
    }

    /** Outline level: 0-7 */
    public function setOutlineLevel($pValue)
    {
        if ($pValue < 0 || $pValue > 7) {
            throw new PHPExcel_Exception('Outline level must range between 0 and 7.');
        }

        return $this->set('outlineLevel', (int) $pValue);
    }

    public function getCollapsed()
    {
        return $this->get('collapsed', false);
    }

    public function setCollapsed($pValue = true)
    {
        return $this->set('collapsed', (bool) $pValue);
    }

    public function getXfIndex()
    {
        return $this->get('style', 0);
    }

    public function setXfIndex($pValue = 0)
    {
        return $this->set('style', (int) $pValue);
    }

    public function __clone()
    {
        if ($this->worksheet) {
            $this->values = $this->read();
            $this->worksheet = null;
        }
    }
}
