<?php

namespace SharpExcel\Tests;

use PHPExcel;
use PHPExcel_Cell_DataValidation;
use PHPExcel_NamedRange;
use PHPExcel_RichText;
use PHPExcel_Style_Conditional;
use PHPExcel_Worksheet;

/**
 * What is done for every row takes the same time in every row. If a call went through the whole list of links, merges
 * or names each time, a few thousand rows would take minutes.
 */
final class SpeedTest extends TestCase
{
    private const ROWS = 6000;

    /** @return array<string, callable(PHPExcel_Worksheet, int): mixed> what is done with the sheet and the row number */
    private static function calls(): array
    {
        return [
            'values' => static function (PHPExcel_Worksheet $s, int $r) {
                return $s->setCellValue("A$r", $r)->getCell("A$r")->getValue() + $s->getHighestRow() + $s->getHighestDataRow('A');
            },
            'formulas read at once' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->setCellValue("A$r", 1)->setCellValue("B$r", $r === 1 ? '=A1' : '=B' . ($r - 1) . "+A$r");
                self::assertEquals($r, $s->getCell("B$r")->getCalculatedValue());
            },
            'styles' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->getStyle("A$r")->getFont()->setBold(true)->setSize(10 + $r / 1000);
                $s->getStyle("A$r:C$r")->applyFromArray(['borders' => ['allborders' => ['style' => 'thin']]]);
            },
            'heights' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->getRowDimension($r)->setRowHeight(20)->setOutlineLevel(1);
            },
            'links' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->getCell("A$r")->getHyperlink()->setUrl("https://example.com/$r")->setTooltip('x');
                self::assertTrue($s->hyperlinkExists("A$r"));
            },
            'comments' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->getComment("A$r")->setAuthor('x')->getText()->createTextRun('note');
            },
            'validations' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->getCell("A$r")->getDataValidation()->setType(PHPExcel_Cell_DataValidation::TYPE_WHOLE)->setFormula1("$r");
                self::assertTrue($s->getCell("A$r")->hasDataValidation());
            },
            'conditional styles' => static function (PHPExcel_Worksheet $s, int $r) {
                $rule = new PHPExcel_Style_Conditional();
                $s->getStyle("A$r")->setConditionalStyles([$rule->setConditionType(PHPExcel_Style_Conditional::CONDITION_CELLIS)->setOperatorType('equal')->addCondition("$r")]);
                self::assertCount(1, $s->getStyle("A$r")->getConditionalStyles());
            },
            'merged cells' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->mergeCells("A$r:B$r")->mergeCells("C$r:D$r")->unmergeCells("C$r:D$r");
                self::assertSame(["A$r:B$r", false], [$s->getCell("B$r")->getMergeRange(), $s->getCell("C$r")->getMergeRange()]);
            },
            'page breaks' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->setBreak("A$r", PHPExcel_Worksheet::BREAK_ROW);
            },
            'protected cells' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->protectCells("A$r", 'x');
            },
            'names' => static function (PHPExcel_Worksheet $s, int $r) {
                $s->getParent()->addNamedRange(new PHPExcel_NamedRange("Name$r", $s, "A$r"));
                self::assertSame("A$r", $s->getCell("Name$r")->getCoordinate());
            },
            'rich text' => static function (PHPExcel_Worksheet $s, int $r) {
                static $texts = [];
                $texts[$r] = new PHPExcel_RichText();
                $s->setCellValue("A$r", $texts[$r]);
                $texts[$r]->createTextRun("later $r");
            },
        ];
    }

    public function testCallsForEveryRow(): void
    {
        foreach (self::calls() as $name => $call) {
            $sheet = (new PHPExcel())->getActiveSheet();
            $start = microtime(true);
            for ($row = 1; $row <= self::ROWS; ++$row) {
                $call($sheet, $row);
            }
            $sheet->getParent()->toString('Excel2007');
            $time = microtime(true) - $start;
            self::assertTrue($time < 8, sprintf('%s: %.1f s', $name, $time));
        }
    }
}
