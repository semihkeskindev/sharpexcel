<?php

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
