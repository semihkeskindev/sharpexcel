<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Cell_DataValidation;
use PHPExcel_Cell_Hyperlink;
use PHPExcel_Comment;
use PHPExcel_Exception;
use PHPExcel_NamedRange;
use PHPExcel_Worksheet;
use SharpExcel\Tests\TestCase;

final class WorksheetTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet();
    }

    /** A1 … C3 with the numbers from 1 to 9 */
    private static function numbers(): PHPExcel_Worksheet
    {
        return self::sheet()->fromArray([[1, 2, 3], [4, 5, 6], [7, 8, 9]]);
    }

    /** The values of a range in one line. */
    private static function values(PHPExcel_Worksheet $sheet, string $range): string
    {
        return implode('/', array_map(static function (array $row) {
            return implode(',', $row);
        }, $sheet->rangeToArray($range, '-', false, false)));
    }

    public function testTitles(): void
    {
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet();
        self::assertSame('Worksheet', $sheet->getTitle());
        $sheet->setTitle('Sales');
        self::assertSame('Sales 1', $workbook->createSheet()->setTitle('Sales')->getTitle(), 'a title that is taken gets a number');
        self::assertSame('Sales 2', $workbook->createSheet()->setTitle('Sales')->getTitle());
        self::assertSame(['*', ':', '/', '\\', '?', '[', ']'], PHPExcel_Worksheet::getInvalidCharacters());
        foreach (['a/b', 'a*b', 'a[b]', 'a:b', 'a?', 'a\\b'] as $title) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $title) {
                $sheet->setTitle($title);
            }, 'Invalid character found in sheet title');
        }
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setTitle(str_repeat('x', 32));
        }, 'Maximum 31 characters allowed in sheet title.');
        self::assertSame(str_repeat('ü', 31), $sheet->setTitle(str_repeat('ü', 31))->getTitle());

        $second = $workbook->getSheet(1);
        $second->setCellValue('A1', "='" . str_repeat('ü', 31) . "'!B2*2");
        $sheet->setTitle('My sheet');
        self::assertSame("='My sheet'!B2*2", $second->getCell('A1')->getValue());
        $sheet->setTitle('Other', false);
        self::assertSame("='My sheet'!B2*2", $second->getCell('A1')->getValue());
        self::assertSame(['Other', 'B2'], PHPExcel_Worksheet::extractSheetTitle('Other!B2', true));
        self::assertSame('B2', PHPExcel_Worksheet::extractSheetTitle('Other!B2'));
    }

    public function testVisibilityAndCodeName(): void
    {
        $sheet = self::sheet();
        self::assertSame('visible', $sheet->getSheetState());
        $sheet->getParent()->createSheet();
        self::assertSame('hidden', $sheet->setSheetState(PHPExcel_Worksheet::SHEETSTATE_HIDDEN)->getSheetState());
        self::assertSame('veryHidden', $sheet->setSheetState(PHPExcel_Worksheet::SHEETSTATE_VERYHIDDEN)->getSheetState());
        self::assertSame('visible', $sheet->setSheetState()->getSheetState());
        self::assertSame($sheet->getHashCode(), $sheet->getHashCode());
    }

    public function testCellsOfOtherSheets(): void
    {
        $sheet = self::numbers();
        $workbook = $sheet->getParent();
        $sheet->setTitle('One');
        $two = $workbook->createSheet()->setTitle('Two')->setCellValue('B2', 'x');
        self::assertSame('x', $sheet->getCell('Two!B2')->getValue());
        self::assertTrue($sheet->cellExists('Two!B2'));
        self::assertFalse($sheet->cellExists('Two!Z99'));
        $workbook->addNamedRange(new PHPExcel_NamedRange('Place', $sheet, 'C3'));
        self::assertLike(9, $sheet->getCell('Place')->getValue());
        self::assertTrue($sheet->cellExists('Place'));
        self::assertFalse($sheet->cellExists('Nowhere'));
        self::assertTrue($sheet->cellExistsByColumnAndRow(0, 1));
        self::assertFalse($sheet->cellExistsByColumnAndRow(5, 1));
        self::assertSame('x', $two->getCellByColumnAndRow(1, 2)->getValue());
        foreach ([['A1:B2', 'Cell coordinate can not be a range of cells.'], ['$A$1', 'Cell coordinate must not be absolute.']] as [$address, $message]) {
            foreach (['getCell', 'cellExists'] as $method) {
                self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $method, $address) {
                    $sheet->$method($address);
                }, $message);
            }
        }
    }

    public function testSizeOfASheet(): void
    {
        $sheet = self::sheet();
        self::assertLike(['A', 1], [$sheet->getHighestColumn(), $sheet->getHighestRow()]);
        $sheet->setCellValue('B2', 1)->setCellValue('D5', 2)->setCellValue('A9', 3);
        self::assertLike(['D', 9], [$sheet->getHighestColumn(), $sheet->getHighestRow()]);
        self::assertLike(['D', 9], [$sheet->getHighestDataColumn(), $sheet->getHighestDataRow()]);
        self::assertLike(['B', 'D'], [$sheet->getHighestColumn(2), $sheet->getHighestDataColumn(5)]);
        self::assertLike([5, 9], [$sheet->getHighestRow('D'), $sheet->getHighestDataRow('A')]);
        self::assertLike(['row' => 9, 'column' => 'D'], $sheet->getHighestRowAndColumn());
        self::assertSame('A1:D9', $sheet->calculateWorksheetDimension());
        self::assertSame('A1:D9', $sheet->calculateWorksheetDataDimension());
        self::assertSame(['B2', 'D5', 'A9'], array_values($sheet->getCellCollection()));
        $sheet->garbageCollect();
        self::assertLike(9, $sheet->getHighestRow());
    }

    public function testArraysInAndOut(): void
    {
        $sheet = self::sheet();
        $sheet->fromArray([['a', null, 0], [null, '', 5]], null, 'B2');
        self::assertSame('a,-,-/-,-,5', self::values($sheet, 'B2:D3'), '0 and "" are the same as null here');
        $sheet->fromArray([['a', null, 0], [null, '', 5]], null, 'B2', true);
        self::assertSame('a,-,0/-,,5', self::values($sheet, 'B2:D3'));
        $sheet->fromArray(['one', 'two'], null, 'A5');
        self::assertSame('one,two', self::values($sheet, 'A5:B5'));
        $sheet->fromArray([[1, 'skip'], ['skip', 2]], 'skip', 'A7');
        self::assertSame('1,-/-,2', self::values($sheet, 'A7:B8'));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->fromArray('text');
        }, 'Parameter $source should be an array.');

        $sheet = self::numbers();
        $sheet->setCellValue('D1', '=SUM(A1:C1)')->getStyle('D1')->getNumberFormat()->setFormatCode('0.00');
        self::assertLike([[1, 2, 3, '6.00']], $sheet->rangeToArray('A1:D1'));
        self::assertLike([1 => ['C' => 3, 'D' => 6]], $sheet->rangeToArray('C1:D1', null, true, false, true));
        self::assertLike([[3, '=SUM(A1:C1)']], $sheet->rangeToArray('C1:D1', null, false, false));
        self::assertLike([[1, 2, 3, '6.00'], [4, 5, 6, 'x'], [7, 8, 9, 'x']], $sheet->toArray('x'));
        $sheet->getParent()->addNamedRange(new PHPExcel_NamedRange('Middle', $sheet, 'B2:C2'));
        self::assertLike([[5, 6]], $sheet->namedRangeToArray('Middle'));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->namedRangeToArray('Missing');
        }, 'Named Range Missing does not exist.');
    }

    public function testInsertingAndRemoving(): void
    {
        $sheet = self::numbers()->setCellValue('E1', '=B2+C3');
        $sheet->insertNewRowBefore(2, 2);
        self::assertSame(['1,2,3/-,-,-/-,-,-/4,5,6', '=B4+C5'], [self::values($sheet, 'A1:C4'), $sheet->getCell('E1')->getValue()]);
        $sheet->removeRow(2, 2);
        $sheet->insertNewColumnBefore('B', 1);
        self::assertSame(['1,-,2,3', '=C2+D3'], [self::values($sheet, 'A1:D1'), $sheet->getCell('F1')->getValue()]);
        $sheet->removeColumn('B');
        self::assertSame('1,2,3', self::values($sheet, 'A1:C1'));
        $sheet->insertNewColumnBeforeByIndex(0, 1);
        self::assertSame('-,1,2,3', self::values($sheet, 'A1:D1'));
        $sheet->removeColumnByIndex(0);
        self::assertSame('=B2+C3', $sheet->getCell('E1')->getValue());

        foreach ([
            ['insertNewRowBefore', [0], 'Rows can only be inserted before at least row 1.'],
            ['insertNewColumnBefore', [5], 'Column references should not be numeric.'],
            ['insertNewColumnBeforeByIndex', [-1], 'Columns can only be inserted before at least column A (0).'],
            ['removeRow', [0], 'Rows to be deleted should at least start from row 1.'],
            ['removeColumn', [5], 'Column references should not be numeric.'],
            ['removeColumnByIndex', [-1], 'Columns to be deleted should at least start from column 0'],
        ] as [$method, $arguments, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $method, $arguments) {
                $sheet->$method(...$arguments);
            }, $message);
        }
    }

    public function testWhatMovesWithInsertedRows(): void
    {
        $sheet = self::numbers();
        $sheet->mergeCells('A5:B5');
        $sheet->getComment('C3')->getText()->createTextRun('note');
        $sheet->getCell('B3')->getHyperlink()->setUrl('http://example.com');
        $sheet->getCell('A3')->getDataValidation()->setType('whole')->setFormula1(1);
        $sheet->setBreak('A3', PHPExcel_Worksheet::BREAK_ROW);
        $sheet->getRowDimension(3)->setRowHeight(40);
        $sheet->freezePane('B3');
        $sheet->setAutoFilter('A1:C3');
        $sheet->getPageSetup()->setPrintArea('A1:C3');
        $sheet->insertNewRowBefore(2);
        self::assertSame(['A6:B6'], array_values($sheet->getMergeCells()));
        self::assertSame('note', $sheet->getComment('C4')->getText()->getPlainText());
        self::assertSame('http://example.com', $sheet->getHyperlink('B4')->getUrl());
        self::assertTrue($sheet->dataValidationExists('A4'));
        self::assertLike(['A4' => PHPExcel_Worksheet::BREAK_ROW], $sheet->getBreaks());
        self::assertLike([40, -1], [$sheet->getRowDimension(4)->getRowHeight(), $sheet->getRowDimension(3)->getRowHeight()]);
        self::assertSame(['B4', 'A1:C4', 'A1:C4'], [$sheet->getFreezePane(), $sheet->getAutoFilter()->getRange(), $sheet->getPageSetup()->getPrintArea()]);
    }

    public function testMergingCells(): void
    {
        $sheet = self::sheet();
        $sheet->mergeCells('A1:B2')->mergeCellsByColumnAndRow(3, 1, 4, 2);
        self::assertSame(['A1:B2', 'D1:E2'], array_values($sheet->getMergeCells()));
        $sheet->unmergeCells('A1:B2')->unmergeCellsByColumnAndRow(3, 1, 4, 2);
        self::assertSame([], array_values($sheet->getMergeCells()));
        $sheet->setMergeCells(['C1:C2' => 'C1:C2']);
        self::assertSame(['C1:C2'], array_values($sheet->getMergeCells()));
        foreach ([['mergeCells', 'A1', 'Merge must be set on a range of cells.'], ['unmergeCells', 'A1', 'Merge can only be removed from a range of cells.'], ['unmergeCells', 'F1:G1', 'Cell range F1:G1 not known as merged.']] as [$method, $range, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $method, $range) {
                $sheet->$method($range);
            }, $message);
        }
    }

    public function testProtectedRanges(): void
    {
        $sheet = self::sheet();
        $sheet->protectCells('A1:B2', 'secret')->protectCells('C1', 'ABCD', true)->protectCellsByColumnAndRow(5, 1, 6, 2, 'x');
        self::assertSame(['A1:B2' => 'DAA7', 'C1' => 'ABCD'], array_slice($sheet->getProtectedCells(), 0, 2));
        self::assertArrayHasKey('F1:G2', $sheet->getProtectedCells());
        $sheet->unprotectCells('A1:B2')->unprotectCellsByColumnAndRow(5, 1, 6, 2);
        self::assertSame(['C1' => 'ABCD'], $sheet->getProtectedCells());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->unprotectCells('Z1');
        }, 'Cell range Z1 not known as protected.');
    }

    public function testBreaksAndFrozenPanes(): void
    {
        $sheet = self::sheet();
        $sheet->setBreak('A5', PHPExcel_Worksheet::BREAK_ROW)->setBreakByColumnAndRow(3, 1, PHPExcel_Worksheet::BREAK_COLUMN);
        self::assertLike(['A5' => PHPExcel_Worksheet::BREAK_ROW, 'D1' => PHPExcel_Worksheet::BREAK_COLUMN], $sheet->getBreaks());
        $sheet->setBreak('A5', PHPExcel_Worksheet::BREAK_NONE);
        self::assertLike(['D1' => PHPExcel_Worksheet::BREAK_COLUMN], $sheet->getBreaks());
        // Two breaks that have the row or the column of their cells in common
        $sheet->setBreak('A10', PHPExcel_Worksheet::BREAK_ROW)->setBreak('E10', PHPExcel_Worksheet::BREAK_COLUMN)->setBreak('D20', PHPExcel_Worksheet::BREAK_ROW);
        self::assertLike(['D1' => PHPExcel_Worksheet::BREAK_COLUMN, 'A10' => PHPExcel_Worksheet::BREAK_ROW, 'E10' => PHPExcel_Worksheet::BREAK_COLUMN, 'D20' => PHPExcel_Worksheet::BREAK_ROW], $sheet->getBreaks());
        $sheet->setBreak('E10', PHPExcel_Worksheet::BREAK_ROW)->setBreak('D20', PHPExcel_Worksheet::BREAK_NONE);
        self::assertLike(['D1' => PHPExcel_Worksheet::BREAK_COLUMN, 'A10' => PHPExcel_Worksheet::BREAK_ROW, 'E10' => PHPExcel_Worksheet::BREAK_ROW], $sheet->getBreaks());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setBreak('');
        }, 'No cell coordinate specified.');

        self::assertSame('', $sheet->getFreezePane());
        self::assertSame('C2', $sheet->freezePane('C2')->getFreezePane());
        self::assertSame('B4', $sheet->freezePaneByColumnAndRow(1, 4)->getFreezePane());
        self::assertSame('', $sheet->unfreezePane()->getFreezePane());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->freezePane('A1:B2');
        }, 'Freeze pane can not be set on a range of cells.');
    }

    public function testViewOptions(): void
    {
        $sheet = self::sheet();
        self::assertSame([true, false, true, true, true, false], [
            $sheet->getShowGridlines(), $sheet->getPrintGridlines(), $sheet->getShowRowColHeaders(), $sheet->getShowSummaryBelow(), $sheet->getShowSummaryRight(), $sheet->getRightToLeft(),
        ]);
        $sheet->setShowGridlines(false)->setPrintGridlines(true)->setShowRowColHeaders(false)->setShowSummaryBelow(false)->setShowSummaryRight(false)->setRightToLeft(true);
        self::assertSame([false, true, false, false, false, true], [
            $sheet->getShowGridlines(), $sheet->getPrintGridlines(), $sheet->getShowRowColHeaders(), $sheet->getShowSummaryBelow(), $sheet->getShowSummaryRight(), $sheet->getRightToLeft(),
        ]);
        self::assertFalse($sheet->isTabColorSet());
        $sheet->getTabColor()->setRGB('FF8800');
        self::assertTrue($sheet->isTabColorSet());
        self::assertSame('FFFF8800', $sheet->getTabColor()->getARGB());
        self::assertFalse($sheet->resetTabColor()->isTabColorSet());

        self::assertSame(['A1', 'A1'], [$sheet->getActiveCell(), $sheet->getSelectedCells()]);
        $sheet->setSelectedCells('B2:C5');
        self::assertSame(['B2', 'B2:C5', 'B2:C5'], [$sheet->getActiveCell(), $sheet->getSelectedCells(), $sheet->getSelectedCell()]);
        self::assertSame('D7', $sheet->setSelectedCell('D7')->getActiveCell());
        self::assertSame('F2', $sheet->setSelectedCellByColumnAndRow(5, 2)->getActiveCell());

        $view = $sheet->getSheetView();
        self::assertLike([100, 100, 'normal'], [$view->getZoomScale(), $view->getZoomScaleNormal(), $view->getView()]);
        $view->setZoomScale(75)->setZoomScaleNormal(80)->setView('pageLayout');
        self::assertLike([75, 80, 'pageLayout'], [$sheet->getSheetView()->getZoomScale(), $view->getZoomScaleNormal(), $view->getView()]);
        foreach ([['setZoomScale', 0], ['setZoomScaleNormal', 0], ['setView', 'upside down']] as [$method, $value]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($view, $method, $value) {
                $view->$method($value);
            });
        }
        $sheet->setSheetView($other = clone $view);
        self::assertSame($other, $sheet->getSheetView());
    }

    public function testRowsAndColumns(): void
    {
        $sheet = self::numbers();
        self::assertNull($sheet->getRowDimension(50, false));
        self::assertNull($sheet->getColumnDimension('Z', false));
        $row = $sheet->getRowDimension(2)->setRowHeight(33)->setZeroHeight(true)->setVisible(false)->setOutlineLevel(3)->setCollapsed(true);
        self::assertLike([2, 33, true, false, 3, true], [$row->getRowIndex(), $row->getRowHeight(), $row->getZeroHeight(), $row->getVisible(), $row->getOutlineLevel(), $row->getCollapsed()]);
        $column = $sheet->getColumnDimension('B')->setWidth(22)->setAutoSize(false)->setVisible(false)->setOutlineLevel(2)->setCollapsed(true);
        self::assertLike(['B', 22, false, false, 2, true], [
            $column->getColumnIndex(), $column->getWidth(), $column->getAutoSize(), $column->getVisible(), $column->getOutlineLevel(), $column->getCollapsed(),
        ]);
        self::assertLike(22, $sheet->getColumnDimensionByColumn(1)->getWidth());
        self::assertSame(['B'], array_keys($sheet->getColumnDimensions()));
        self::assertArrayHasKey(2, $sheet->getRowDimensions());
        foreach ([$row, $column] as $dimension) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($dimension) {
                $dimension->setOutlineLevel(8);
            }, 'Outline level must range between 0 and 7.');
        }

        self::assertLike([-1, -1], [$sheet->getDefaultRowDimension()->getRowHeight(), $sheet->getDefaultColumnDimension()->getWidth()]);
        $sheet->getDefaultRowDimension()->setRowHeight(20);
        $sheet->getDefaultColumnDimension()->setWidth(15);
        self::assertLike([20, 15], [$sheet->getDefaultRowDimension()->getRowHeight(), $sheet->getDefaultColumnDimension()->getWidth()]);
        self::assertSame($sheet, $sheet->refreshColumnDimensions()->refreshRowDimensions());

        $sheet->setCellValue('A1', 'a rather long text that needs a wide column')->getColumnDimension('A')->setAutoSize(true);
        $sheet->calculateColumnWidths();
        self::assertGreaterThan(25, $sheet->getColumnDimension('A')->getWidth());
        self::assertTrue($sheet->getColumnDimension('A')->getAutoSize());
    }

    public function testCommentsHyperlinksAndValidations(): void
    {
        $sheet = self::sheet();
        $sheet->getCommentByColumnAndRow(1, 2)->getText()->createTextRun('first');
        self::assertSame('first', $sheet->getComment('B2')->getText()->getPlainText());
        $comment = new PHPExcel_Comment();
        $comment->getText()->createTextRun('second');
        $sheet->setComments(['D4' => $comment]);
        self::assertSame(['D4' => $comment], $sheet->getComments());
        foreach ([['A1:B2', 'Cell coordinate string can not be a range of cells.'], ['$A$1', 'Cell coordinate string must not be absolute.'], ['', 'Cell coordinate can not be zero-length string.']] as [$address, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $address) {
                $sheet->getComment($address);
            }, $message);
        }

        self::assertFalse($sheet->hyperlinkExists('A1'));
        $sheet->setHyperlink('A1', new PHPExcel_Cell_Hyperlink('http://a.example', 'tip'));
        self::assertTrue($sheet->hyperlinkExists('A1'));
        self::assertSame(['A1'], array_keys($sheet->getHyperlinkCollection()));
        self::assertSame('tip', $sheet->getHyperlinkCollection()['A1']->getTooltip());
        $sheet->setHyperlink('A1', null);
        self::assertFalse($sheet->hyperlinkExists('A1'));

        self::assertFalse($sheet->dataValidationExists('A1'));
        $sheet->setDataValidation('A1', $validation = (new PHPExcel_Cell_DataValidation())->setType('list')->setFormula1('"a,b"'));
        self::assertTrue($sheet->dataValidationExists('A1'));
        self::assertSame(['A1' => $validation], $sheet->getDataValidationCollection());
        $sheet->setDataValidation('A1', null);
        self::assertFalse($sheet->dataValidationExists('A1'));
    }

    public function testCopyOfASheet(): void
    {
        $sheet = self::numbers();
        $sheet->getStyle('A1')->getFont()->setBold(true);
        $sheet->getComment('B2')->getText()->createTextRun('note');
        $copy = $sheet->copy();
        $copy->setTitle('Copy')->setCellValue('A1', 100);
        self::assertLike(1, $sheet->getCell('A1')->getValue());
        $sheet->getParent()->addSheet($copy);
        self::assertTrue($copy->getStyle('A1')->getFont()->getBold());
        self::assertSame('note', $copy->getComment('B2')->getText()->getPlainText());
        self::assertSame($sheet->getParent(), $copy->getParent());
    }

    public function testDisconnecting(): void
    {
        $sheet = self::numbers();
        $workbook = $sheet->getParent();
        $workbook->disconnectWorksheets();
        self::assertLike(0, $workbook->getSheetCount());
        self::assertNull($sheet->getParent());
    }
}
