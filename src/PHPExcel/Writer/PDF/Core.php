<?php

abstract class PHPExcel_Writer_PDF_Core extends PHPExcel_Writer_HTML
{
    /** Paper code → width and height in millimeters (portrait) */
    private const PAPER = [
        1 => [215.9, 279.4], 3 => [279.4, 431.8], 5 => [215.9, 355.6], 7 => [184.2, 266.7], 8 => [297, 420], 9 => [210, 297], 11 => [148, 210],
        12 => [250, 353], 13 => [176, 250], 14 => [215.9, 330.2], 27 => [110, 220], 28 => [162, 229], 34 => [176, 250], 66 => [420, 594],
    ];

    /** @var string */
    private $font = '';

    /** @var int|null */
    private $paperSize;

    /** @var string|null */
    private $orientation;

    /** @var string */
    private $tempDir = '';

    abstract protected function render(string $html, float $width, float $height): string;

    /**
     * PDF libraries do not come with fonts such as Calibri and Arial, and the Helvetica used in their place
     * only covers Western European letters; "?" is printed for the rest (ğ, ł, ж...). Fonts that are not
     * installed are replaced with a font of wide coverage that comes with the library.
     *
     * @param string[] $substitutes names to use instead of a sans-serif, a serif and a monospaced font
     * @param callable $isInstalled function (string $family): bool
     */
    protected function substituteFonts(string $html, array $substitutes, callable $isInstalled): string
    {
        $choose = static function (array $match) use ($substitutes, $isInstalled) {
            $family = html_entity_decode($match[1], ENT_QUOTES, 'UTF-8');
            if ($isInstalled($family)) {
                return $match[0];
            }
            $kind = preg_match('/courier|consolas|mono|console|menlo/i', $family) ? 2
                : (preg_match('/times|roman|(?<!sans[ -])serif|cambria|georgia|garamond|palatino|antiqua|constantia|century/i', $family) ? 1 : 0);

            return "font-family:'" . $substitutes[$kind] . "'";
        };

        // Only looks at the style section and at tags; the text of cells is not touched.
        return (string) preg_replace_callback('~<style\b.*?</style>|<[^>]+>~s', static function (array $part) use ($choose) {
            return preg_replace_callback("/font-family:'([^']*)',sans-serif/", $choose, $part[0]);
        }, $html);
    }

    public function getFont()
    {
        return $this->font;
    }

    public function setFont($fontName)
    {
        $this->font = (string) $fontName;

        return $this;
    }

    public function getPaperSize()
    {
        return $this->paperSize;
    }

    /** If not given, the sheet's own setting is used, or A4 if it has none. */
    public function setPaperSize($pValue = PHPExcel_Worksheet_PageSetup::PAPERSIZE_LETTER)
    {
        $this->paperSize = (int) $pValue;

        return $this;
    }

    public function getOrientation()
    {
        return $this->orientation;
    }

    public function setOrientation($pValue = PHPExcel_Worksheet_PageSetup::ORIENTATION_DEFAULT)
    {
        $this->orientation = $pValue;

        return $this;
    }

    public function getTempDir()
    {
        return $this->tempDir !== '' ? $this->tempDir : sys_get_temp_dir();
    }

    public function setTempDir($pValue = '')
    {
        if (!is_dir($pValue)) {
            throw new PHPExcel_Writer_Exception("Directory does not exist: $pValue");
        }
        $this->tempDir = $pValue;

        return $this;
    }

    public function toString(): string
    {
        $setup = $this->getPHPExcel()->getSheet($this->sheetIndex ?? 0)->getPageSetup();
        $paper = $this->paperSize ?? ($setup->export()['paperSize'] ?: PHPExcel_Worksheet_PageSetup::PAPERSIZE_A4);
        [$width, $height] = self::PAPER[$paper] ?? self::PAPER[PHPExcel_Worksheet_PageSetup::PAPERSIZE_A4];
        if (($this->orientation ?? $setup->getOrientation()) === PHPExcel_Worksheet_PageSetup::ORIENTATION_LANDSCAPE) {
            [$width, $height] = [$height, $width];
        }

        return $this->render(parent::toString(), $width, $height);
    }
}
