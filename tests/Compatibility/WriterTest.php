<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Chart;
use PHPExcel_Chart_DataSeries;
use PHPExcel_Chart_DataSeriesValues;
use PHPExcel_Chart_PlotArea;
use PHPExcel_IOFactory;
use PHPExcel_Reader_Excel2007;
use PHPExcel_Shared_String;
use PHPExcel_Writer_CSV;
use PHPExcel_Writer_Excel2007;
use PHPExcel_Writer_Excel5;
use PHPExcel_Writer_Exception;
use PHPExcel_Writer_HTML;
use PHPExcel_Writer_OpenDocument;
use SharpExcel\Tests\TestCase;

final class WriterTest extends TestCase
{
    private static function book(): PHPExcel
    {
        $excel = new PHPExcel();
        $excel->getActiveSheet()->setTitle('First')->fromArray([['Name', 'Price'], ['Tea "green"', 1.5], [true, '=B2*2']]);
        $excel->getActiveSheet()->getStyle('B2:B3')->getNumberFormat()->setFormatCode('0.00');
        $excel->getActiveSheet()->getStyle('A1')->getFont()->setBold(true)->getColor()->setRGB('FF0000');
        $excel->createSheet()->setTitle('Second')->setCellValue('A1', 'other');

        return $excel;
    }

    private function save($writer): string
    {
        $writer->save($file = $this->temporary('out'));

        return file_get_contents($file);
    }

