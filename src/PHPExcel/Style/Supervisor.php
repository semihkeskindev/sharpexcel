<?php

use SharpExcel\Compat\ArrayStyle;
use SharpExcel\Compat\RangeStyle;
use SharpExcel\Compat\StyleStore;

/**
 * Common base of the style objects. For cell styles, reads and writes go directly to the engine; objects
 * created with `new` or cloned keep their values themselves.
 */
abstract class PHPExcel_Style_Supervisor
{
    /** The branch of this object in the root style */
    protected const BRANCH = [];

    /** @var StyleStore */
    protected $store;

    /** @var string[] the keys that lead from the root to this object */
    protected $path;

    /** @var PHPExcel_Style|PHPExcel_Style_Supervisor|null */
    protected $parent;

    /** @var array<string, ReflectionClass> */
    private static $classes = [];

    public function __construct($isSupervisor = false, $isConditional = false)
    {
        $this->store = new ArrayStyle([], (bool) $isConditional);
        $this->path = static::BRANCH;
    }

    /** Another style object that looks at the same store. */
    protected function part(string $class, array $path): self
    {
        $reflection = self::$classes[$class] ?? self::$classes[$class] = new ReflectionClass($class);
        $part = $reflection->newInstanceWithoutConstructor();
        $part->store = $this->store;
        $part->path = $path;
        $part->parent = $this;

        return $part;
    }

    /**
     * Values in the branch of the object.
     *
     * @internal
     */
    public function export(): array
    {
        $values = $this->store->read();
        foreach ($this->path as $key) {
            $values = $values[$key] ?? [];
        }

        return $values;
    }

    /** @return mixed null for a property not given in a conditional format */
    protected function get(string $name)
    {
        return $this->export()[$name] ?? null;
    }

    /** @return $this */
    protected function set(string $name, $value)
    {
        return $this->change([$name => $value]);
    }

    /** @return $this */
    protected function change(array $values)
    {
        $this->store->write($this->getStyleArray($values));

        return $this;
    }

    /** Wraps values into their place in the root style: ['font' => $array] for Font. */
    public function getStyleArray($array)
    {
        foreach (array_reverse($this->path) as $key) {
            $array = [$key => $array];
        }

        return $array;
    }

    public function applyFromArray($pStyles = null)
    {
        if (!is_array($pStyles)) {
            throw new PHPExcel_Exception('Invalid style array passed.');
        }

        return $this->change($pStyles);
    }

    public function bindParent($parent, $parentPropertyName = null)
    {
        $this->parent = $parent;

        return $this;
    }

    /** Is it attached to a range of cells? */
    public function getIsSupervisor()
    {
        return $this->store instanceof RangeStyle;
    }

    public function getSharedComponent()
    {
        return $this;
    }

    public function getActiveSheet()
    {
        return $this->store instanceof RangeStyle ? $this->store->worksheet : null;
    }

    public function getSelectedCells()
    {
        return $this->store instanceof RangeStyle ? $this->store->ranges : 'A1';
    }

    public function getActiveCell()
    {
        return strtok($this->getSelectedCells(), ': ');
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . static::class);
    }

    /** A clone takes the current values of the source and becomes independent of the cell. */
    public function __clone()
    {
        $conditional = $this->store instanceof ArrayStyle && $this->store->conditional;
        $this->store = new ArrayStyle($this->getStyleArray($this->export()), $conditional);
        $this->parent = null;
    }
}
