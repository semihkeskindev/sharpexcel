<?php

namespace SharpExcel\Compat;

/**
 * Motordaki veriye tutunan nesneler serileştirilemez; dışarıdan gelen bir metinden de kurulamaz.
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
