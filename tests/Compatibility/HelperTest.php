<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Cell;
use PHPExcel_Cell_AdvancedValueBinder;
use PHPExcel_Cell_DefaultValueBinder;
use PHPExcel_Chart;
use PHPExcel_Chart_Axis;
use PHPExcel_Chart_DataSeries;
use PHPExcel_Chart_DataSeriesValues;
use PHPExcel_Chart_GridLines;
use PHPExcel_Chart_Legend;
use PHPExcel_Chart_PlotArea;
use PHPExcel_DocumentSecurity;
use PHPExcel_Exception;
use PHPExcel_HashTable;
use PHPExcel_Helper_HTML;
use PHPExcel_NamedRange;
use PHPExcel_Reader_Excel2003XML;
use PHPExcel_ReferenceHelper;
use PHPExcel_RichText;
use PHPExcel_RichText_TextElement;
use PHPExcel_Shared_Drawing;
use PHPExcel_Style_Color;
use PHPExcel_Style_Font;
use PHPExcel_Worksheet;
use PHPExcel_Worksheet_Drawing;
use PHPExcel_Worksheet_MemoryDrawing;
use SharpExcel\Tests\TestCase;

final class HelperTest extends TestCase
{
    /** @return array[] [text, bold, italic, underline, strike, color, size, name] of every part of the text */
    private static function runs(PHPExcel_RichText $text): array
    {
        $runs = [];
        foreach ($text->getRichTextElements() as $element) {
            $font = $element->getFont();
            $runs[] = $font ? [$element->getText(), $font->getBold(), $font->getItalic(), $font->getUnderline() !== 'none', $font->getStrikethrough(), strtoupper($font->getColor()->getRGB()), (float) $font->getSize(), $font->getName()] : [$element->getText()];
        }

        return $runs;
    }

    public function testHtmlToRichText(): void
    {
        $helper = new PHPExcel_Helper_HTML();
        self::assertSame('plain bold italic', trim($helper->toRichTextObject('plain <b>bold</b> <i>italic</i>')->getPlainText()));
        $runs = self::runs($helper->toRichTextObject('<b>b</b><i>i</i><u>u</u><font color="#ff0000" size="16" face="Arial">f</font><strong>s</strong><em>e</em><del>d</del>'));
        self::assertSame(['b', 'i', 'u', 'f', 's', 'e', 'd'], array_map('trim', array_column($runs, 0)));
        self::assertSame([true, false, false, false, true, false, false], array_column($runs, 1));
        self::assertSame([false, true, false, false, false, true, false], array_column($runs, 2));
        self::assertSame([false, false, true, false, false, false, false], array_column($runs, 3));
        self::assertSame([false, false, false, false, false, false, true], array_column($runs, 4));
        self::assertSame(['FF0000', 16.0, 'Arial'], array_slice($runs[3], 5));
        self::assertSame("one\ntwo", $helper->toRichTextObject('one<br>two')->getPlainText());
        $runs = $helper->toRichTextObject('x<sup>2</sup><sub>3</sub>')->getRichTextElements();
        self::assertSame([true, true], [$runs[1]->getFont()->getSuperScript(), $runs[2]->getFont()->getSubScript()]);
        $runs = self::runs($helper->toRichTextObject('<font color="red">a</font><font color="#00FF00">b</font><font color="navy">c</font>'));
        self::assertSame(['FF0000', '00FF00', '000080'], array_column($runs, 5));
    }

    public function testHashTable(): void
    {
        $red = new PHPExcel_Style_Color('FFFF0000');
        $blue = new PHPExcel_Style_Color('FF0000FF');
        $table = new PHPExcel_HashTable([$red, new PHPExcel_Style_Color('FFFF0000'), $blue]);
        self::assertSame(2, $table->count());
        self::assertSame($blue, $table->getByIndex(1));
        self::assertSame($red, $table->getByHashCode($red->getHashCode()));
        self::assertSame(1, $table->getIndexForHashCode($blue->getHashCode()));
        $table->remove($red);
        self::assertSame([1, null], [$table->count(), $table->getByHashCode($red->getHashCode())]);
        $copy = clone $table;
        $copy->clear();
        self::assertSame([0, []], [$copy->count(), $copy->toArray()]);
        self::assertSame(1, $table->count());
    }