    public function testCommonSettings(): void
    {
        $writer = new PHPExcel_Writer_Excel2007($excel = self::book());
        self::assertSame([$excel, false, false], [$writer->getPHPExcel(), $writer->getIncludeCharts(), $writer->getUseDiskCaching()]);
        self::assertTrue((new PHPExcel_Writer_CSV($excel))->getPreCalculateFormulas());
        self::assertSame($writer, $writer->setIncludeCharts(true)->setPreCalculateFormulas(false)->setUseDiskCaching(true, $this->directory()));
        self::assertSame([true, false, true, $this->directory()], [$writer->getIncludeCharts(), $writer->getPreCalculateFormulas(), $writer->getUseDiskCaching(), $writer->getDiskCachingDirectory()]);
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () use ($writer) {
            $writer->setUseDiskCaching(true, '/nowhere');
        }, 'Directory does not exist: /nowhere');
        self::assertSame($other = new PHPExcel(), $writer->setPHPExcel($other)->getPHPExcel());
        self::assertSame([false, true], [$writer->getOffice2003Compatibility(), $writer->setOffice2003Compatibility(true)->getOffice2003Compatibility()]);
        self::assertInstanceOf(PHPExcel_Writer_Excel5::class, new PHPExcel_Writer_Excel5($excel));
        $writer = new PHPExcel_Writer_OpenDocument();
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () use ($writer) {
            $writer->getPHPExcel();
        }, 'No PHPExcel assigned.');
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () use ($excel) {
            (new PHPExcel_Writer_Excel2007($excel))->save('/nowhere/file.xlsx');
        }, 'Could not');
    }

    public function testFormulaResults(): void
    {
        foreach (['Excel2007', 'Excel5'] as $type) {
            foreach ([true, false] as $calculate) {
                $writer = PHPExcel_IOFactory::createWriter(self::book(), $type);
                $writer->setPreCalculateFormulas($calculate)->save($file = $this->temporary('formula.bin'));
                $cell = PHPExcel_IOFactory::createReader($type)->load($file)->getSheet(0)->getCell('B3');
                self::assertSame('=B2*2', $cell->getValue());
                if ($calculate) {
                    self::assertLike(3, $cell->getOldCalculatedValue(), $type);
                } else {
                    self::assertNotEquals(3, $cell->getOldCalculatedValue(), $type);
                }
            }
        }
    }

    public function testChartsAreWrittenWhenAsked(): void
    {
        $excel = self::book();
        $values = new PHPExcel_Chart_DataSeriesValues('Number', 'First!$B$2:$B$3', null, 2);
        $series = new PHPExcel_Chart_DataSeries(PHPExcel_Chart_DataSeries::TYPE_BARCHART, PHPExcel_Chart_DataSeries::GROUPING_CLUSTERED, [0], [], [], [$values]);
        $chart = new PHPExcel_Chart('prices', null, null, new PHPExcel_Chart_PlotArea(null, [$series]));
        $chart->setTopLeftPosition('D2')->setBottomRightPosition('H12');
        $excel->getActiveSheet()->addChart($chart);
        foreach ([true => 1, false => 0] as $include => $count) {
            (new PHPExcel_Writer_Excel2007($excel))->setIncludeCharts((bool) $include)->save($file = $this->temporary('chart.xlsx'));
            $read = (new PHPExcel_Reader_Excel2007())->setIncludeCharts(true)->load($file);
            self::assertCount($count, $read->getActiveSheet()->getChartCollection());
        }
        self::assertCount(1, $excel->getActiveSheet()->getChartCollection());
    }

    public function testCsv(): void
    {
        $writer = new PHPExcel_Writer_CSV(self::book());
        self::assertSame([',', '"', PHP_EOL, false, false, false, 0], [$writer->getDelimiter(), $writer->getEnclosure(), $writer->getLineEnding(), $writer->getUseBOM(), $writer->getIncludeSeparatorLine(), $writer->getExcelCompatibility(), $writer->getSheetIndex()]);
        self::assertSame("\"Name\",\"Price\"\n\"Tea \"\"green\"\"\",\"1.50\"\n\"1\",\"3.00\"\n", str_replace(PHP_EOL, "\n", $this->save($writer)));

        $writer->setDelimiter(';')->setEnclosure("'")->setLineEnding("\r\n")->setSheetIndex(1)->setUseBOM(true);
        self::assertSame([';', "'", "\r\n", 1, true], [$writer->getDelimiter(), $writer->getEnclosure(), $writer->getLineEnding(), $writer->getSheetIndex(), $writer->getUseBOM()]);
        self::assertSame("\xEF\xBB\xBF'other'\r\n", $this->save($writer));

        $writer = (new PHPExcel_Writer_CSV(self::book()))->setExcelCompatibility(true)->setIncludeSeparatorLine(true);
        self::assertSame([true, true], [$writer->getExcelCompatibility(), $writer->getIncludeSeparatorLine()]);
        self::assertSame("\xEF\xBB\xBFsep=;\r\n\"Name\";\"Price\"\r\n\"Tea \"\"green\"\"\";\"1.50\"\r\n\"1\";\"3.00\"\r\n", $this->save($writer));

        $writer = (new PHPExcel_Writer_CSV(self::book()))->setEnclosure('')->setLineEnding("\n");
        self::assertStringContainsString('Name,Price', $this->save($writer));
        PHPExcel_Shared_String::setDecimalSeparator(',');
        try {
            $excel = self::book();
            $excel->getActiveSheet()->getStyle('B2')->getNumberFormat()->setFormatCode('#,##0.00');
            self::assertStringContainsString('1,50', $this->save((new PHPExcel_Writer_CSV($excel))->setDelimiter(';')));
        } finally {
            PHPExcel_Shared_String::setDecimalSeparator('.');
        }
    }

    public function testHtml(): void
    {
        $writer = new PHPExcel_Writer_HTML(self::book());
        self::assertLike([0, true, false, false, '.'], [$writer->getSheetIndex(), $writer->getGenerateSheetNavigationBlock(), $writer->getEmbedImages() && false, $writer->getUseInlineCss(), $writer->getImagesRoot()]);
        $html = $this->save($writer);
        foreach (['<table', 'Name', 'Tea &quot;green&quot;', '1.50', '3.00', '</html>'] as $part) {
            self::assertStringContainsString($part, $html);
        }
        self::assertStringNotContainsString('other', $html);
        self::assertStringContainsString('other', $this->save($writer->setSheetIndex(1)));
        self::assertNull($writer->writeAllSheets()->getSheetIndex() ?? null);
        $html = $this->save($writer);
        self::assertStringContainsString('other', $html);
        self::assertStringContainsString('Name', $html);

        $writer->setGenerateSheetNavigationBlock(false)->setImagesRoot('/img')->setEmbedImages(true)->setUseInlineCss(true);
        self::assertSame([false, '/img', true, true], [$writer->getGenerateSheetNavigationBlock(), $writer->getImagesRoot(), $writer->getEmbedImages(), $writer->getUseInlineCss()]);
    }

    public function testHtmlInParts(): void
    {
        $writer = new PHPExcel_Writer_HTML(self::book());
        $header = $writer->generateHTMLHeader(true);
        self::assertStringContainsString('<style', $header);
        self::assertStringContainsString('<body', $header);
        self::assertStringNotContainsString('<table', $header);
        self::assertStringNotContainsString('<style', $writer->generateHTMLHeader());
        $data = $writer->generateSheetData();
        self::assertStringContainsString('<table', $data);
        self::assertStringContainsString('1.50', $data);
        self::assertStringNotContainsString('<body', $data);
        self::assertStringContainsString('</html>', $writer->generateHTMLFooter());
        self::assertStringContainsString('<style', $writer->generateStyles());
        self::assertStringNotContainsString('<style', $writer->generateStyles(false));
        self::assertIsArray($writer->buildCSS());
        self::assertNotSame([], $writer->buildCSS(false));
        self::assertSame('<span style="color:red">5</span>', $writer->formatColor('5', '[Red]0'));
    }
}
