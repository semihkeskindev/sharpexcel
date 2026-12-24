<?php

use SharpExcel\Compat\Files;

/**
 * PDF, HTML çıktısını Composer ile kurulmuş bir PDF kitaplığına vererek üretilir: mpdf/mpdf,
 * tecnickcom/tcpdf ya da dompdf/dompdf. PHPExcel_Settings::setPdfRendererName() ile seçilir;
 * seçilmezse kurulu olan ilki kullanılır.
 */
class PHPExcel_Writer_PDF implements PHPExcel_Writer_IWriter
{
    /** Kitaplık adı → sınıfı */
    private const RENDERERS = [
        PHPExcel_Settings::PDF_RENDERER_MPDF => 'Mpdf\Mpdf',
        PHPExcel_Settings::PDF_RENDERER_TCPDF => 'TCPDF',
        PHPExcel_Settings::PDF_RENDERER_DOMPDF => 'Dompdf\Dompdf',
    ];

    /** @var PHPExcel_Writer_PDF_Core */
    private $renderer;

    public function __construct(PHPExcel $phpExcel)
    {
        $name = PHPExcel_Settings::getPdfRendererName();
        if ($name === null) {
            foreach (self::RENDERERS as $candidate => $class) {
                if (class_exists($class)) {
                    $name = $candidate;
                    break;
                }
            }
        }
        if ($name === null || !class_exists(self::RENDERERS[$name])) {
            throw new PHPExcel_Writer_Exception(($name ?? 'No PDF library') . ' is not installed. Run "composer require mpdf/mpdf" (or tecnickcom/tcpdf, dompdf/dompdf).');
        }
        $writer = 'PHPExcel_Writer_PDF_' . $name;
        $this->renderer = new $writer($phpExcel);
    }

    /** Ayarlar seçilen kitaplığın yazıcısına iletilir. */
    public function __call($name, $arguments)
    {
        if (!is_callable([$this->renderer, $name])) {
            throw new BadMethodCallException('Call to undefined method ' . __CLASS__ . '::' . $name . '()');
        }
        $result = $this->renderer->$name(...$arguments);

        return $result === $this->renderer ? $this : $result;
    }

    public function save($pFilename = null)
    {
        $this->renderer->save($pFilename);
    }
}

abstract class PHPExcel_Writer_PDF_Core extends PHPExcel_Writer_HTML
{
    /** Kâğıt kodu → milimetre olarak en ve boy (dikey) */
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
     * Calibri, Arial gibi yazı tipleri PDF kitaplıklarında yoktur; yerlerine geçen Helvetica'da ise ğ, ş, ı, İ
     * bulunmaz ve "?" basılır. Kurulu olmayanlar, kitaplıkla gelen geniş kapsamlı bir yazı tipine çevrilir.
     *
     * @param string[] $substitutes düz, tırnaklı ve eş aralıklı yazı tipinin yerine geçecek adlar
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

        // Yalnızca biçim bölümüne ve etiketlere bakılır; hücre metnine dokunulmaz.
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

    /** Verilmezse sayfanın kendi ayarı, o da yoksa A4 kullanılır. */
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

class PHPExcel_Writer_PDF_mPDF extends PHPExcel_Writer_PDF_Core implements PHPExcel_Writer_IWriter
{
    protected function render(string $html, float $width, float $height): string
    {
        $pdf = new \Mpdf\Mpdf(['format' => [$width, $height], 'tempDir' => $this->getTempDir()] + ($this->getFont() !== '' ? ['default_font' => $this->getFont()] : []));
        $pdf->SetTitle($this->getPHPExcel()->getProperties()->getTitle());
        $pdf->WriteHTML($html);

        return $pdf->Output('', 'S');
    }
}

class PHPExcel_Writer_PDF_tcPDF extends PHPExcel_Writer_PDF_Core implements PHPExcel_Writer_IWriter
{
    protected function render(string $html, float $width, float $height): string
    {
        $pdf = new \TCPDF($width > $height ? 'L' : 'P', 'mm', [min($width, $height), max($width, $height)]);
        $pdf->setPrintHeader(false);
        $pdf->setPrintFooter(false);
        $font = $this->getFont();
        $pdf->SetFont($font !== '' ? $font : 'freesans');
        $pdf->SetTitle($this->getPHPExcel()->getProperties()->getTitle());
        $pdf->AddPage();
        $pdf->writeHTML($this->substituteFonts($html, $font !== '' ? [$font, $font, $font] : ['freesans', 'freeserif', 'freemono'], static function (string $family) use ($pdf) {
            $key = preg_replace('/[^a-z0-9_]/', '', strtolower($family));

            return !in_array($key, ['helvetica', 'times', 'timesnewroman', 'courier', 'symbol', 'zapfdingbats'], true) && $pdf->getFontFamilyName($family) === $key;
        }));

        return $pdf->Output('', 'S');
    }
}

class PHPExcel_Writer_PDF_DomPDF extends PHPExcel_Writer_PDF_Core implements PHPExcel_Writer_IWriter
{
    protected function render(string $html, float $width, float $height): string
    {
        $font = $this->getFont();
        $pdf = new \Dompdf\Dompdf(['isRemoteEnabled' => false, 'tempDir' => $this->getTempDir(), 'defaultFont' => $font !== '' ? $font : 'DejaVu Sans']);
        $pdf->loadHtml($this->substituteFonts($html, $font !== '' ? [$font, $font, $font] : ['DejaVu Sans', 'DejaVu Serif', 'DejaVu Sans Mono'], static function (string $family) use ($pdf) {
            return !in_array(strtolower($family), ['helvetica', 'arial', 'times', 'times-roman', 'courier', 'symbol', 'zapfdingbats'], true)
                && $pdf->getFontMetrics()->getFamily($family) !== null;
        }), 'UTF-8');
        $pdf->setPaper([0, 0, $width * 72 / 25.4, $height * 72 / 25.4]);
        $pdf->render();

        return (string) $pdf->output();
    }
}
