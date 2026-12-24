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

    /** How often a cell that spans several rows may be taken into account; a small file must not keep PHP busy. */
    private const MAX_SPAN_CHECKS = 5000000;

    /** Font sizes of the headings outside the tables, as in PHPExcel */
    private const HEADINGS = ['h1' => 24, 'h2' => 18, 'h3' => 13.5, 'h4' => 12, 'h5' => 10, 'h6' => 7.5];

    /** Other elements whose text stands on lines of its own */
    private const BLOCKS = ['address', 'article', 'aside', 'blockquote', 'center', 'dd', 'div', 'dl', 'dt', 'fieldset', 'figcaption', 'figure', 'footer', 'form', 'header', 'legend', 'main', 'nav', 'pre', 'section'];

    /** @var string|null */
    private $inputEncoding;

    /** @var int */
    private $sheetIndex = 0;

    /** @var int */
    private $spanChecks = 0;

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
        return $this->load($pFilename)->getSheetNames();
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
        $html = str_replace("\0", '', $this->toUtf8($data));  // libxml would stop reading there
        if (!preg_match('/<\s*(?:html|body|table|tr|div|p)\b/i', $html)) {
            throw new PHPExcel_Reader_Exception('The file is not an HTML document.');
        }
        // The text is UTF-8 now, whatever the document says about itself.
        $html = preg_replace('/(<meta\b[^>]{0,1000}\bcharset\s{0,9}=\s{0,9}["\']?)[\w\-]+/i', '$1utf-8', $html) ?? $html;
        $document = new DOMDocument();
        $previous = libxml_use_internal_errors(true);
        $loaded = $document->loadHTML('<?xml encoding="UTF-8">' . $html, LIBXML_NONET | LIBXML_COMPACT);
        libxml_clear_errors();
        libxml_use_internal_errors($previous);
        if (!$loaded) {
            throw new PHPExcel_Reader_Exception('The HTML document could not be parsed.');
        }

        $book = Book::create();
        $sheet = $book->native->getSheet(0);
        $xpath = new DOMXPath($document);
        $title = $xpath->query('//title')->item(0);
        $sheet->setTitle($title ? self::sheetTitle($title->textContent) : 'Worksheet');
        if ($document->documentElement) {  // there is none if the whole document is a comment
            $this->spanChecks = 0;
            $this->readDocument($sheet, $xpath, $document->documentElement);
        }

        return PHPExcel::wrap($book);
    }

    /** The title of the page as far as it may be the name of a sheet: 31 UTF-16 units without * : / \ ? [ ]. */
    private static function sheetTitle(string $title): string
    {
        $title = trim((string) preg_replace('~[\s*:/\\\\?\[\]\x00-\x1F]+~u', ' ', $title), " '");
        while (strlen(PHPExcel_Shared_String::ConvertEncoding($title, 'UTF-16LE', 'UTF-8')) > 62) {
            $title = (string) preg_replace('/.$/su', '', PHPExcel_Shared_String::Substring($title, 0, 32));
        }
        $title = rtrim($title, " '");

        return $title === '' ? 'Worksheet' : $title;
    }

    /**
     * Reads the document from top to bottom: the tables cell by cell, and the text outside them into column A, one line
     * per row. Rows are counted as in PHPExcel: a paragraph or heading takes up a row even if it is empty, there is an
     * empty row before a list and after a table.
     */
    private function readDocument(SharpExcel\Worksheet $sheet, DOMXPath $xpath, DOMElement $root): void
    {
        $row = 1;
        $last = 0;  // the last row with text
        $text = '';
        $link = '';
        $write = function (array $font = []) use ($sheet, &$row, &$last, &$text, &$link): void {
            $line = trim((string) preg_replace('/[\s\x{A0}]+/u', ' ', $text));
            $url = $link;
            $text = $link = '';
            if ($line === '') {
                return;
            }
            $row = max($row, $last + 1);
            if ($row > self::MAX_ROWS) {
                throw new PHPExcel_Reader_Exception('The HTML document has too many rows.');
            }
            if ($this->readFilter->readCell('A', $row, $sheet->getTitle())) {
                $sheet->setValue("A$row", $line, 'data');
                $this->format($sheet, "A$row", $font ? ['font' => $font] : [], $url);
            }
            $last = $row;
        };

        $stack = [$root];
        while ($stack) {
            $node = array_pop($stack);
            if (is_string($node)) {  // the end of the element with this name
                $write(isset(self::HEADINGS[$node]) ? ['bold' => true, 'size' => self::HEADINGS[$node]] : []);
                if ($node !== 'li' && !in_array($node, self::BLOCKS, true)) {
                    ++$row;
                }
                continue;
            }
            if ($node instanceof DOMText) {
                $text .= $node->data;
                continue;
            }
            $name = $node->nodeName;
            if (!$node instanceof DOMElement || in_array($name, ['script', 'style', 'head', 'title'], true)) {
                continue;
            }
            if ($name === 'table') {
                $write();
                $row = $this->readTable($sheet, $xpath, $node, max($row, $last + 1)) + 1;
                continue;
            }
            if ($name === 'br') {
                $write();
                ++$row;
                continue;
            }
            if ($name === 'hr') {
                $write();
                if (!$this->readDataOnly && $row < self::MAX_ROWS) {
                    $sheet->applyStyle('A' . ($row + 1), ['borders' => ['bottom' => ['style' => 'thin', 'color' => ['argb' => 'FF000000']]]]);
                }
                $row += 3;
                continue;
            }
            if ($name === 'li' || $name === 'p' || $name === 'ul' || $name === 'ol' || isset(self::HEADINGS[$name]) || in_array($name, self::BLOCKS, true)) {
                $write();
                $row = $name === 'li' ? $row + 1 : max($row, $last + 1);
                $stack[] = $name;
            }
            if ($name === 'a' && $link === '') {
                $link = self::linkOf($node);
            }
            for ($child = $node->lastChild; $child; $child = $child->previousSibling) {
                $stack[] = $child;
            }
        }
        $write();
    }

    /** The address of a link that may be opened from a spreadsheet: web pages and e-mail, no javascript: or file:. */
    private static function linkOf(DOMElement $element): string
    {
        $url = trim($element->getAttribute('href'));

        return preg_match('~^(?:https?://|mailto:)~i', $url) ? $url : '';
    }

    private function format(SharpExcel\Worksheet $sheet, string $coordinate, array $style, string $link): void
    {
        if ($this->readDataOnly) {
            return;
        }
        if ($link !== '') {
            $sheet->setHyperlink($coordinate, $link);
            $style['font'] = ($style['font'] ?? []) + ['underline' => 'single', 'color' => ['argb' => 'FF0000FF']];
        }
        if ($style) {
            $sheet->applyStyle($coordinate, $style);
        }
    }

    /** @return int the first row after the table */
    private function readTable(SharpExcel\Worksheet $sheet, DOMXPath $xpath, DOMElement $table, int $row): int
    {
        $above = [];  // cells of the rows above that reach down to this one: [first column, last column, last row]
        $lines = $xpath->query('./tr | ./thead/tr | ./tbody/tr | ./tfoot/tr', $table);
        foreach ($lines as $number => $line) {
            if ($row > self::MAX_ROWS) {
                throw new PHPExcel_Reader_Exception('The HTML table has too many rows.');
            }
            $this->spanChecks += count($above);
            if ($this->spanChecks > self::MAX_SPAN_CHECKS) {
                throw new PHPExcel_Reader_Exception('The HTML document has too many cells that span several rows.');
            }
            $column = 1;
            $next = 0;
            $below = [];
            foreach ($xpath->query('./td | ./th', $line) as $cell) {
                for (; isset($above[$next]) && $above[$next][0] <= $column; ++$next) {
                    $column = max($column, $above[$next][1] + 1);
                }
                $width = max(1, min((int) $cell->getAttribute('colspan'), self::MAX_COLUMNS));
                $height = max(1, min((int) $cell->getAttribute('rowspan'), $lines->length - $number));  // it ends with the table
                if ($column + $width - 1 > self::MAX_COLUMNS) {
                    throw new PHPExcel_Reader_Exception('The HTML table has too many columns.');
                }
                $coordinate = PHPExcel_Cell::stringFromColumnIndex($column - 1) . $row;
                if ($this->readFilter->readCell(PHPExcel_Cell::stringFromColumnIndex($column - 1), $row, $sheet->getTitle())) {
                    $this->readCell($sheet, $xpath, $cell, $coordinate);
                }
                if ($height > 1) {
                    $below[] = [$column, $column + $width - 1, $row + $height - 1];
                }
                if ($width > 1 || $height > 1) {
                    $sheet->merge($coordinate . ':' . PHPExcel_Cell::stringFromColumnIndex($column + $width - 2) . min($row + $height - 1, self::MAX_ROWS));
                }
                $column += $width;
            }
            ++$row;
            $above = array_values(array_filter($above, static function (array $span) use ($row): bool {
                return $span[2] >= $row;
            }));
            if ($below) {
                $above = array_merge($above, $below);
                sort($above);
            }
        }

        return $row;
    }

    private function readCell(SharpExcel\Worksheet $sheet, DOMXPath $xpath, DOMElement $cell, string $coordinate): void
    {
        $text = $this->textOf($cell);
        if ($text !== '') {
            $sheet->setValue($coordinate, $text, 'data');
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
        $this->format($sheet, $coordinate, $style, $link instanceof DOMElement ? self::linkOf($link) : '');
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
                    $text .= "\n";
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
