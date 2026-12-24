<?php

namespace SharpExcel\Compat;

/**
 * Motordaki bir ayar grubunun PHP tarafındaki kopyası.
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

    /** @internal yalnızca bu grubun bildiği ayarları alır */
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
