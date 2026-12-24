<?php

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
        foreach ($runs as $run) {
            if ($run['font'] === null) {
                $richText->createText($run['text']);
            } else {
                $richText->createTextRun($run['text'])->getFont()->applyFromArray($run['font']);
            }
        }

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
        }

        return $this;
    }

    /** Appends a run that is shown in the font of the cell. */
    public function createText($pText = '')
    {
        return $this->richTextElements[] = new PHPExcel_RichText_TextElement($pText);
    }

    /** Appends a run with a font of its own: createTextRun('important')->getFont()->setBold(true) */
    public function createTextRun($pText = '')
    {
        return $this->richTextElements[] = new PHPExcel_RichText_Run($pText);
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

interface PHPExcel_RichText_ITextElement
{
    public function getText();

    public function setText($pText = '');

    public function getFont();

    public function getHashCode();
}

class PHPExcel_RichText_TextElement implements PHPExcel_RichText_ITextElement
{
    /** @var string */
    private $text;

    public function __construct($pText = '')
    {
        $this->text = (string) $pText;
    }

    public function getText()
    {
        return $this->text;
    }

    public function setText($pText = '')
    {
        $this->text = (string) $pText;

        return $this;
    }

    public function getFont()
    {
        return null;
    }

    public function getHashCode()
    {
        return md5($this->text . static::class);
    }

    public function __clone()
    {
    }
}

class PHPExcel_RichText_Run extends PHPExcel_RichText_TextElement implements PHPExcel_RichText_ITextElement
{
    /** @var PHPExcel_Style_Font|null */
    private $font;

    public function __construct($pText = '')
    {
        parent::__construct($pText);
        $this->font = new PHPExcel_Style_Font();
    }

    public function getFont()
    {
        return $this->font;
    }

    public function setFont(?PHPExcel_Style_Font $pFont = null)
    {
        $this->font = $pFont;

        return $this;
    }

    public function getHashCode()
    {
        return md5($this->getText() . ($this->font ? $this->font->getHashCode() : '') . __CLASS__);
    }

    public function __clone()
    {
        if ($this->font) {
            $this->font = clone $this->font;
        }
    }
}
