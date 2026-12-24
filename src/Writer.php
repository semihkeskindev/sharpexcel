<?php

use SharpExcel\Compat\Files;

interface PHPExcel_Writer_IWriter
{
    public function save($pFilename = null);
}

/** Yazıcıların ortak ayarları. */
abstract class PHPExcel_Writer_Abstract implements PHPExcel_Writer_IWriter
{
    /** Motordaki biçim adı */
    protected const FORMAT = '';

    /** @var PHPExcel */
    protected $phpExcel;

    /** @var bool|null null: hiç ayarlanmadı, grafikler yazılır */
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

    /** Grafikler varsayılan olarak yazılır; açıkça false verilirse yazılmaz. */
    public function setIncludeCharts($pValue = false)
    {
        $this->includeCharts = (bool) $pValue;

        return $this;
    }

    public function getPreCalculateFormulas()
    {
        return $this->preCalculateFormulas;
    }

    /** false: formül sonuçları dosyaya yazılmaz, Excel açılışta hesaplar. */
    public function setPreCalculateFormulas($pValue = true)
    {
        $this->preCalculateFormulas = (bool) $pValue;

        return $this;
    }

    public function getUseDiskCaching()
    {
        return $this->useDiskCaching;
    }

    /** Dosya bellekte hazırlanır; bu ayar yalnızca saklanır. */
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

    /** Motorun yazma seçenekleri. */
    protected function options(): array
    {
        return ['calculate' => $this->preCalculateFormulas];
    }

    /** Dosyanın içeriği: veritabanına, e-postaya ya da HTTP yanıtına doğrudan koymak için. */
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

    /** @param string $pFilename dosya yolu ya da "php://output" */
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

    /** Yalnızca saklanır. */
    public function setOffice2003Compatibility($pValue = false)
    {
        $this->office2003Compatibility = (bool) $pValue;

        return $this;
    }
}

/** .xls: en çok 65.536 satır ve 256 sütun. Grafikler yazılmaz. */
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

    /** Excel'in Türkçe karakterleri doğru açması için. */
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

    /** BOM, "sep=;" satırı, noktalı virgül ve CRLF ile yazar. */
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
     * Formül enjeksiyonuna karşı: = + - @ ile başlayan metinlerin başına tek tırnak koyar.
     * Kullanıcıdan gelen verileri Excel'de açılacak CSV'ye yazarken açın.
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

    /** Yalnızca saklanır; sayfalar başlıklarıyla alt alta yazılır. */
    public function setGenerateSheetNavigationBlock($pValue = true)
    {
        $this->generateSheetNavigationBlock = (bool) $pValue;

        return $this;
    }

    public function getImagesRoot()
    {
        return $this->imagesRoot;
    }

    /** Resimler her zaman HTML'in içine gömülür; bu ayar yalnızca saklanır. */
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

    /** Belgenin verilen iki etiket arasındaki bölümü. */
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

    /** Yalnızca tablolar; stiller generateStyles() ile alınır. */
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

    /** @return array<string, array<string, string>> seçici → [özellik → değer] */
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

    /** Biçim kodundaki [Red] gibi rengi metne uygular. */
    public function formatColor($pValue, $pFormat)
    {
        $color = preg_match('/^\[(Black|Blue|Cyan|Green|Magenta|Red|White|Yellow)\]/i', $pFormat, $m) ? strtolower($m[1]) : null;
        $text = htmlspecialchars((string) $pValue, ENT_QUOTES, 'UTF-8');

        return $color ? '<span style="color:' . $color . '">' . $text . '</span>' : $text;
    }
}
