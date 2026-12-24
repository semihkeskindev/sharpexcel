<?php

class PHPExcel_Writer_HTML extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Html';

    /** @var int|null */
    protected $sheetIndex = 0;

    /** @var bool */
    private $generateSheetNavigationBlock = true;

    /** @var string */
    private $imagesRoot = '.';

    /** @var bool */
    private $embedImages = true;

    /** @var bool */
    private $useInlineCss = false;

    protected function options(): array
    {
        return parent::options() + ['sheet' => $this->sheetIndex ?? -1];
    }

    public function getSheetIndex()
    {
        return $this->sheetIndex;
    }

    public function setSheetIndex($pValue = 0)
    {
        $this->sheetIndex = $pValue === null ? null : (int) $pValue;

        return $this;
    }

    public function writeAllSheets()
    {
        $this->sheetIndex = null;

        return $this;
    }

    public function getGenerateSheetNavigationBlock()
    {
        return $this->generateSheetNavigationBlock;
    }

    /** Only stored; the sheets are written below each other with their titles. */
    public function setGenerateSheetNavigationBlock($pValue = true)
    {
        $this->generateSheetNavigationBlock = (bool) $pValue;

        return $this;
    }

    public function getImagesRoot()
    {
        return $this->imagesRoot;
    }

    /** Pictures are always embedded in the HTML; this setting is only stored. */
    public function setImagesRoot($pValue = '.')
    {
        $this->imagesRoot = $pValue;

        return $this;
    }

    public function getEmbedImages()
    {
        return $this->embedImages;
    }

    public function setEmbedImages($pValue = '.')
    {
        $this->embedImages = (bool) $pValue;

        return $this;
    }

    public function getUseInlineCss()
    {
        return $this->useInlineCss;
    }

    public function setUseInlineCss($pValue = false)
    {
        $this->useInlineCss = (bool) $pValue;

        return $this;
    }

    /** The part of the document between the two given tags. */
    private function between(string $from, string $to, bool $inclusive): string
    {
        $html = $this->toString();
        $start = strpos($html, $from);
        $end = strpos($html, $to, (int) $start);
        if ($start === false || $end === false) {
            return '';
        }

        return $inclusive ? substr($html, $start, $end + strlen($to) - $start) : substr($html, $start + strlen($from), $end - $start - strlen($from));
    }

    public function generateHTMLHeader($pIncludeStyles = false)
    {
        $header = $this->between('<!DOCTYPE', '<body>', true);

        return $pIncludeStyles ? $header : (string) preg_replace('~<style.*?</style>\s*~s', '', $header);
    }

    /** Only the tables; get the styles with generateStyles(). */
    public function generateSheetData()
    {
        return $this->between('<body>', '</body>', false);
    }

    public function generateNavigation()
    {
        return '';
    }

    public function generateStyles($generateSurroundingHTML = true)
    {
        return $this->between('<style>', '</style>', (bool) $generateSurroundingHTML);
    }

    /** @return array<string, array<string, string>> selector → [property → value] */
    public function buildCSS($generateSurroundingHTML = true)
    {
        $css = [];
        preg_match_all('/([^{}]+)\{([^{}]*)\}/', $this->generateStyles(false), $rules, PREG_SET_ORDER);
        foreach ($rules as [, $selector, $body]) {
            foreach (array_filter(array_map('trim', explode(';', $body))) as $declaration) {
                [$property, $value] = array_map('trim', explode(':', $declaration, 2) + ['', '']);
                $css[trim($selector)][$property] = $value;
            }
        }

        return $css;
    }

    public function generateHTMLFooter()
    {
        return "</body>\n</html>\n";
    }

    /** Applies a color from the format code, such as [Red], to the text. */
    public function formatColor($pValue, $pFormat)
    {
        $color = preg_match('/^\[(Black|Blue|Cyan|Green|Magenta|Red|White|Yellow)\]/i', $pFormat, $m) ? strtolower($m[1]) : null;
        $text = htmlspecialchars((string) $pValue, ENT_QUOTES, 'UTF-8');

        return $color ? '<span style="color:' . $color . '">' . $text . '</span>' : $text;
    }
}
