<?php

use SharpExcel\Compat\Book;

/**
 * Files of type "XML Spreadsheet 2003" (.xml, sometimes with the extension .xls): values, formulas, merges,
 * column widths, hyperlinks, comments and basic formatting.
 */
class PHPExcel_Reader_Excel2003XML extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    private const SS = 'urn:schemas-microsoft-com:office:spreadsheet';

    private const HORIZONTAL = [
        'Left' => 'left', 'Center' => 'center', 'Right' => 'right', 'Fill' => 'fill', 'Justify' => 'justify',
        'CenterAcrossSelection' => 'centerContinuous', 'Distributed' => 'distributed',
    ];

    private const VERTICAL = ['Top' => 'top', 'Center' => 'center', 'Bottom' => 'bottom', 'Justify' => 'justify', 'Distributed' => 'distributed'];

    private const UNDERLINES = ['Single' => 'single', 'Double' => 'double', 'SingleAccounting' => 'singleAccounting', 'DoubleAccounting' => 'doubleAccounting'];

    private const LINES = ['Continuous' => 'thin', 'Dash' => 'dashed', 'Dot' => 'dotted', 'DashDot' => 'dashDot', 'DashDotDot' => 'dashDotDot', 'Double' => 'double', 'SlantDashDot' => 'slantDashDot'];

    private const FORMATS = [
        'General Number' => 'General', 'General Date' => 'm/d/yyyy h:mm', 'Long Date' => 'd mmmm yyyy', 'Medium Date' => 'd-mmm-yy', 'Short Date' => 'm/d/yyyy',
        'Long Time' => 'h:mm:ss AM/PM', 'Medium Time' => 'h:mm AM/PM', 'Short Time' => 'h:mm', 'Currency' => '"$"#,##0.00', 'Euro Currency' => '[$€-2] #,##0.00',
        'Fixed' => '0.00', 'Standard' => '#,##0.00', 'Percent' => '0.00%', 'Scientific' => '0.00E+00',
    ];

    public function listWorksheetNames($pFilename)
    {
        return $this->load($pFilename)->getSheetNames();
    }

    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        foreach ($this->load($pFilename)->getAllSheets() as $index => $sheet) {
            $this->copyValues($sheet, $objPHPExcel, $index);
        }

        return $objPHPExcel;
    }

    /** the attribute ss:Name */
    private static function attr(DOMElement $element, string $name): string
    {
        return $element->getAttributeNS(self::SS, $name);
    }

    /** The attribute as a whole number, limited so that sums of them do not overflow. */
    private static function number(DOMElement $element, string $name): int
    {
        return max(-0x7FFFFFFF, min(0x7FFFFFFF, (int) self::attr($element, $name)));
    }

    /** @return DOMElement[] direct children with the given name */
    private static function children(DOMElement $parent, string $name): array
    {
        $found = [];
        for ($node = $parent->firstChild; $node; $node = $node->nextSibling) {
            if ($node instanceof DOMElement && $node->localName === $name) {
                $found[] = $node;
            }
        }

        return $found;
    }

    public function loadString(string $data): PHPExcel
    {
        if (!class_exists(DOMDocument::class)) {
            throw new PHPExcel_Reader_Exception('Reading Excel 2003 XML files needs the PHP dom extension.');
        }
        $document = new DOMDocument();
        $previous = libxml_use_internal_errors(true);
        $loaded = $document->loadXML($this->securityScan(ltrim($data)), LIBXML_NONET | LIBXML_COMPACT);
        libxml_clear_errors();
        libxml_use_internal_errors($previous);
        $root = $document->documentElement;
        if (!$loaded || !$root || $root->localName !== 'Workbook' || $root->namespaceURI !== self::SS || $document->doctype) {
            throw new PHPExcel_Reader_Exception('The file is not an Excel 2003 XML spreadsheet.');
        }

        $styles = $this->readDataOnly ? [] : $this->readStyles($root);
        $book = Book::create();
        $used = 0;
        foreach (self::children($root, 'Worksheet') as $element) {
            $title = self::attr($element, 'Name');
            if ($this->loadSheetsOnly !== null && !in_array($title, $this->loadSheetsOnly, true)) {
                continue;
            }
            $sheet = $used++ === 0 ? $book->native->getSheet(0) : $book->native->createSheet();
            try {
                $sheet->setTitle($title);
            } catch (PHPExcel_Exception $e) {
                // A name Excel does not accept: the next default name stays.
            }
            $table = self::children($element, 'Table')[0] ?? null;
            if ($table) {
                $this->readTable($sheet, $table, $styles);
            }
        }
        PHPExcel_Shared_Date::setExcelCalendar(PHPExcel_Shared_Date::CALENDAR_WINDOWS_1900);

        return PHPExcel::wrap($book);
    }

    /** @return array<string, array> style id → applyFromArray array */
    private function readStyles(DOMElement $root): array
    {
        $styles = [];
        foreach (self::children($root, 'Styles') as $list) {
            foreach (self::children($list, 'Style') as $element) {
                $style = $styles[self::attr($element, 'Parent')] ?? [];
                foreach (self::children($element, 'Font') as $font) {
                    $style['font'] = array_filter([
                        'name' => self::attr($font, 'FontName') ?: null, 'size' => (float) self::attr($font, 'Size') ?: null,
                        'bold' => self::attr($font, 'Bold') === '1', 'italic' => self::attr($font, 'Italic') === '1',
                        'strike' => self::attr($font, 'StrikeThrough') === '1', 'underline' => self::UNDERLINES[self::attr($font, 'Underline')] ?? null,
                        'color' => self::color(self::attr($font, 'Color')),
                    ], static function ($value) {
                        return $value !== null && $value !== false;
                    });
                }
                foreach (self::children($element, 'Interior') as $interior) {
                    $color = self::color(self::attr($interior, 'Color'));
                    if ($color && self::attr($interior, 'Pattern') !== 'None') {
                        $style['fill'] = ['type' => 'solid', 'startcolor' => $color];
                    }
                }
                foreach (self::children($element, 'Alignment') as $alignment) {
                    $style['alignment'] = array_filter([
                        'horizontal' => self::HORIZONTAL[self::attr($alignment, 'Horizontal')] ?? null, 'vertical' => self::VERTICAL[self::attr($alignment, 'Vertical')] ?? null,
                        'wrap' => self::attr($alignment, 'WrapText') === '1', 'indent' => (int) self::attr($alignment, 'Indent'),
                    ]);
                }
                foreach (self::children($element, 'NumberFormat') as $format) {
                    $code = self::attr($format, 'Format');
                    $style['numberformat'] = ['code' => self::FORMATS[$code] ?? ($code ?: 'General')];
                }
                foreach (self::children($element, 'Borders') as $borders) {
                    foreach (self::children($borders, 'Border') as $border) {
                        $side = strtolower(self::attr($border, 'Position'));
                        if (in_array($side, ['left', 'right', 'top', 'bottom'], true) && isset(self::LINES[self::attr($border, 'LineStyle')])) {
                            $line = self::LINES[self::attr($border, 'LineStyle')];
                            $weight = (int) self::attr($border, 'Weight');
                            $line = $line === 'thin' && $weight >= 2 ? ($weight >= 3 ? 'thick' : 'medium') : $line;
                            $style['borders'][$side] = array_filter(['style' => $line, 'color' => self::color(self::attr($border, 'Color'))]);
                        }
                    }
                }
                $styles[self::attr($element, 'ID')] = $style;
            }
        }

        return $styles;
    }

    private static function color(string $value): ?array
    {
        return preg_match('/^#([0-9A-F]{6})$/i', $value, $m) ? ['argb' => 'FF' . strtoupper($m[1])] : null;
    }

    private function readTable(SharpExcel\Worksheet $sheet, DOMElement $table, array $styles): void
    {
        $column = 1;
        foreach (self::children($table, 'Column') as $element) {
            $index = self::number($element, 'Index') ?: $column;
            if ($index < $column) {
                continue;  // They are in ascending order. A small file must not define all columns over and over again.
            }
            $column = $index;
            $last = $column + max(0, self::number($element, 'Span'));
            $width = (float) self::attr($element, 'Width');  // points; one character is about 5.25 points
            for (; $column <= min($last, 16384); ++$column) {
                if (!$this->readDataOnly && $width > 0) {
                    $sheet->setColumn($column, ['width' => round($width / 5.25, 2), 'visible' => self::attr($element, 'Hidden') !== '1']);
                }
            }
        }
        $row = 1;
        foreach (self::children($table, 'Row') as $line) {
            $row = self::number($line, 'Index') ?: $row;
            if (!$this->readDataOnly && (float) self::attr($line, 'Height') > 0) {
                $sheet->setRow($row, ['height' => (float) self::attr($line, 'Height')]);
            }
            $column = 1;
            foreach (self::children($line, 'Cell') as $cell) {
                $column = self::number($cell, 'Index') ?: $column;
                $letter = PHPExcel_Cell::stringFromColumnIndex($column - 1);
                if ($this->readFilter->readCell($letter, $row, $sheet->getTitle())) {
                    $this->readCell($sheet, $cell, $row, $column, $styles[self::attr($cell, 'StyleID') ?: self::attr($line, 'StyleID')] ?? []);
                }
                $right = $column + max(0, self::number($cell, 'MergeAcross'));
                $bottom = $row + max(0, self::number($cell, 'MergeDown'));
                if ($right > $column || $bottom > $row) {
                    $sheet->merge($letter . $row . ':' . PHPExcel_Cell::stringFromColumnIndex($right - 1) . $bottom);
                }
                $column = $right + 1;
            }
            $row += 1 + max(0, self::number($line, 'Span'));
        }
    }

    private function readCell(SharpExcel\Worksheet $sheet, DOMElement $cell, int $row, int $column, array $style): void
    {
        $coordinate = PHPExcel_Cell::stringFromColumnIndex($column - 1) . $row;
        $value = null;
        $type = 'null';
        foreach (self::children($cell, 'Data') as $data) {
            $value = $data->textContent;
            switch (self::attr($data, 'Type')) {
                case 'Number':
                    [$value, $type] = [(float) $value, 'n'];
                    break;
                case 'Boolean':
                    [$value, $type] = [$value === '1', 'b'];
                    break;
                case 'Error':
                    $type = 'e';
                    break;
                case 'DateTime':
                    $time = date_create($value, new DateTimeZone('UTC'));
                    [$value, $type] = $time ? [PHPExcel_Shared_Date::PHPToExcel($time), 'n'] : [$value, 's'];
                    break;
                default:
                    $type = 's';
            }
        }
        if ($type !== 'null' || $style) {
            $sheet->setValue($coordinate, $value, $type);
        }
        $formula = self::attr($cell, 'Formula');
        if (strncmp($formula, '=', 1) === 0) {  // LibreOffice's "of:=..." notation is not an Excel formula; its result is kept
            $sheet->setValue($coordinate, self::toA1($formula, $row, $column), 'f');
            if ($type !== 'null') {
                $sheet->setCachedValue($coordinate, $value);
            }
        }
        if ($this->readDataOnly) {
            return;
        }
        if ($style) {
            $sheet->setStyle($coordinate, $style);
        }
        if (self::attr($cell, 'HRef') !== '') {
            $sheet->setHyperlink($coordinate, self::attr($cell, 'HRef'));
        }
        foreach (self::children($cell, 'Comment') as $comment) {
            $sheet->setComment($coordinate, ['author' => self::attr($comment, 'Author'), 'text' => trim($comment->textContent)]);
        }
    }

    /** "=SUM(R[-3]C:R[-1]C)" → "=SUM(B2:B4)"; does not touch text in quotes. */
    private static function toA1(string $formula, int $row, int $column): string
    {
        $parts = explode('"', $formula);
        foreach ($parts as $i => $part) {
            if ($i % 2 === 1) {
                continue;
            }
            $parts[$i] = preg_replace_callback('/(?<![\w.])R(\[-?\d+\]|\d*)C(\[-?\d+\]|\d*)(?![\w.(])/', static function (array $m) use ($row, $column) {
                $resolve = static function (string $offset, int $origin): array {
                    if ($offset === '') {
                        return [$origin, ''];
                    }

                    return $offset[0] === '[' ? [$origin + (int) trim($offset, '[]'), ''] : [(int) $offset, '$'];
                };
                [$r, $rowMark] = $resolve($m[1], $row);
                [$c, $columnMark] = $resolve($m[2], $column);

                return $r < 1 || $r > 1048576 || $c < 1 || $c > 16384 ? '#REF!' : $columnMark . PHPExcel_Cell::stringFromColumnIndex($c - 1) . $rowMark . $r;
            }, $part);
        }

        return implode('"', $parts);
    }
}
