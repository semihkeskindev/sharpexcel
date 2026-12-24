<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Exception;
use PHPExcel_Worksheet;
use PHPExcel_WorksheetIterator;
use SharpExcel\Tests\TestCase;

final class IteratorTest extends TestCase
{
    /** B2 = 1, C2 = 2, D2 is empty, E2 = 3; B4 = 4 */
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet()->setCellValue('B2', 1)->setCellValue('C2', 2)->setCellValue('E2', 3)->setCellValue('B4', 4);
    }

    /** Positions an iterator visits, in one line. */
    private static function visited(iterable $iterator): string
    {
        $keys = [];
        foreach ($iterator as $key => $unused) {
            $keys[] = $key;
        }

        return implode(' ', $keys);
    }

    public function testRows(): void
    {
        $rows = self::sheet()->getRowIterator();
        self::assertSame('1 2 3 4', self::visited($rows));
        self::assertSame('2 3', self::visited($rows->resetStart(2)->resetEnd(3)));
        $rows->seek(3);
        self::assertLike([3, 3], [$rows->key(), $rows->current()->getRowIndex()]);
        $rows->prev();
        self::assertLike(2, $rows->key());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($rows) {
            $rows->prev();
        }, 'Row is already at the beginning of range (2 - 3)');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($rows) {
            $rows->seek(4);
        }, 'Row 4 is out of range (2 - 3)');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($rows) {
            $rows->resetStart(9);
        }, 'Start row (9) is beyond highest row (4)');
    }

    public function testColumns(): void
    {
        $columns = self::sheet()->getColumnIterator();
        self::assertSame('A B C D E', self::visited($columns));
        self::assertSame('B C D', self::visited($columns->resetStart('B')->resetEnd('D')));
        $columns->seek('C');
        self::assertSame(['C', 'C'], [$columns->key(), $columns->current()->getColumnIndex()]);
        $columns->prev();
        self::assertSame('B', $columns->key());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($columns) {
            $columns->prev();
        }, 'Column is already at the beginning of range');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($columns) {
            $columns->seek('E');
        }, 'is out of range');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($columns) {
            $columns->resetStart('Z');
        }, 'Start column (Z) is beyond highest column (E)');
    }

    public function testCellsOfARow(): void
    {
        $cells = self::sheet()->getRowIterator(2)->current()->getCellIterator();
        self::assertFalse($cells->getIterateOnlyExistingCells());
        self::assertSame('A B C D E', self::visited($cells));
        self::assertSame('B C D', self::visited($cells->resetStart('B')->resetEnd('D')));
        $cells->seek('C');
        self::assertLike(['C', 2], [$cells->key(), $cells->current()->getValue()]);
        $cells->prev();
        self::assertSame('B', $cells->key());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($cells) {
            $cells->prev();
        }, 'Column is already at the beginning of range');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($cells) {
            $cells->seek('E');
        }, 'is out of range');
    }

    public function testCellsOfAColumn(): void
    {
        $cells = self::sheet()->getColumnIterator('B')->current()->getCellIterator();
        self::assertSame('1 2 3 4', self::visited($cells));
        self::assertSame('2 3', self::visited($cells->resetStart(2)->resetEnd(3)));
        $cells->seek(3);
        self::assertLike(3, $cells->key());
        $cells->prev();
        self::assertLike([2, 1], [$cells->key(), $cells->current()->getValue()]);
        self::assertThrows(PHPExcel_Exception::class, static function () use ($cells) {
            $cells->prev();
        }, 'Row is already at the beginning of range (2 - 3)');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($cells) {
            $cells->seek(4);
        }, 'Row 4 is out of range (2 - 3)');
    }

    public function testOnlyExistingCells(): void
    {
        $sheet = self::sheet();
        $row = $sheet->getRowIterator(2)->current()->getCellIterator();
        $row->setIterateOnlyExistingCells(true);
        self::assertTrue($row->getIterateOnlyExistingCells());
        self::assertSame('B C E', self::visited($row));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($row) {
            $row->seek('D');
        }, 'In "IterateOnlyExistingCells" mode and Cell does not exist');
        $row->seek('E');
        $row->prev();
        self::assertSame('C', $row->key());
        $column = $sheet->getColumnIterator('B')->current()->getCellIterator();
        $column->setIterateOnlyExistingCells(true);
        self::assertSame('2 4', self::visited($column));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($column) {
            $column->seek(3);
        }, 'In "IterateOnlyExistingCells" mode and Cell does not exist');
        $column->seek(4);
        $column->prev();
        self::assertLike(2, $column->key());
    }

    public function testSheets(): void
    {
        $workbook = new PHPExcel();
        $workbook->getActiveSheet()->setTitle('One');
        $workbook->createSheet()->setTitle('Two');
        $titles = [];
        foreach (new PHPExcel_WorksheetIterator($workbook) as $i => $sheet) {
            $titles[$i] = $sheet->getTitle();
        }
        self::assertSame(['One', 'Two'], $titles);
    }
}
