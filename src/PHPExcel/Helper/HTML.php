<?php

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