    public function testNamedRangeObjects(): void
    {
        $excel = new PHPExcel();
        $sheet = $excel->getActiveSheet()->setTitle('One')->setCellValue('A1', 5)->setCellValue('B1', 7);
        $other = $excel->createSheet()->setTitle('Two');
        $name = new PHPExcel_NamedRange('Rate', $sheet, 'A1');
        $excel->addNamedRange($name);
        self::assertSame(['Rate', 'A1', false, null], [$name->getName(), $name->getRange(), $name->getLocalOnly(), $name->getScope()]);
        self::assertSame($sheet, $name->getWorksheet());
        $other->setCellValue('A1', '=Rate*2');
        self::assertLike(10, $other->getCell('A1')->getCalculatedValue());
        $name->setRange('B1');
        self::assertSame('B1', PHPExcel_NamedRange::resolveRange('Rate', $sheet)->getRange());
        self::assertSame($name, $name->setScope($sheet));
        self::assertSame([true, $sheet], [$name->getLocalOnly(), $name->getScope()]);
        self::assertSame($name, $name->setName($name->getName())->setWorksheet($name->getWorksheet()));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            new PHPExcel_NamedRange(null, $sheet);
        }, 'Parameters can not be null.');
        self::assertNull($excel->getNamedRange('Missing'));
        self::assertInstanceOf(PHPExcel_NamedRange::class, clone $name);
    }

    public function testDocumentSecurityObject(): void
    {
        $security = new PHPExcel_DocumentSecurity();
        self::assertFalse($security->isSecurityEnabled());
        $security->setLockStructure(true)->setWorkbookPassword('secret');
        self::assertSame([true, true, 'DAA7'], [$security->isSecurityEnabled(), $security->getLockStructure(), $security->getWorkbookPassword()]);
        $copy = clone $security;
        $copy->setLockStructure(false);
        self::assertTrue($security->getLockStructure());
        $excel = new PHPExcel();
        $excel->setSecurity($security);
        self::assertSame($security, $excel->getSecurity());
    }

    public function testRemovingWithTheReferenceHelper(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet()->fromArray([[1, 2, 3], [4, 5, 6], [7, 8, 9]]);
        $helper = PHPExcel_ReferenceHelper::getInstance();
        $helper->insertNewBefore('A3', 0, -1, $sheet);
        self::assertLike([1, 7], [$sheet->getCell('A1')->getValue(), $sheet->getCell('A2')->getValue()]);
        $helper->insertNewBefore('C1', -1, 0, $sheet);
        self::assertLike([1, 3], [$sheet->getCell('A1')->getValue(), $sheet->getCell('B1')->getValue()]);
        self::assertSame(['A1', 'Sheet!A5', '=SUM(1:4)', '=SUM(B:D)'], [
            $helper->updateCellReference('A1', 'B2', 1, 1), $helper->updateCellReference('Sheet!A5', 'A1', 1, 1),
            $helper->updateFormulaReferences('=SUM(1:3)', 'A2', 0, 1), $helper->updateFormulaReferences('=SUM(B:C)', 'C1', 1, 0),
        ]);
        self::assertThrows(PHPExcel_Exception::class, static function () {
            $helper = PHPExcel_ReferenceHelper::getInstance();
            clone $helper;
        });
    }

    public function testCellHelpers(): void
    {
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Cell::columnIndexFromString('AAAA');
        });
        $sheet = (new PHPExcel())->getActiveSheet()->setCellValue('A1', 5);
        $cell = $sheet->getCell('A1');
        $cell->notifyCacheController();
        self::assertLike(5, $cell->getValue());
        self::assertSame($sheet, $cell->getWorksheet());
        self::assertLike([[1, 1], [2, 3]], PHPExcel_Cell::rangeBoundaries('A1:B3'));
        PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_AdvancedValueBinder());
        try {
            $sheet->setCellValue('B1', 7)->setCellValue('B2', '$12.50')->setCellValue('B3', '12%');
            self::assertLike([7, 12.5, 0.12], [$sheet->getCell('B1')->getValue(), $sheet->getCell('B2')->getValue(), $sheet->getCell('B3')->getValue()]);
            self::assertStringContainsString('0.00', $sheet->getStyle('B2')->getNumberFormat()->getFormatCode());
        } finally {
            PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_DefaultValueBinder());
        }
        $dimension = $sheet->getColumnDimension('B');
        self::assertSame(['B', 'C'], [$dimension->getColumnIndex(), $dimension->setColumnIndex('C')->getColumnIndex()]);
        $dimension = $sheet->getRowDimension(3);
        self::assertLike([3, 5], [$dimension->getRowIndex(), $dimension->setRowIndex(5)->getRowIndex()]);
        self::assertSame(['A1', 'B1', 'B2', 'B3'], $sheet->sortCellCollection() ?? $sheet->getCellCollection());
    }

    public function testRichTextElement(): void
    {
        $element = new PHPExcel_RichText_TextElement('a');
        $copy = clone $element;
        self::assertSame(['b', 'a', null], [$element->setText('b')->getText(), $copy->getText(), $element->getFont()]);
    }

    public function testDrawingHelpers(): void
    {
        $font = new PHPExcel_Style_Font();
        self::assertEqualsWithDelta(10.7, PHPExcel_Shared_Drawing::pixelsToCellDimension(75, $font->setName('Calibri')->setSize(11)), 0.3);
        $drawing = new PHPExcel_Worksheet_Drawing();
        $drawing->setName('Logo')->getShadow()->setVisible(true)->getColor()->setRGB('FF0000');
        $copy = clone $drawing;
        $copy->setName('Other');
        self::assertSame('Logo', $drawing->getName());
        $memory = new PHPExcel_Worksheet_MemoryDrawing();
        self::assertSame([null, 'imagepng', 'image/png'], [$memory->getImageResource(), $memory->getRenderingFunction(), $memory->getMimeType()]);
    }

    public function testChartParts(): void
    {
        $chart = new PHPExcel_Chart('c', null, new PHPExcel_Chart_Legend(), new PHPExcel_Chart_PlotArea(null, []));
        self::assertInstanceOf(PHPExcel_Chart_Axis::class, $chart->getChartAxisX());
        self::assertInstanceOf(PHPExcel_Chart_Axis::class, $chart->getChartAxisY());
        self::assertInstanceOf(PHPExcel_Chart_GridLines::class, $chart->getMajorGridlines());
        self::assertInstanceOf(PHPExcel_Chart_GridLines::class, $chart->getMinorGridlines());
        $axis = new PHPExcel_Chart_Axis();
        self::assertSame(['General', '1'], [$axis->getAxisNumberFormat(), (string) $axis->getAxisNumberSourceLinked()]);
        $axis->setAxisNumberProperties('0.0');
        self::assertSame(['0.0', '0'], [$axis->getAxisNumberFormat(), (string) $axis->getAxisNumberSourceLinked()]);
        $legend = new PHPExcel_Chart_Legend();
        self::assertTrue($legend->setPositionXL(PHPExcel_Chart_Legend::xlLegendPositionTop));
        self::assertSame('t', $legend->getPosition());
        self::assertFalse($legend->setPositionXL(5));
        $values = new PHPExcel_Chart_DataSeriesValues('Number', null, null, 2, [1, 2]);
        self::assertLike([[1, 2], 2, false], [$values->getDataValues(), $values->getPointCount(), $values->isMultiLevelSeries()]);
        $series = new PHPExcel_Chart_DataSeries(PHPExcel_Chart_DataSeries::TYPE_LINECHART, 'standard', [0], [], [], [$values]);
        self::assertSame($values, $series->getPlotValuesByIndex(0));
    }

    public function testExcel2003XmlIntoAnotherWorkbook(): void
    {
        file_put_contents($file = $this->temporary('a.xml'), '<?xml version="1.0"?><?mso-application progid="Excel.Sheet"?><Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet">'
            . '<Worksheet ss:Name="One"><Table><Row><Cell><Data ss:Type="Number">5</Data></Cell></Row></Table></Worksheet></Workbook>');
        $excel = new PHPExcel();
        (new PHPExcel_Reader_Excel2003XML())->loadIntoExisting($file, $excel);
        $found = [];
        foreach ($excel->getAllSheets() as $sheet) {
            $found[] = $sheet->getCell('A1')->getValue();
        }
        self::assertLike([5], array_values(array_filter($found)));
    }

    public function testSheetWithoutAWorkbook(): void
    {
        $sheet = new PHPExcel_Worksheet(null, 'Alone');
        $sheet->setCellValue('A1', 'x');
        self::assertSame(['Alone', 'x'], [$sheet->getTitle(), $sheet->getCell('A1')->getValue()]);
        $excel = new PHPExcel();
        self::assertSame($sheet, $excel->addSheet($sheet));
        self::assertSame(['Worksheet', 'Alone'], $excel->getSheetNames());
    }
}
