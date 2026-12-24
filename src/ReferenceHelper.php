<?php

/** Calculates how formulas and addresses move when rows or columns are inserted. */
class PHPExcel_ReferenceHelper
{
    /** A cell, a range of cells, whole columns ("A:C") or whole rows ("1:3"), with an optional sheet name */
    private const REFERENCE = "~(?<![\\w.\$!:'\"])((?:'(?:[^']|'')*'|[\\w.]+)!)?(?:(\\\$?[A-Z]{1,3}\\\$?\\d{1,7})(?::(\\\$?[A-Z]{1,3}\\\$?\\d{1,7}))?|(\\\$?[A-Z]{1,3}):(\\\$?[A-Z]{1,3})|(\\\$?\\d{1,7}):(\\\$?\\d{1,7}))(?![\\w.(!:])~u";

    /** @var self|null */
    private static $instance;

    protected function __construct()
    {
    }

    public static function getInstance()
    {
        return self::$instance ?? self::$instance = new self();
    }

    public static function columnSort($a, $b)
    {
        return PHPExcel_Cell::columnIndexFromString($a) <=> PHPExcel_Cell::columnIndexFromString($b);
    }

    public static function columnReverseSort($a, $b)
    {
        return self::columnSort($b, $a);
    }

    public static function cellSort($a, $b)
    {
        [$columnA, $rowA] = PHPExcel_Cell::coordinateFromString($a);
        [$columnB, $rowB] = PHPExcel_Cell::coordinateFromString($b);

        return (int) $rowA <=> (int) $rowB ?: self::columnSort($columnA, $columnB);
    }

    public static function cellReverseSort($a, $b)
    {
        return self::cellSort($b, $a);
    }

    /** A negative number deletes that many rows or columns before $pBefore. */
    public function insertNewBefore($pBefore = 'A1', $pNumCols = 0, $pNumRows = 0, ?PHPExcel_Worksheet $pSheet = null)
    {
        if (!$pSheet) {
            throw new PHPExcel_Exception('A worksheet is required.');
        }
        [$column, $row] = PHPExcel_Cell::coordinateFromString($pBefore);
        $column = PHPExcel_Cell::columnIndexFromString($column) - 1;
        if ($pNumCols > 0) {
            $pSheet->insertNewColumnBeforeByIndex($column, $pNumCols);
        } elseif ($pNumCols < 0) {
            $pSheet->removeColumnByIndex($column + $pNumCols, -$pNumCols);
        }
        if ($pNumRows > 0) {
            $pSheet->insertNewRowBefore((int) $row, $pNumRows);
        } elseif ($pNumRows < 0) {
            $pSheet->removeRow((int) $row + $pNumRows, -$pNumRows);
        }
    }

    /**
     * Moves the references in a formula; those fixed with "$" and those before $pBefore do not change. With
     * $pBefore "A1" it gives the result of copying the formula to another cell.
     *
     * @param string $sheetName of the references that name a sheet, only those to this sheet move
     */
    public function updateFormulaReferences($pFormula = '', $pBefore = 'A1', $pNumCols = 0, $pNumRows = 0, $sheetName = '')
    {
        $parts = explode('"', (string) $pFormula);
        foreach ($parts as $i => $part) {
            if ($i % 2 === 1) {
                continue;  // text in quotes
            }
            $parts[$i] = preg_replace_callback(self::REFERENCE, function (array $m) use ($pBefore, $pNumCols, $pNumRows, $sheetName) {
                $prefix = $m[1] ?? '';
                if ($prefix !== '' && trim(str_replace("''", "'", rtrim($prefix, '!')), "'") !== trim($sheetName, "'")) {
                    return $m[0];
                }
                $corners = array_filter(array_slice($m, 2), 'strlen');

                return $prefix . implode(':', array_map(function (string $corner) use ($pBefore, $pNumCols, $pNumRows) {
                    return $this->shift($corner, $pBefore, (int) $pNumCols, (int) $pNumRows);
                }, $corners));
            }, $part);
        }

        return implode('"', $parts);
    }

    /** "B2", "$B2", "C" or "7" */
    private function shift(string $reference, string $before, int $columns, int $rows): string
    {
        preg_match('/^(\$?)([A-Z]*)(\$?)(\d*)$/D', $reference, $m);
        [$beforeColumn, $beforeRow] = PHPExcel_Cell::coordinateFromString($before);
        [, $columnMark, $column, $rowMark, $row] = $m;
        if ($column === '') {  // whole row: a single "$" belongs to the row
            [$columnMark, $rowMark] = ['', $columnMark . $rowMark];
        }
        if ($column !== '' && $columnMark === '' && PHPExcel_Cell::columnIndexFromString($column) >= PHPExcel_Cell::columnIndexFromString($beforeColumn)) {
            $index = PHPExcel_Cell::columnIndexFromString($column) - 1 + $columns;
            if ($index < 0 || $index > 16383) {
                return '#REF!';
            }
            $column = PHPExcel_Cell::stringFromColumnIndex($index);
        }
        if ($row !== '' && $rowMark === '' && (int) $row >= (int) $beforeRow) {
            $row = (int) $row + $rows;
            if ($row < 1 || $row > 1048576) {
                return '#REF!';
            }
        }

        return $columnMark . $column . $rowMark . $row;
    }

