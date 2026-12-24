<?php

class PHPExcel_Chart_Title
{
    /** @var string|PHPExcel_RichText|array|null */
    private $caption;

    /** @var PHPExcel_Chart_Layout|null */
    private $layout;

    public function __construct($caption = null, ?PHPExcel_Chart_Layout $layout = null)
    {
        $this->caption = $caption;
        $this->layout = $layout;
    }

    public function getCaption()
    {
        return $this->caption;
    }

    public function setCaption($caption = null)
    {
        $this->caption = $caption;

        return $this;
    }

    public function getLayout()
    {
        return $this->layout;
    }

    /** Plain text of the title; rich text and lists of runs are joined. */
    public function getText(): string
    {
        $parts = is_array($this->caption) ? $this->caption : [$this->caption];

        return implode('', array_map(static function ($part) {
            return $part instanceof PHPExcel_RichText ? $part->getPlainText() : (string) $part;
        }, $parts));
    }
}
