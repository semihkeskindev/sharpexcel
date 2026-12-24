<?php

namespace SharpExcel\Compat;

/**
 * The place where a style is kept. Style objects (font, fill...) hold no values; they know which branch of this
 * array they look at. The array has the applyFromArray format.
 *
 * @internal
 */
abstract class StyleStore
{
    /** The whole style. For a range, the style of its first cell. */
    abstract public function read(): array;

    /** Changes only the given properties. */
    abstract public function write(array $changes): void;

    /** Style number in this workbook; null if the style is somewhere else. */
    public function indexIn(Book $book): ?int
    {
        return null;
    }
}
