<?php

namespace SharpExcel\Tests;

use BadMethodCallException;
use Dompdf\Dompdf;
use Mpdf\Mpdf;
use PHPExcel;
use PHPExcel_IOFactory;
use PHPExcel_Settings;
use PHPExcel_Worksheet_PageSetup;
use PHPExcel_Writer_Exception;
use PHPExcel_Writer_PDF;
use PHPExcel_Writer_PDF_DomPDF;
use PHPExcel_Writer_PDF_mPDF;
use PHPExcel_Writer_PDF_tcPDF;
use ReflectionProperty;
use TCPDF;

/** The libraries are not needed for development; tests/Fixtures/pdf-libraries.php stands in for the missing ones. */
final class PdfTest extends TestCase
{
    protected function setUp(): void
    {
        parent::setUp();
        $this->renderer(null);
    }

    protected function tearDown(): void
    {
        $this->renderer(null);
        parent::tearDown();
    }

    /** Forgets the library chosen by another test. */
    private function renderer(?string $name): void
    {
        $property = new ReflectionProperty(PHPExcel_Settings::class, 'pdfRendererName');
        if (PHP_VERSION_ID < 80100) {
            $property->setAccessible(true);
        }
        PHP_VERSION_ID < 70400 ? $property->setValue($name) : $property->setValue(null, $name);
    }

    private static function workbook(): PHPExcel
    {
        $workbook = new PHPExcel();
        $workbook->getProperties()->setTitle('Prices');
        $sheet = $workbook->getActiveSheet()->fromArray([['Name', 'Price'], ["font-family:'Arial',sans-serif", 2]]);
        foreach (['A1' => 'Calibri', 'B1' => 'Times New Roman', 'A2' => 'Courier New', 'B2' => 'Installed'] as $cell => $font) {
            $sheet->getStyle($cell)->getFont()->setName($font);
        }

        return $workbook;
    }

    /** @return array the calls that a stand-in received */
    private static function calls(string $pdf): array
    {
        self::assertStringStartsWith('%PDF-{', $pdf);

        return json_decode(substr($pdf, 5), true);
    }

    /** @return string[] the fonts named in the style sheet */
    private static function fonts(string $html): array
    {
        preg_match_all("/font-family:'([^']+)'/", substr($html, 0, (int) strpos($html, '</style>')), $m);

        return array_values(array_unique($m[1]));
    }

