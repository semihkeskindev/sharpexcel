<?php

/** Cell comment. Sizes are given with units, such as "96pt", "2cm" and "120px". */
class PHPExcel_Comment implements PHPExcel_IComparable
{
    /** Unit → pixels */
    private const UNITS = ['pt' => 96 / 72, 'px' => 1, 'in' => 96, 'cm' => 96 / 2.54, 'mm' => 96 / 25.4, 'pc' => 16];

    /** @var string */
    private $author = 'Author';

    /** @var PHPExcel_RichText */
    private $text;

    /** @var string */
    private $width = '96pt';

    /** @var string */
    private $height = '55.5pt';

    /** @var string */
    private $marginLeft = '59.25pt';

    /** @var string */
    private $marginTop = '1.5pt';

    /** @var bool */
    private $visible = false;

    /** @var PHPExcel_Style_Color */
    private $fillColor;

    /** @var string */
    private $alignment = PHPExcel_Style_Alignment::HORIZONTAL_GENERAL;

    public function __construct()
    {
        $this->text = new PHPExcel_RichText();
        $this->fillColor = new PHPExcel_Style_Color('FFFFFFE1');
    }

    /** @internal */
    public function export(): array
    {
        return [
            'author' => $this->author,
            'text' => $this->text->export(),
            'width' => self::pixels($this->width),
            'height' => self::pixels($this->height),
            'visible' => $this->visible,
            'fillColor' => $this->fillColor->getARGB(),
        ];
    }

    /** @internal */
    public function import(array $values): void
    {
        $this->author = $values['author'];
        $this->text = PHPExcel_RichText::fromRuns($values['text']);
        $this->width = $values['width'] * 0.75 . 'pt';
        $this->height = $values['height'] * 0.75 . 'pt';
        $this->visible = $values['visible'];
        $this->fillColor = new PHPExcel_Style_Color($values['fillColor']);
    }

    /** @param string|int|float $size */
    private static function pixels($size): int
    {
        $unit = preg_match('/([a-z]{2})\s*$/i', (string) $size, $m) ? strtolower($m[1]) : 'pt';

        return (int) round((float) $size * (self::UNITS[$unit] ?? self::UNITS['pt']));
    }

    public function getAuthor()
    {
        return $this->author;
    }

    public function setAuthor($pValue = '')
    {
        $this->author = (string) $pValue;

        return $this;
    }

    public function getText()
    {
        return $this->text;
    }

    public function setText(PHPExcel_RichText $pValue)
    {
        $this->text = $pValue;

        return $this;
    }

    public function getWidth()
    {
        return $this->width;
    }

    public function setWidth($value = '96pt')
    {
        $this->width = $value;

        return $this;
    }

    public function getHeight()
    {
        return $this->height;
    }

    public function setHeight($value = '55.5pt')
    {
        $this->height = $value;

        return $this;
    }

    public function getMarginLeft()
    {
        return $this->marginLeft;
    }

    /** Only stored; the comment box always opens to the right of the cell. */
    public function setMarginLeft($value = '59.25pt')
    {
        $this->marginLeft = $value;

        return $this;
    }

    public function getMarginTop()
    {
        return $this->marginTop;
    }

    public function setMarginTop($value = '1.5pt')
    {
        $this->marginTop = $value;

        return $this;
    }

    public function getVisible()
    {
        return $this->visible;
    }

    public function setVisible($value = false)
    {
        $this->visible = (bool) $value;

        return $this;
    }

    public function getFillColor()
    {
        return $this->fillColor;
    }

    public function getAlignment()
    {
        return $this->alignment;
    }

    public function setAlignment($pValue = PHPExcel_Style_Alignment::HORIZONTAL_GENERAL)
    {
        $this->alignment = $pValue;

        return $this;
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . __CLASS__);
    }

    public function __toString()
    {
        return $this->text->getPlainText();
    }

    public function __clone()
    {
        $this->text = clone $this->text;
        $this->fillColor = clone $this->fillColor;
    }
}
