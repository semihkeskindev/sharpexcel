<?php

namespace SharpExcel\Compat;

/**
 * Bir stilin durduğu yer. Stil nesneleri (yazı tipi, dolgu...) değer tutmaz; buradaki dizinin
 * hangi dalına baktıklarını bilirler. Dizi, applyFromArray biçimindedir.
 *
 * @internal
 */
abstract class StyleStore
{
    /** Stilin tamamı. Aralıkta ilk hücrenin stili. */
    abstract public function read(): array;

    /** Yalnızca verilen özellikleri değiştirir. */
    abstract public function write(array $changes): void;

    /** Bu kitaptaki stil numarası; stil başka yerdeyse null. */
    public function indexIn(Book $book): ?int
    {
        return null;
    }
}
