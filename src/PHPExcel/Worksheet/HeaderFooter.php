<?php

use SharpExcel\Compat\Values;

/** Header and footer. &L left, &C center, &R right, &P page number, &N page count, &D date, &A sheet name. */
class PHPExcel_Worksheet_HeaderFooter
{
    use Values;

    public const IMAGE_HEADER_LEFT = 'LH';
    public const IMAGE_HEADER_CENTER = 'CH';
    public const IMAGE_HEADER_RIGHT = 'RH';
    public const IMAGE_FOOTER_LEFT = 'LF';
    public const IMAGE_FOOTER_CENTER = 'CF';
    public const IMAGE_FOOTER_RIGHT = 'RF';

    /** @var array */
    private $values = [
        'oddHeader' => '', 'oddFooter' => '', 'evenHeader' => '', 'evenFooter' => '', 'firstHeader' => '', 'firstFooter' => '',
        'differentOddEven' => false, 'differentFirst' => false,
    ];

    /** @var bool */
    private $scaleWithDocument = true;

    /** @var bool */
    private $alignWithMargins = true;

    /** @var PHPExcel_Worksheet_HeaderFooterDrawing[] only stored, not written to the file */
    private $images = [];

    public function __construct()
    {
    }

    public function getOddHeader()
    {
        return $this->values['oddHeader'];
    }

    public function setOddHeader($pValue)
    {
        return $this->set('oddHeader', (string) $pValue);
    }

    public function getOddFooter()
    {
        return $this->values['oddFooter'];
    }

    public function setOddFooter($pValue)
    {
        return $this->set('oddFooter', (string) $pValue);
    }

    public function getEvenHeader()
    {
        return $this->values['evenHeader'];
    }

    public function setEvenHeader($pValue)
    {
        return $this->set('evenHeader', (string) $pValue);
    }

    public function getEvenFooter()
    {
        return $this->values['evenFooter'];
    }

    public function setEvenFooter($pValue)
    {
        return $this->set('evenFooter', (string) $pValue);
    }

    public function getFirstHeader()
    {
        return $this->values['firstHeader'];
    }

    public function setFirstHeader($pValue)
    {
        return $this->set('firstHeader', (string) $pValue);
    }

    public function getFirstFooter()
    {
        return $this->values['firstFooter'];
    }

    public function setFirstFooter($pValue)
    {
        return $this->set('firstFooter', (string) $pValue);
    }

    public function getDifferentOddEven()
    {
        return $this->values['differentOddEven'];
    }

    public function setDifferentOddEven($pValue = false)
    {
        return $this->set('differentOddEven', (bool) $pValue);
    }

    public function getDifferentFirst()
    {
        return $this->values['differentFirst'];
    }

    public function setDifferentFirst($pValue = false)
    {
        return $this->set('differentFirst', (bool) $pValue);
    }

    public function getScaleWithDocument()
    {
        return $this->scaleWithDocument;
    }

    public function setScaleWithDocument($pValue = true)
    {
        $this->scaleWithDocument = (bool) $pValue;

        return $this;
    }

    public function getAlignWithMargins()
    {
        return $this->alignWithMargins;
    }

    public function setAlignWithMargins($pValue = true)
    {
        $this->alignWithMargins = (bool) $pValue;

        return $this;
    }

    public function addImage(?PHPExcel_Worksheet_HeaderFooterDrawing $image = null, $location = self::IMAGE_HEADER_LEFT)
    {
        $this->images[$location] = $image;

        return $this;
    }

    public function removeImage($location = self::IMAGE_HEADER_LEFT)
    {
        unset($this->images[$location]);

        return $this;
    }

    public function setImages($images)
    {
        if (!is_array($images)) {
            throw new PHPExcel_Exception('Invalid parameter!');
        }
        $this->images = $images;

        return $this;
    }

    public function getImages()
    {
        return $this->images;
    }
}
