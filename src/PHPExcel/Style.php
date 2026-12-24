<?php

use SharpExcel\Compat\ArrayStyle;
use SharpExcel\Compat\Book;
use SharpExcel\Compat\DefaultStyle;
use SharpExcel\Compat\RangeStyle;

class PHPExcel_Style extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    /** @var int|null */
    private $index;

    /** @internal */
    public static function ofRange(PHPExcel_Worksheet $worksheet, string $ranges): self
    {
        $style = new self();
        $style->store = new RangeStyle($worksheet, $ranges);

        return $style;
    }

    /** @internal */
    public static function ofDefault(Book $book): self
    {
        $style = new self();
        $style->store = new DefaultStyle($book);
        $style->index = 0;

        return $style;
    }

    /** @internal */
    public static function ofArray(array $values, bool $conditional = false): self
    {
        $style = new self();
        $style->store = new ArrayStyle($values, $conditional);

        return $style;
    }

    /** @internal */
    public function indexIn(Book $book): ?int
    {
        return $this->store->indexIn($book);
    }

    public function getParent()
    {
        return $this->getActiveSheet();
    }

    /**
     * ['font' => [...], 'fill' => [...], 'borders' => [...], 'alignment' => [...], 'numberformat' => [...],
     * 'protection' => [...]]. For a range, 'outline' applies to the outer border and 'inside' to the inner
     * lines.
     */
    public function applyFromArray($pStyles = null, $pAdvanced = true)
    {
        return parent::applyFromArray($pStyles);
    }

    public function getFont()
    {
        return $this->part(PHPExcel_Style_Font::class, ['font']);
    }

    public function setFont(PHPExcel_Style_Font $font)
    {
        return $this->set('font', $font->export());
    }

    public function getFill()
    {
        return $this->part(PHPExcel_Style_Fill::class, ['fill']);
    }

    public function getBorders()
    {
        return $this->part(PHPExcel_Style_Borders::class, ['borders']);
    }

    public function getAlignment()
    {
        return $this->part(PHPExcel_Style_Alignment::class, ['alignment']);
    }

    public function getNumberFormat()
    {
        return $this->part(PHPExcel_Style_NumberFormat::class, ['numberformat']);
    }

    public function getProtection()
    {
        return $this->part(PHPExcel_Style_Protection::class, ['protection']);
    }

    public function getQuotePrefix()
    {
        return $this->get('quotePrefix');
    }

    /** The content stays text even if it starts with "=". */
    public function setQuotePrefix($pValue)
    {
        return $this->set('quotePrefix', (bool) $pValue);
    }

    public function getConditionalStyles()
    {
        $worksheet = $this->getActiveSheet();

        return $worksheet ? $worksheet->getConditionalStyles($this->getActiveCell()) : [];
    }

    public function setConditionalStyles($pValue = null)
    {
        $worksheet = $this->getActiveSheet();
        if ($worksheet && is_array($pValue)) {
            $worksheet->setConditionalStyles($this->getSelectedCells(), $pValue);
        }

        return $this;
    }

    public function getIndex()
    {
        $worksheet = $this->getActiveSheet();

        return $worksheet ? $this->store->indexIn($worksheet->book()) : $this->index;
    }

    public function setIndex($pValue)
    {
        $this->index = $pValue;

        return $this;
    }
}
