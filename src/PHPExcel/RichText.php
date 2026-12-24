<?php

use SharpExcel\Compat\Revision;

/** Text whose parts can have different fonts. */
class PHPExcel_RichText implements PHPExcel_IComparable
{
    /** @var PHPExcel_RichText_ITextElement[] */
    private $richTextElements = [];

    /** @param PHPExcel_Cell|null $pCell if given, starts with the text of the cell and is written to it */
    public function __construct(?PHPExcel_Cell $pCell = null)
    {
        if ($pCell === null) {
            return;
        }
        if ((string) $pCell->getValue() !== '') {
            $run = new PHPExcel_RichText_Run((string) $pCell->getValue());
            $run->setFont(clone $pCell->getStyle()->getFont());
            $this->addText($run);
        }
        $pCell->setValueExplicit($this, PHPExcel_Cell_DataType::TYPE_INLINE);
    }

    /** @internal @param array $runs the engine's list [['text' => ..., 'font' => ...], ...] */
    public static function fromRuns(array $runs): self
    {
        $richText = new self();
        $revision = Revision::$number;
        foreach ($runs as $run) {
            if ($run['font'] === null) {
                $richText->createText($run['text']);
            } else {
                $richText->createTextRun($run['text'])->getFont()->applyFromArray($run['font']);
            }
        }
        Revision::$number = $revision;  // Nobody has changed anything yet.

        return $richText;
    }

    /** @internal */
    public function export(): array
    {
        return array_map(static function (PHPExcel_RichText_ITextElement $element) {
            $font = $element->getFont();

            return ['text' => (string) $element->getText(), 'font' => $font ? $font->export() : null];
        }, array_values($this->richTextElements));
    }

    public function addText(?PHPExcel_RichText_ITextElement $pText = null)
    {
        if ($pText) {
            $this->richTextElements[] = $pText;
            ++Revision::$number;
        }

        return $this;
    }

    /** Appends a run that is shown in the font of the cell. */
    public function createText($pText = '')
    {
        $this->addText($text = new PHPExcel_RichText_TextElement($pText));

        return $text;
    }

    /** Appends a run with a font of its own: createTextRun('important')->getFont()->setBold(true) */
    public function createTextRun($pText = '')
    {
        $this->addText($run = new PHPExcel_RichText_Run($pText));

        return $run;
    }

    public function getPlainText()
    {
        $text = '';
        foreach ($this->richTextElements as $element) {
            $text .= $element->getText();
        }

        return $text;
    }

    public function __toString()
    {
        return $this->getPlainText();
    }

    public function getRichTextElements()
    {
        return $this->richTextElements;
    }

    public function setRichTextElements($pElements = null)
    {
        if (!is_array($pElements)) {
            throw new PHPExcel_Exception('Invalid PHPExcel_RichText_ITextElement[] array passed.');
        }
        $this->richTextElements = $pElements;
        ++Revision::$number;

        return $this;
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . __CLASS__);
    }

    public function __clone()
    {
        foreach ($this->richTextElements as $i => $element) {
            $this->richTextElements[$i] = clone $element;
        }
    }
}
