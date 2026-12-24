<?php

use SharpExcel\Compat\Revision;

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
        ++Revision::$number;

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
