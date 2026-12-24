<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Exception;
use PHPExcel_Worksheet;
use PHPExcel_Worksheet_HeaderFooter;
use PHPExcel_Worksheet_HeaderFooterDrawing;
use PHPExcel_Worksheet_PageMargins;
use PHPExcel_Worksheet_PageSetup;
use PHPExcel_Worksheet_Protection;
use SharpExcel\Tests\TestCase;

/** What belongs to the page of a sheet: paper, margins, headers and protection. */
final class PageTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet();
    }

    public function testPaperAndScale(): void
    {
        $sheet = self::sheet();
        $page = $sheet->getPageSetup();
        self::assertLike([1, 'default', 100, false, 1, 1, false, false, null], [
            $page->getPaperSize(), $page->getOrientation(), $page->getScale(), $page->getFitToPage(), $page->getFitToWidth(), $page->getFitToHeight(),
            $page->getHorizontalCentered(), $page->getVerticalCentered(), $page->getFirstPageNumber(),
        ]);
        $page->setPaperSize(PHPExcel_Worksheet_PageSetup::PAPERSIZE_A4)->setOrientation(PHPExcel_Worksheet_PageSetup::ORIENTATION_LANDSCAPE)
            ->setHorizontalCentered(true)->setVerticalCentered(true)->setFirstPageNumber(3);
        self::assertLike([9, 'landscape', true, true, 3], [
            $page->getPaperSize(), $page->getOrientation(), $page->getHorizontalCentered(), $page->getVerticalCentered(), $page->getFirstPageNumber(),
        ]);
        self::assertNull($page->resetFirstPageNumber()->getFirstPageNumber());
        $page->setFitToWidth(2);
        self::assertLike([true, 2], [$page->getFitToPage(), $page->getFitToWidth()], 'choosing a number of pages turns it on');
        $page->setScale(80);
        self::assertLike([false, 80], [$page->getFitToPage(), $page->getScale()], 'choosing a scale turns it off');
        $page->setFitToHeight(0)->setFitToPage(true);
        self::assertLike([true, 0], [$page->getFitToPage(), $page->getFitToHeight()]);
        self::assertThrows(PHPExcel_Exception::class, static function () use ($page) {
            $page->setScale(-1);
        }, 'Scale must not be negative');
        $sheet->setPageSetup($other = new PHPExcel_Worksheet_PageSetup());
        self::assertSame($other, $sheet->getPageSetup());
    }

    public function testRepeatedRowsAndColumns(): void
    {
        $page = self::sheet()->getPageSetup();
        self::assertSame([false, false], [$page->isColumnsToRepeatAtLeftSet(), $page->isRowsToRepeatAtTopSet()]);
        self::assertLike([['', ''], [0, 0]], [$page->getColumnsToRepeatAtLeft(), $page->getRowsToRepeatAtTop()]);
        $page->setColumnsToRepeatAtLeft(['A', 'C'])->setRowsToRepeatAtTop([1, 2]);
        self::assertSame([true, true], [$page->isColumnsToRepeatAtLeftSet(), $page->isRowsToRepeatAtTopSet()]);
        self::assertLike([['A', 'C'], [1, 2]], [$page->getColumnsToRepeatAtLeft(), $page->getRowsToRepeatAtTop()]);
        $page->setColumnsToRepeatAtLeftByStartAndEnd('B', 'D')->setRowsToRepeatAtTopByStartAndEnd(3, 4);
        self::assertLike([['B', 'D'], [3, 4]], [$page->getColumnsToRepeatAtLeft(), $page->getRowsToRepeatAtTop()]);
    }

    public function testPrintAreas(): void
    {
        $page = self::sheet()->getPageSetup();
        self::assertFalse($page->isPrintAreaSet());
        self::assertSame('A1:C5', $page->setPrintArea('A1:C5')->getPrintArea());
        $page->addPrintArea('E1:F2');
        self::assertSame('E1:F2,A1:C5', $page->getPrintArea(), 'a new area comes first');
        self::assertSame(['E1:F2', 'A1:C5'], [$page->getPrintArea(1), $page->getPrintArea(2)]);
        self::assertSame([true, true, false], [$page->isPrintAreaSet(), $page->isPrintAreaSet(2), $page->isPrintAreaSet(3)]);
        $page->setPrintArea('A1:B2', 1);
        self::assertSame('A1:B2,A1:C5', $page->getPrintArea());
        $page->setPrintArea('G1:G2', -1)->addPrintArea('H1:H2', 0)->addPrintArea('I1:I2', 1);
        self::assertSame('A1:B2,I1:I2,G1:G2,H1:H2', $page->getPrintArea());
        self::assertSame('A1:B2,G1:G2,H1:H2', $page->clearPrintArea(2)->getPrintArea());
        $page->setPrintAreaByColumnAndRow(0, 1, 2, 3)->addPrintAreaByColumnAndRow(4, 1, 5, 9);
        self::assertSame('E1:F9,A1:C3', $page->getPrintArea());
        $page->clearPrintArea();
        self::assertFalse($page->isPrintAreaSet());
        foreach ([['Two!A1:B2', 'Cell coordinate must not specify a worksheet.'], ['A1', 'Cell coordinate must be a range of cells.'], ['$A$1:$B$2', 'Cell coordinate must not be absolute.']] as [$range, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($page, $range) {
                $page->setPrintArea($range);
            }, $message);
        }
        self::assertThrows(PHPExcel_Exception::class, static function () use ($page) {
            $page->setPrintArea('A1:B2')->getPrintArea(5);
        }, 'Requested Print Area does not exist');
        foreach ([[9, 'O', 'Invalid index for setting print range.'], [9, 'I', 'Invalid index for setting print range.'], [0, 'X', 'Invalid method for setting print range.']] as [$index, $method, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($page, $index, $method) {
                $page->setPrintArea('A1:B2', $index, $method);
            }, $message);
        }
    }

    public function testMargins(): void
    {
        $sheet = self::sheet();
        $margins = $sheet->getPageMargins();
        self::assertLike([0.7, 0.7, 0.75, 0.75, 0.3, 0.3], [
            $margins->getLeft(), $margins->getRight(), $margins->getTop(), $margins->getBottom(), $margins->getHeader(), $margins->getFooter(),
        ]);
        $margins->setLeft(1)->setRight(2)->setTop(3)->setBottom(4)->setHeader(0.5)->setFooter(0.6);
        $margins = $sheet->getPageMargins();
        self::assertLike([1, 2, 3, 4, 0.5, 0.6], [
            $margins->getLeft(), $margins->getRight(), $margins->getTop(), $margins->getBottom(), $margins->getHeader(), $margins->getFooter(),
        ]);
        $sheet->setPageMargins($other = new PHPExcel_Worksheet_PageMargins());
        self::assertSame($other, $sheet->getPageMargins());
    }

    public function testHeadersAndFooters(): void
    {
        $sheet = self::sheet();
        $header = $sheet->getHeaderFooter();
        self::assertSame(['', '', '', '', '', '', false, false, true, true], [
            $header->getOddHeader(), $header->getOddFooter(), $header->getEvenHeader(), $header->getEvenFooter(), $header->getFirstHeader(), $header->getFirstFooter(),
            $header->getDifferentOddEven(), $header->getDifferentFirst(), $header->getScaleWithDocument(), $header->getAlignWithMargins(),
        ]);
        $header->setOddHeader('&Lodd')->setOddFooter('&Rpage &P')->setEvenHeader('&Leven')->setEvenFooter('&C&D')->setFirstHeader('&Cfirst')->setFirstFooter('&L&F')
            ->setDifferentOddEven(true)->setDifferentFirst(true)->setScaleWithDocument(false)->setAlignWithMargins(false);
        $header = $sheet->getHeaderFooter();
        self::assertSame(['&Lodd', '&Rpage &P', '&Leven', '&C&D', '&Cfirst', '&L&F', true, true, false, false], [
            $header->getOddHeader(), $header->getOddFooter(), $header->getEvenHeader(), $header->getEvenFooter(), $header->getFirstHeader(), $header->getFirstFooter(),
            $header->getDifferentOddEven(), $header->getDifferentFirst(), $header->getScaleWithDocument(), $header->getAlignWithMargins(),
        ]);

        $picture = new PHPExcel_Worksheet_HeaderFooterDrawing();
        $header->addImage($picture, PHPExcel_Worksheet_HeaderFooter::IMAGE_FOOTER_LEFT);
        self::assertSame([PHPExcel_Worksheet_HeaderFooter::IMAGE_FOOTER_LEFT => $picture], $header->getImages());
        self::assertSame([], $header->removeImage(PHPExcel_Worksheet_HeaderFooter::IMAGE_FOOTER_LEFT)->getImages());
        self::assertSame(['LH' => $picture], $header->setImages(['LH' => $picture])->getImages());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($header) {
            $header->setImages('picture');
        }, 'Invalid parameter!');
        $sheet->setHeaderFooter($other = new PHPExcel_Worksheet_HeaderFooter());
        self::assertSame($other, $sheet->getHeaderFooter());
    }

    public function testSheetProtection(): void
    {
        $sheet = self::sheet();
        $protection = $sheet->getProtection();
        self::assertFalse($protection->isProtectionEnabled());
        $options = ['Sheet', 'Objects', 'Scenarios', 'FormatCells', 'FormatColumns', 'FormatRows', 'InsertColumns', 'InsertRows', 'InsertHyperlinks', 'DeleteColumns',
            'DeleteRows', 'SelectLockedCells', 'Sort', 'AutoFilter', 'PivotTables', 'SelectUnlockedCells'];
        foreach ($options as $option) {
            self::assertFalse($protection->{"get$option"}(), $option);
            self::assertTrue($protection->{"set$option"}(true)->{"get$option"}(), $option);
            self::assertTrue($protection->isProtectionEnabled());
            $protection->{"set$option"}(false);
        }
        self::assertSame('', $protection->getPassword());
        self::assertSame('DAA7', $protection->setPassword('secret')->getPassword());
        self::assertSame('ABCD', $protection->setPassword('ABCD', true)->getPassword());
        $sheet->setProtection($other = new PHPExcel_Worksheet_Protection());
        self::assertSame($other, $sheet->getProtection());
    }
}
