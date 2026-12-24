<?php

namespace SharpExcel\Compat;

/**
 * Objects that hold on to data in the engine cannot be serialized, nor be created from text that comes from
 * outside.
 *
 * @internal
 */
trait NotSerializable
{
    public function __serialize(): array
    {
        throw new \PHPExcel_Exception(static::class . ' objects cannot be serialized; use a writer to store the workbook.');
    }

    public function __unserialize(array $data): void
    {
        throw new \PHPExcel_Exception(static::class . ' objects cannot be unserialized.');
    }
}
