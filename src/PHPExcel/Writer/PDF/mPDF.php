<?php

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
