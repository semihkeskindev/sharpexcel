<?php

namespace SharpExcel\Compat;

/**
 * Copy on the PHP side of a group of settings in the engine.
 *
 * @internal
 */
trait Values
{
    /** @internal */
    public function export(): array
    {
        return $this->values;
    }

    /** @internal takes only the settings this group knows */
    public function import(array $values): void
    {
        $this->values = array_intersect_key($values, $this->values) + $this->values;
    }

    /** @return $this */
    private function set(string $name, $value)
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function __clone()
    {
    }
}
