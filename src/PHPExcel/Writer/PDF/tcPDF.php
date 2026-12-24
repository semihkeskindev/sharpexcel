<?php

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