    /** An address without a sheet name, such as "A1:B5". */
    public function updateCellReference($pCellRange = 'A1', $pBefore = 'A1', $pNumCols = 0, $pNumRows = 0)
    {
        return strpos($pCellRange, '!') === false ? $this->updateFormulaReferences($pCellRange, $pBefore, $pNumCols, $pNumRows) : $pCellRange;
    }

    /** The engine itself updates formulas when the name of a sheet changes. */
    public function updateNamedFormulas(PHPExcel $pPhpExcel, $oldName = '', $newName = '')
    {
    }

    final public function __clone()
    {
        throw new PHPExcel_Exception('Cloning a Singleton is not allowed!');
    }
}

/** Converts simple HTML to rich text: <b>, <i>, <u>, <s>, <sup>, <sub>, <font>, <br>, <p>, <h1>-<h6>. */
class PHPExcel_Helper_HTML
{
    private const STYLES = [
        'b' => ['bold' => true], 'strong' => ['bold' => true], 'i' => ['italic' => true], 'em' => ['italic' => true],
        'u' => ['underline' => 'single'], 'ins' => ['underline' => 'single'], 's' => ['strike' => true], 'strike' => ['strike' => true], 'del' => ['strike' => true],
        'sup' => ['superScript' => true], 'sub' => ['subScript' => true],
        'h1' => ['bold' => true, 'size' => 24], 'h2' => ['bold' => true, 'size' => 18], 'h3' => ['bold' => true, 'size' => 13.5],
        'h4' => ['bold' => true, 'size' => 12], 'h5' => ['bold' => true, 'size' => 10], 'h6' => ['bold' => true, 'size' => 7.5],
    ];

    private const COLORS = [
        'black' => '000000', 'white' => 'FFFFFF', 'red' => 'FF0000', 'green' => '008000', 'blue' => '0000FF', 'yellow' => 'FFFF00', 'orange' => 'FFA500',
        'gray' => '808080', 'grey' => '808080', 'purple' => '800080', 'maroon' => '800000', 'navy' => '000080', 'olive' => '808000', 'teal' => '008080', 'silver' => 'C0C0C0', 'lime' => '00FF00', 'aqua' => '00FFFF', 'fuchsia' => 'FF00FF',
    ];

    public function toRichTextObject($html)
    {
        $document = new DOMDocument();
        $previous = libxml_use_internal_errors(true);
        $document->loadHTML('<?xml encoding="UTF-8"><body>' . $html . '</body>', LIBXML_NONET | LIBXML_COMPACT);
        libxml_clear_errors();
        libxml_use_internal_errors($previous);
        $runs = [];
        $pending = '';
        if ($document->documentElement) {
            $this->collect($document->documentElement, [], $runs, $pending, 0);
        }
        $richText = new PHPExcel_RichText();
        foreach ($runs as $i => [$text, $font]) {
            $text = preg_replace('/\n +/', "\n", $i === 0 ? ltrim($text) : $text);
            if ($text !== '') {
                $richText->createTextRun($text)->getFont()->applyFromArray($font);
            }
        }

        return $richText;
    }

    /** @param string $pending white space and line breaks not written to a run yet */
    private function collect(DOMNode $node, array $font, array &$runs, string &$pending, int $depth): void
    {
        if ($depth > 200) {
            return;
        }
        foreach ($node->childNodes as $child) {
            if ($child instanceof DOMText) {
                $pending .= preg_replace('/\s+/u', ' ', $child->data);
                if (trim($pending) !== '') {
                    $runs[] = [$pending, $font];
                    $pending = '';
                }
            } elseif ($child instanceof DOMElement && !in_array($child->nodeName, ['script', 'style', 'head'], true)) {
                $name = $child->nodeName;
                $style = self::STYLES[$name] ?? [];
                if ($name === 'font') {
                    $color = strtolower(ltrim($child->getAttribute('color'), '#'));
                    $color = self::COLORS[$color] ?? (preg_match('/^[0-9a-f]{6}$/', $color) ? strtoupper($color) : null);
                    $style = array_filter(['name' => $child->getAttribute('face') ?: null, 'size' => (float) $child->getAttribute('size') ?: null, 'color' => $color ? ['argb' => 'FF' . $color] : null]);
                }
                $block = in_array($name, ['p', 'div', 'li', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6'], true);
                if ($block && $runs && strpos($pending, "\n") === false) {
                    $pending .= "\n";
                }
                $this->collect($child, $style + $font, $runs, $pending, $depth + 1);
                if ($name === 'br' || $block) {
                    $pending .= "\n";
                }
            }
        }
    }
}
