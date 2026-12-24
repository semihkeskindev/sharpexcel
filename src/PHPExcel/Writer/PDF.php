<?php

/**
 * PDF is produced by passing the HTML output to a PDF library installed with Composer: mpdf/mpdf,
 * tecnickcom/tcpdf or dompdf/dompdf. Chosen with PHPExcel_Settings::setPdfRendererName(); otherwise the first
 * one installed is used.
 */
class PHPExcel_Writer_PDF implements PHPExcel_Writer_IWriter
{
    use \SharpExcel\Compat\NotSerializable;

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
