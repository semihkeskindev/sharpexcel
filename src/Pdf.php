<?php

use SharpExcel\Compat\Files;

/**
 * PDF is produced by passing the HTML output to a PDF library installed with Composer: mpdf/mpdf,
 * tecnickcom/tcpdf or dompdf/dompdf. Chosen with PHPExcel_Settings::setPdfRendererName(); otherwise the first
 * one installed is used.
 */
class PHPExcel_Writer_PDF implements PHPExcel_Writer_IWriter
{
    /** Name of the library → its class */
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

    /** Settings are passed on to the writer of the chosen library. */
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
