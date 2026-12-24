<?php

use SharpExcel\Compat\Book;

/**
 * Reads HTML tables; exports with the extension .xls that really contain HTML end up here too.
 *
 * External resources such as pictures and style sheets are never opened, and cells starting with "=" do not
 * become formulas. Consecutive tables are placed below each other on the same sheet, with an empty row in
 * between.
 */
class PHPExcel_Reader_HTML extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    private const MAX_ROWS = 1048576;
    private const MAX_COLUMNS = 16384;

    /** @var string|null */
    private $inputEncoding;

    /** @var int */
    private $sheetIndex = 0;

    public function setInputEncoding($pValue = 'ANSI')
    {
        $this->inputEncoding = $pValue;

        return $this;
    }

    public function getInputEncoding()
    {
        return $this->inputEncoding ?? 'ANSI';
    }

    public function getSheetIndex()
    {
        return $this->sheetIndex;
    }

    public function setSheetIndex($pValue = 0)
    {
        $this->sheetIndex = (int) $pValue;

        return $this;
    }

    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        return $this->copyValues($this->load($pFilename)->getActiveSheet(), $objPHPExcel, $this->sheetIndex);
    }

    public function listWorksheetNames($pFilename)
    {
        return ['Worksheet'];
    }

    /**
     * Converts the content to UTF-8; if it does not state an encoding and is not UTF-8, it is taken for
     * windows-1252.
     */
    private function toUtf8(string $html): string
    {
        if (preg_match('/^(?:\xFF\xFE|\xFE\xFF)/', $html)) {
            return PHPExcel_Shared_String::ConvertEncoding(substr($html, 2), 'UTF-8', $html[0] === "\xFF" ? 'UTF-16LE' : 'UTF-16BE');
        }
        if (PHPExcel_Shared_String::IsUTF8($html)) {
            return preg_replace('/^\xEF\xBB\xBF/', '', $html);
        }
        $charset = $this->inputEncoding;
        if ($charset === null || $charset === 'ANSI') {
            $charset = preg_match('/<meta[^>]+charset\s*=\s*["\']?([\w\-]+)/i', substr($html, 0, 4096), $m) && !preg_match('/^utf-?8$/i', $m[1]) ? $m[1] : 'windows-1252';
        }

        return PHPExcel_Shared_String::ConvertEncoding($html, 'UTF-8', $charset);
    }

    public function loadString(string $data): PHPExcel
    {
        if (!class_exists(DOMDocument::class)) {
            throw new PHPExcel_Reader_Exception('Reading HTML files needs the PHP dom extension.');
        }
        $html = $this->toUtf8($data);
        if (!preg_match('/<\s*(?:html|body|table|tr|div|p)\b/i', $html)) {
            throw new PHPExcel_Reader_Exception('The file is not an HTML document.');
        }
        $document = new DOMDocument();
        $previous = libxml_use_internal_errors(true);
        // The encoding declaration takes precedence over the (now wrong) <meta charset> in the document.
        $loaded = $document->loadHTML('<?xml encoding="UTF-8">' . $html, LIBXML_NONET | LIBXML_COMPACT);
        libxml_clear_errors();
        libxml_use_internal_errors($previous);
        if (!$loaded) {
            throw new PHPExcel_Reader_Exception('The HTML document could not be parsed.');
        }

        $book = Book::create();
        $sheet = $book->native->getSheet(0);
        $sheet->setTitle('Worksheet');
        $row = 1;
        $xpath = new DOMXPath($document);
        // Nested tables are read as the text of the cell they are in.
        $tables = $xpath->query('//table[not(ancestor::table)]');
        foreach ($tables as $table) {
            $row = $this->readTable($sheet, $xpath, $table, $row) + 1;
        }
        if ($tables->length === 0) {
            foreach (preg_split('/\n+/', $this->textOf($document->documentElement), -1, PREG_SPLIT_NO_EMPTY) as $line) {
                $sheet->setValue('A' . $row++, $line, 'data');
            }
        }

        return PHPExcel::wrap($book);
    }

    /** @return int the first row after the table */
    private function readTable(SharpExcel\Worksheet $sheet, DOMXPath $xpath, DOMElement $table, int $row): int
    {
        $covered = [];  // row => [column => true]: places covered by a rowspan from above
        foreach ($xpath->query('./tr | ./thead/tr | ./tbody/tr | ./tfoot/tr', $table) as $line) {
            if ($row > self::MAX_ROWS) {
                throw new PHPExcel_Reader_Exception('The HTML table has too many rows.');
            }
            $column = 1;
            foreach ($xpath->query('./td | ./th', $line) as $cell) {
                while (isset($covered[$row][$column])) {
                    ++$column;
                }
                $width = max(1, min((int) $cell->getAttribute('colspan'), self::MAX_COLUMNS));
                $height = max(1, min((int) $cell->getAttribute('rowspan'), 65535));
                if ($column + $width - 1 > self::MAX_COLUMNS) {
                    throw new PHPExcel_Reader_Exception('The HTML table has too many columns.');
                }
                $coordinate = PHPExcel_Cell::stringFromColumnIndex($column - 1) . $row;
                if ($this->readFilter->readCell(PHPExcel_Cell::stringFromColumnIndex($column - 1), $row, 'Worksheet')) {
                    $this->readCell($sheet, $xpath, $cell, $coordinate);
                }
                if ($width > 1 || $height > 1) {
                    $sheet->merge($coordinate . ':' . PHPExcel_Cell::stringFromColumnIndex($column + $width - 2) . min($row + $height - 1, self::MAX_ROWS));
                    if ($width * $height > 1000000) {
                        throw new PHPExcel_Reader_Exception('The HTML table spans too many cells.');
                    }
                    for ($r = $row + 1; $r < $row + $height; ++$r) {
                        $covered[$r] = ($covered[$r] ?? []) + array_fill($column, $width, true);
                    }
                }
                $column += $width;
            }
            unset($covered[$row]);
            ++$row;
        }

        return $row;
    }

    private function readCell(SharpExcel\Worksheet $sheet, DOMXPath $xpath, DOMElement $cell, string $coordinate): void
    {
        $text = $this->textOf($cell);
        if ($text !== '') {
            $sheet->setValue($coordinate, $text, 'data');
        }
        if ($this->readDataOnly) {
            return;
        }
        $style = [];
        if ($cell->nodeName === 'th' || $xpath->query('./b | ./strong', $cell)->length > 0) {
            $style['font']['bold'] = true;
        }
        if ($xpath->query('./i | ./em', $cell)->length > 0) {
            $style['font']['italic'] = true;
        }
        if (strpos($text, "\n") !== false) {
            $style['alignment']['wrap'] = true;
        }
        $link = $xpath->query('.//a[@href]', $cell)->item(0);
        if ($link && preg_match('~^(?:https?://|mailto:)~i', trim($link->getAttribute('href')))) {
            $sheet->setHyperlink($coordinate, trim($link->getAttribute('href')));
            $style['font'] = ($style['font'] ?? []) + ['underline' => 'single', 'color' => ['argb' => 'FF0000FF']];
        }
        if ($style) {
            $sheet->applyStyle($coordinate, $style);
        }
    }

    /** Collapses white space the way browsers do; <br> and block elements become line breaks. */
    private function textOf(DOMNode $node): string
    {
        $text = '';
        $stack = [$node];
        while ($stack) {
            $current = array_pop($stack);
            if (is_string($current)) {
                $text .= $current;
            } elseif ($current instanceof DOMText) {
                $text .= preg_replace('/[ \t\r\n\f]+/', ' ', $current->data);
            } elseif ($current instanceof DOMElement && !in_array($current->nodeName, ['script', 'style', 'head'], true)) {
                if ($current->nodeName === 'br') {
                    $text .= "\n";
                }
                $block = $current !== $node && in_array($current->nodeName, ['p', 'div', 'li', 'tr', 'table', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6'], true);
                if ($block) {
                    $stack[] = "\n";
                }
                for ($child = $current->lastChild; $child; $child = $child->previousSibling) {
                    $stack[] = $child;
                    if (in_array($child->nodeName, ['td', 'th'], true)) {
                        $stack[] = ' ';
                    }
                }
            }
        }
        $lines = array_map('trim', explode("\n", str_replace("\u{A0}", ' ', $text)));

        return trim(implode("\n", array_filter($lines, 'strlen')));
    }
}
