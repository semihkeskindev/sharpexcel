<?php

use SharpExcel\Compat\Revision;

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
        ++Revision::$number;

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
