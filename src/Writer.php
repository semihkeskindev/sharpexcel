<?php

use SharpExcel\Compat\Files;

interface PHPExcel_Writer_IWriter
{
    public function save($pFilename = null);
}

/** Settings shared by the writers. */
abstract class PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    /** Name of the format in the engine */
    protected const FORMAT = '';

    /** @var PHPExcel */
    protected $phpExcel;

    /** @var bool|null null: never set, charts are written */
    protected $includeCharts;

    /** @var bool */
    protected $preCalculateFormulas = true;

    /** @var bool */
    protected $useDiskCaching = false;

    /** @var string */
    protected $diskCachingDirectory = './';

    public function __construct(?PHPExcel $pPHPExcel = null)
    {
        $this->phpExcel = $pPHPExcel;
    }

    public function getIncludeCharts()
    {
        return (bool) $this->includeCharts;
    }

    /** Charts are written by default; they are left out only if false is given explicitly. */
    public function setIncludeCharts($pValue = false)
    {
        $this->includeCharts = (bool) $pValue;

        return $this;
    }

    public function getPreCalculateFormulas()
    {
        return $this->preCalculateFormulas;
    }

    /** false: formula results are not written to the file, Excel calculates them on opening. */
    public function setPreCalculateFormulas($pValue = true)
    {
        $this->preCalculateFormulas = (bool) $pValue;

        return $this;
    }

    public function getUseDiskCaching()
    {
        return $this->useDiskCaching;
    }

    /** The file is prepared in memory; this setting is only stored. */
    public function setUseDiskCaching($pValue = false, $pDirectory = null)
    {
        $this->useDiskCaching = (bool) $pValue;
        if ($pDirectory !== null) {
            if (!is_dir($pDirectory)) {
                throw new PHPExcel_Writer_Exception("Directory does not exist: $pDirectory");
            }
            $this->diskCachingDirectory = $pDirectory;
        }

        return $this;
    }

    public function getDiskCachingDirectory()
    {
        return $this->diskCachingDirectory;
    }

    public function getPHPExcel()
    {
        if (!$this->phpExcel) {
            throw new PHPExcel_Writer_Exception('No PHPExcel assigned.');
        }

        return $this->phpExcel;
    }

    public function setPHPExcel(?PHPExcel $pPHPExcel = null)
    {
        $this->phpExcel = $pPHPExcel;

        return $this;
    }

    /** Write options for the engine. */
    protected function options(): array
    {
        return ['calculate' => $this->preCalculateFormulas];
    }

    /** The content of the file: to put it directly into a database, an e-mail or an HTTP response. */
    public function toString(): string
    {
        $excel = $this->getPHPExcel();
        if ($this->includeCharts === false) {
            $excel = $this->withoutCharts($excel);
        }

        return $excel->toString(static::FORMAT, $this->options());
    }

    private function withoutCharts(PHPExcel $excel): PHPExcel
    {
        foreach ($excel->getAllSheets() as $sheet) {
            if ($sheet->getChartCount() > 0) {
                $copy = $excel->copy();
                foreach ($copy->getAllSheets() as $copied) {
                    $copied->getChartCollection()->exchangeArray([]);
                }

                return $copy;
            }
        }

        return $excel;
    }

    /** @param string $pFilename a file path or "php://output" */
    public function save($pFilename = null)
    {
        Files::write((string) $pFilename, $this->toString());
    }
}

/** .xlsx */
class PHPExcel_Writer_Excel2007 extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Xlsx';

    /** @var bool */
    private $office2003Compatibility = false;

    public function getOffice2003Compatibility()
    {
        return $this->office2003Compatibility;
    }

    /** Only stored. */
    public function setOffice2003Compatibility($pValue = false)
    {
        $this->office2003Compatibility = (bool) $pValue;

        return $this;
    }
}

/** .xls: at most 65,536 rows and 256 columns. Charts are not written. */
class PHPExcel_Writer_Excel5 extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Xls';

    public function setTempDir($pValue = '')
    {
        return $this;
    }
}

/** .ods */
class PHPExcel_Writer_OpenDocument extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Ods';
}

class PHPExcel_Writer_CSV extends PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    protected const FORMAT = 'Csv';

    /** @var string */
    private $delimiter = ',';

    /** @var string */
    private $enclosure = '"';

    /** @var string */
    private $lineEnding = PHP_EOL;

    /** @var int */
    private $sheetIndex = 0;

    /** @var bool */
    private $useBOM = false;

    /** @var bool */
    private $includeSeparatorLine = false;

    /** @var bool */
    private $excelCompatibility = false;

    /** @var bool */
    private $escapeFormulas = false;

    protected function options(): array
    {
        if ($this->excelCompatibility) {
            $this->setUseBOM(true)->setIncludeSeparatorLine(true)->setEnclosure('"')->setDelimiter(';')->setLineEnding("\r\n");
        }

        return parent::options() + [
            'sheet' => $this->sheetIndex, 'delimiter' => $this->delimiter, 'enclosure' => $this->enclosure, 'encloseAll' => true,
            'lineEnding' => $this->lineEnding, 'bom' => $this->useBOM, 'separatorLine' => $this->includeSeparatorLine,
            'decimalSeparator' => PHPExcel_Shared_String::getDecimalSeparator(), 'escapeFormulas' => $this->escapeFormulas,
        ];
    }

    public function getDelimiter()
    {
        return $this->delimiter;
    }

    public function setDelimiter($pValue = ',')
    {
        $this->delimiter = $pValue;

        return $this;
    }

    public function getEnclosure()
    {
        return $this->enclosure;
    }

    public function setEnclosure($pValue = '"')
    {
        $this->enclosure = $pValue == '' ? '' : $pValue;

        return $this;
    }

    public function getLineEnding()
    {
        return $this->lineEnding;
    }

    public function setLineEnding($pValue = PHP_EOL)
    {
        $this->lineEnding = $pValue;

        return $this;
    }

    public function getUseBOM()
    {
        return $this->useBOM;
    }

    /** So that Excel shows non-ASCII characters correctly. */
    public function setUseBOM($pValue = false)
    {
        $this->useBOM = (bool) $pValue;

        return $this;
    }

    public function getIncludeSeparatorLine()
    {
        return $this->includeSeparatorLine;
    }

    public function setIncludeSeparatorLine($pValue = false)
    {
        $this->includeSeparatorLine = (bool) $pValue;

        return $this;
    }

    public function getExcelCompatibility()
    {
        return $this->excelCompatibility;
    }

    /** Writes with a BOM, a "sep=;" line, semicolons and CRLF. */
    public function setExcelCompatibility($pValue = false)
    {
        $this->excelCompatibility = (bool) $pValue;

        return $this;
    }

    public function getSheetIndex()
    {
        return $this->sheetIndex;
    }

    public function setSheetIndex($pValue = 0)
    {
        $this->sheetIndex = (int) $pValue;

        return $this;
    }

    /**
     * Against formula injection: puts an apostrophe before text starting with = + - @.
     * Turn it on when writing data that comes from users to a CSV that will be opened in Excel.
     */
    public function setEscapeFormulas(bool $on = true): self
    {
        $this->escapeFormulas = $on;

        return $this;
    }
}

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
