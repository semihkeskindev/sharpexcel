<?php

namespace SharpExcel\Compat;

/**
 * Default style of the workbook.
 *
 * @internal
 */
final class DefaultStyle extends StyleStore
{
    /** @var Book */
    private $book;

    public function __construct(Book $book)
    {
        $this->book = $book;
    }

    public function read(): array
    {
        return $this->book->style(0);
    }

    public function write(array $changes): void
    {
        $this->book->applyDefaultStyle($changes);
    }

    public function indexIn(Book $book): ?int
    {
        return $book === $this->book ? 0 : null;
    }
}