    /** Has to be the first test: afterwards the stand-ins are loaded. */
    public function testWithoutALibrary(): void
    {
        if (class_exists(Mpdf::class) || class_exists(TCPDF::class) || class_exists(Dompdf::class)) {
            self::markTestSkipped('A PDF library is installed.');
        }
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () {
            new PHPExcel_Writer_PDF(self::workbook());
        }, 'No PDF library is not installed. Run "composer require mpdf/mpdf"');
        $this->renderer(PHPExcel_Settings::PDF_RENDERER_TCPDF);
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () {
            PHPExcel_IOFactory::createWriter(self::workbook(), 'PDF');
        }, 'tcPDF is not installed.');
    }

    /** The real libraries, if they are installed: the result is a PDF file. */
    public function testRealLibraries(): void
    {
        $tested = 0;
        foreach (['mPDF' => Mpdf::class, 'tcPDF' => TCPDF::class, 'DomPDF' => Dompdf::class] as $name => $class) {
            if (!class_exists($class)) {
                continue;
            }
            $this->renderer($name);
            // The libraries themselves use deprecated features in new versions of PHP.
            $level = error_reporting(E_ALL & ~E_DEPRECATED);
            try {
                (new PHPExcel_Writer_PDF(self::workbook()))->setOrientation('landscape')->save($file = $this->temporary("$name.pdf"));
            } finally {
                error_reporting($level);
            }
            $pdf = file_get_contents($file);
            self::assertSame(1, preg_match('/^%PDF-1\.\d/', $pdf), $name);
            self::assertSame(1, preg_match('~/MediaBox\s*\[\s*0(?:\.0+)?\s+0(?:\.0+)?\s+(84[12]\.\d+)\s+(59[45]\.\d+)~', $pdf), "$name writes a landscape A4 page");
            ++$tested;
        }
        if ($tested === 0) {
            self::markTestSkipped('No PDF library is installed.');
        }
    }

    private function useStandIns(): void
    {
        if (class_exists('Composer\InstalledVersions') && (class_exists(Mpdf::class) || class_exists(TCPDF::class) || class_exists(Dompdf::class)) && !defined('SharpExcel\Tests\STAND_INS')) {
            self::markTestSkipped('A real PDF library is installed.');
        }
        defined('SharpExcel\Tests\STAND_INS') || define('SharpExcel\Tests\STAND_INS', true);
        require_once __DIR__ . '/Fixtures/pdf-libraries.php';
    }

    public function testMpdf(): void
    {
        $this->useStandIns();
        $writer = new PHPExcel_Writer_PDF(self::workbook());
        $calls = self::calls($writer->toString());
        self::assertEquals(['format' => [210, 297], 'tempDir' => sys_get_temp_dir()], $calls['config'], 'mPDF is preferred, A4 is the default');
        self::assertSame(['Prices', 'S'], [$calls['title'], $calls['destination']]);
        self::assertStringContainsString('Price', $calls['html']);
        self::assertSame($writer, $writer->setFont('dejavusans'));
        self::assertSame('dejavusans', self::calls($writer->toString())['config']['default_font']);
    }

    public function testDompdf(): void
    {
        $this->useStandIns();
        self::assertTrue(PHPExcel_Settings::setPdfRenderer(PHPExcel_Settings::PDF_RENDERER_DOMPDF, $this->directory()));
        $calls = self::calls((new PHPExcel_Writer_PDF(self::workbook()))->toString());
        self::assertEquals(['isRemoteEnabled' => false, 'tempDir' => sys_get_temp_dir(), 'defaultFont' => 'DejaVu Sans'], $calls['config'], 'nothing may be fetched from the internet');
        self::assertSame(['UTF-8', true], [$calls['encoding'], $calls['rendered']]);
        self::assertEqualsWithDelta([0, 0, 595.28, 841.89], $calls['paper'], 0.01);
        self::assertEqualsCanonicalizing(['DejaVu Sans', 'DejaVu Serif', 'DejaVu Sans Mono', 'Installed'], self::fonts($calls['html']));
        self::assertStringContainsString("font-family:'Arial',sans-serif", html_entity_decode((string) strstr($calls['html'], '<body'), ENT_QUOTES), 'the text of a cell is not touched');
        $writer = (new PHPExcel_Writer_PDF_DomPDF(self::workbook()))->setFont('installed');
        self::assertEqualsCanonicalizing(['installed', 'Installed'], self::fonts(self::calls($writer->toString())['html']));
    }

    public function testTcpdf(): void
    {
        $this->useStandIns();
        PHPExcel_Settings::setPdfRendererName(PHPExcel_Settings::PDF_RENDERER_TCPDF);
        $workbook = self::workbook();
        $workbook->getActiveSheet()->getPageSetup()->setOrientation(PHPExcel_Worksheet_PageSetup::ORIENTATION_LANDSCAPE)->setPaperSize(PHPExcel_Worksheet_PageSetup::PAPERSIZE_LETTER);
        PHPExcel_IOFactory::createWriter($workbook, 'PDF')->save($file = $this->temporary('a.pdf'));
        $calls = self::calls(file_get_contents($file));
        self::assertEquals(['L', 'mm', [215.9, 279.4]], $calls['config'], 'the page of the sheet');
        self::assertSame([false, false, ['freesans'], 'Prices', 1], [$calls['header'], $calls['footer'], $calls['fonts'], $calls['title'], $calls['pages']]);
        self::assertEqualsCanonicalizing(['freesans', 'freeserif', 'freemono', 'Installed'], self::fonts($calls['html']));
        self::assertSame(['dejavusans'], self::calls((new PHPExcel_Writer_PDF_tcPDF($workbook))->setFont('dejavusans')->toString())['fonts']);
    }

    public function testSettings(): void
    {
        $this->useStandIns();
        $writer = new PHPExcel_Writer_PDF_mPDF(self::workbook());
        self::assertSame(['', null, null, sys_get_temp_dir()], [$writer->getFont(), $writer->getPaperSize(), $writer->getOrientation(), $writer->getTempDir()]);
        $writer->setPaperSize(PHPExcel_Worksheet_PageSetup::PAPERSIZE_A3)->setOrientation('landscape')->setTempDir($this->directory());
        self::assertSame([8, 'landscape', $this->directory()], [$writer->getPaperSize(), $writer->getOrientation(), $writer->getTempDir()]);
        self::assertEquals(['format' => [420, 297], 'tempDir' => $this->directory()], self::calls($writer->toString())['config']);
        self::assertEquals([210, 297], self::calls($writer->setPaperSize(9999)->setOrientation('portrait')->toString())['config']['format'], 'an unknown paper size is A4');
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () use ($writer) {
            $writer->setTempDir('/nowhere');
        }, 'Directory does not exist: /nowhere');
        self::assertThrows(BadMethodCallException::class, static function () {
            (new PHPExcel_Writer_PDF(self::workbook()))->makeCoffee();
        }, 'Call to undefined method PHPExcel_Writer_PDF::makeCoffee()');
        self::assertSame(1, (new PHPExcel_Writer_PDF(self::workbook()))->setSheetIndex(1)->getSheetIndex());
    }
}
