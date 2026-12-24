<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Exception;
use PHPExcel_HashTable;
use PHPExcel_Style;
use PHPExcel_Style_Alignment;
use PHPExcel_Style_Border;
use PHPExcel_Style_Borders;
use PHPExcel_Style_Color;
use PHPExcel_Style_Conditional;
use PHPExcel_Style_Fill;
use PHPExcel_Style_Font;
use PHPExcel_Style_NumberFormat;
use PHPExcel_Style_Protection;
use SharpExcel\Tests\TestCase;

final class StyleTest extends TestCase
{
    /** The style of a cell, and one that belongs to no cell; they have the same methods. */
    private static function styles(): array
    {
        return ['cells' => (new PHPExcel())->getActiveSheet()->getStyle('B2'), 'detached' => new PHPExcel_Style()];
    }

    public function testFillsWithoutAColor(): void
    {
        foreach (['solid', 'darkGrid', 'linear'] as $type) {
            $sheet = (new PHPExcel())->getActiveSheet();
            $fill = $sheet->getStyle('A1')->getFill()->setFillType($type);
            self::assertSame(['FFFFFFFF', 'FF000000'], [$fill->getStartColor()->getARGB(), $fill->getEndColor()->getARGB()], $type);
            $sheet->getStyle('A2')->applyFromArray(['fill' => ['type' => $type, 'startcolor' => ['rgb' => '00FF00']]]);
            self::assertSame(['FF00FF00', 'FF000000'], [$sheet->getStyle('A2')->getFill()->getStartColor()->getARGB(), $sheet->getStyle('A2')->getFill()->getEndColor()->getARGB()], $type);
        }
    }

    public function testFont(): void
    {
        foreach (self::styles() as $kind => $style) {
            $font = $style->getFont();
            self::assertLike(['Calibri', 11, false, false, 'none', false, false, false, 'FF000000'], [
                $font->getName(), $font->getSize(), $font->getBold(), $font->getItalic(), $font->getUnderline(), $font->getStrikethrough(),
                $font->getSuperScript(), $font->getSubScript(), $font->getColor()->getARGB(),
            ], $kind);
            $font->setName('Arial')->setSize(14)->setBold(true)->setItalic(true)->setUnderline(true)->setStrikethrough(true)->setSuperScript(true)
                ->setColor(new PHPExcel_Style_Color(PHPExcel_Style_Color::COLOR_BLUE));
            $font = $style->getFont();
            self::assertLike(['Arial', 14, true, true, 'single', true, true, false, 'FF0000FF', '0000FF'], [
                $font->getName(), $font->getSize(), $font->getBold(), $font->getItalic(), $font->getUnderline(), $font->getStrikethrough(),
                $font->getSuperScript(), $font->getSubScript(), $font->getColor()->getARGB(), $font->getColor()->getRGB(),
            ], $kind);
            $font->setSubScript(true)->setUnderline(PHPExcel_Style_Font::UNDERLINE_DOUBLEACCOUNTING)->getColor()->setRGB('123456');
            self::assertSame([false, true, 'doubleAccounting', 'FF123456'], [$font->getSuperScript(), $font->getSubScript(), $font->getUnderline(), $font->getColor()->getARGB()], $kind);
            $font->setName('')->setSize('')->setUnderline(false)->getColor()->setARGB('');
            self::assertLike(['Calibri', 10, 'none', 'FF000000'], [$font->getName(), $font->getSize(), $font->getUnderline(), $font->getColor()->getARGB()], $kind);
            $font->applyFromArray(['name' => 'Verdana', 'size' => 8, 'bold' => false, 'color' => ['rgb' => 'ABCDEF'], 'strike' => false, 'underline' => 'double', 'superScript' => true]);
            self::assertLike(['Verdana', 8, false, 'FFABCDEF', 'double', true], [
                $font->getName(), $font->getSize(), $font->getBold(), $font->getColor()->getARGB(), $font->getUnderline(), $font->getSuperScript(),
            ], $kind);
        }
    }

    public function testFill(): void
    {
        foreach (self::styles() as $kind => $style) {
            $fill = $style->getFill();
            self::assertLike(['none', 0], [$fill->getFillType(), $fill->getRotation()], $kind);
            $fill->setFillType(PHPExcel_Style_Fill::FILL_GRADIENT_LINEAR)->setRotation(45)
                ->setStartColor(new PHPExcel_Style_Color('FF112233'))->setEndColor(new PHPExcel_Style_Color('FF445566'));
            self::assertLike(['linear', 45, 'FF112233', 'FF445566'], [
                $style->getFill()->getFillType(), $style->getFill()->getRotation(), $style->getFill()->getStartColor()->getARGB(), $style->getFill()->getEndColor()->getARGB(),
            ], $kind);
            $fill->applyFromArray(['type' => PHPExcel_Style_Fill::FILL_SOLID, 'color' => ['argb' => 'FFAABBCC']]);
            self::assertSame(['solid', 'FFAABBCC'], [$fill->getFillType(), $fill->getStartColor()->getARGB()], $kind);
            $fill->applyFromArray(['type' => PHPExcel_Style_Fill::FILL_PATTERN_LIGHTGRID, 'startcolor' => ['rgb' => '010203'], 'endcolor' => ['rgb' => '040506'], 'rotation' => 0]);
            self::assertSame(['lightGrid', 'FF010203', 'FF040506'], [$fill->getFillType(), $fill->getStartColor()->getARGB(), $fill->getEndColor()->getARGB()], $kind);
        }
    }

    public function testBordersOfARange(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet();
        $lines = static function (string $address) use ($sheet): string {
            $borders = $sheet->getStyle($address)->getBorders();

            return implode(' ', [$borders->getLeft()->getBorderStyle(), $borders->getRight()->getBorderStyle(), $borders->getTop()->getBorderStyle(), $borders->getBottom()->getBorderStyle()]);
        };
        $sheet->getStyle('B2:D4')->applyFromArray(['borders' => ['outline' => ['style' => 'thick'], 'inside' => ['style' => 'dotted']]]);
        self::assertSame(['thick dotted thick dotted', 'dotted dotted dotted dotted', 'dotted thick dotted thick'], [$lines('B2'), $lines('C3'), $lines('D4')]);
        $sheet->getStyle('B6:D8')->applyFromArray(['borders' => ['horizontal' => ['style' => 'thin'], 'vertical' => ['style' => 'double']]]);
        self::assertSame(['none double none thin', 'double double thin thin', 'double none thin none'], [$lines('B6'), $lines('C7'), $lines('D8')]);
        $sheet->getStyle('F2:G3')->applyFromArray(['borders' => ['allborders' => ['style' => PHPExcel_Style_Border::BORDER_DASHDOT]]]);
        self::assertSame(['dashDot dashDot dashDot dashDot', 'dashDot dashDot dashDot dashDot'], [$lines('F2'), $lines('G3')]);
        $sheet->getStyle('F6:G7')->applyFromArray(['borders' => ['outline' => ['style' => PHPExcel_Style_Border::BORDER_MEDIUM]]]);
        self::assertSame(['medium none medium none', 'none medium none medium'], [$lines('F6'), $lines('G7')]);
        $sheet->getStyle('I2')->applyFromArray(['borders' => ['left' => ['style' => 'hair', 'color' => ['rgb' => 'FF0000']], 'top' => ['style' => 'slantDashDot']]]);
        self::assertSame('hair none slantDashDot none', $lines('I2'));
        self::assertSame('FFFF0000', $sheet->getStyle('I2')->getBorders()->getLeft()->getColor()->getARGB());
    }

    public function testBorderObjects(): void
    {
        // PHPExcel gives the borders of a cell to the wrong edges here; see DifferencesTest.
        foreach (['detached' => new PHPExcel_Style()] as $kind => $style) {
            $borders = $style->getBorders();
            foreach (['Left', 'Right', 'Top', 'Bottom', 'Diagonal'] as $side) {
                $border = $borders->{"get$side"}();
                self::assertSame('none', $border->getBorderStyle(), "$kind $side");
                $border->setBorderStyle(PHPExcel_Style_Border::BORDER_THIN)->setColor(new PHPExcel_Style_Color('FF00FF00'));
                self::assertSame(['thin', 'FF00FF00'], [$borders->{"get$side"}()->getBorderStyle(), $borders->{"get$side"}()->getColor()->getARGB()], "$kind $side");
            }
            $borders->getLeft()->setBorderStyle(true);
            $borders->getRight()->setBorderStyle(false);
            $borders->getTop()->setBorderStyle('');
            self::assertSame(['medium', 'none', 'none'], [$borders->getLeft()->getBorderStyle(), $borders->getRight()->getBorderStyle(), $borders->getTop()->getBorderStyle()], $kind);
            self::assertLike(PHPExcel_Style_Borders::DIAGONAL_NONE, $borders->getDiagonalDirection(), $kind);
            $borders->setDiagonalDirection(PHPExcel_Style_Borders::DIAGONAL_BOTH);
            self::assertLike(PHPExcel_Style_Borders::DIAGONAL_BOTH, $borders->getDiagonalDirection(), $kind);
            $borders->applyFromArray(['diagonal' => ['style' => 'dashed'], 'diagonaldirection' => PHPExcel_Style_Borders::DIAGONAL_UP]);
            self::assertLike(['dashed', 1], [$borders->getDiagonal()->getBorderStyle(), $borders->getDiagonalDirection()], $kind);
            $borders->applyFromArray(['allborders' => ['style' => 'thin']]);
            self::assertSame('thin', $borders->getRight()->getBorderStyle(), $kind);
        }
    }

    public function testAlignment(): void
    {
        foreach (self::styles() as $kind => $style) {
            $alignment = $style->getAlignment();
            self::assertLike(['general', 'bottom', 0, false, false, 0, 0], [
                $alignment->getHorizontal(), $alignment->getVertical(), $alignment->getTextRotation(), $alignment->getWrapText(), $alignment->getShrinkToFit(),
                $alignment->getIndent(), $alignment->getReadorder(),
            ], $kind);
            $alignment->setHorizontal(PHPExcel_Style_Alignment::HORIZONTAL_RIGHT)->setVertical(PHPExcel_Style_Alignment::VERTICAL_TOP)->setTextRotation(-45)
                ->setWrapText(true)->setShrinkToFit(true)->setIndent(2)->setReadorder(PHPExcel_Style_Alignment::READORDER_RTL);
            self::assertLike(['right', 'top', -45, true, true, 2, 2], [
                $alignment->getHorizontal(), $alignment->getVertical(), $alignment->getTextRotation(), $alignment->getWrapText(), $alignment->getShrinkToFit(),
                $alignment->getIndent(), $alignment->getReadorder(),
            ], $kind);
            $alignment->setTextRotation(255)->setReadorder(9);
            self::assertLike([-165, 0], [$alignment->getTextRotation(), $alignment->getReadorder()], $kind);
            self::assertThrows(PHPExcel_Exception::class, static function () use ($alignment) {
                $alignment->setTextRotation(120);
            }, 'Text rotation should be a value between -90 and 90.');
            $alignment->setHorizontal('')->setVertical('');
            $alignment->applyFromArray(['horizontal' => 'center', 'vertical' => 'center', 'rotation' => 30, 'wrap' => false, 'shrinkToFit' => false, 'readorder' => 1]);
            self::assertLike(['center', 'center', 30, false, false, 1], [
                $alignment->getHorizontal(), $alignment->getVertical(), $alignment->getTextRotation(), $alignment->getWrapText(), $alignment->getShrinkToFit(), $alignment->getReadorder(),
            ], $kind);
        }
    }

    public function testNumberFormatAndProtection(): void
    {
        foreach (self::styles() as $kind => $style) {
            $format = $style->getNumberFormat();
            self::assertLike(['General', 0], [$format->getFormatCode(), $format->getBuiltInFormatCode()], $kind);
            $format->setFormatCode(PHPExcel_Style_NumberFormat::FORMAT_PERCENTAGE_00);
            self::assertLike(['0.00%', 10], [$format->getFormatCode(), $format->getBuiltInFormatCode()], $kind);
            $format->setBuiltInFormatCode(4);
            self::assertSame('#,##0.00', $style->getNumberFormat()->getFormatCode(), $kind);
            $format->applyFromArray(['code' => '0.000']);
            self::assertSame(['0.000', false], [$format->getFormatCode(), $format->getBuiltInFormatCode()], $kind);
            $format->setFormatCode('');
            self::assertSame('General', $format->getFormatCode(), $kind);

            $protection = $style->getProtection();
            $protection->setLocked(PHPExcel_Style_Protection::PROTECTION_UNPROTECTED)->setHidden(PHPExcel_Style_Protection::PROTECTION_PROTECTED);
            self::assertSame(['unprotected', 'protected'], [$style->getProtection()->getLocked(), $style->getProtection()->getHidden()], $kind);
            $protection->applyFromArray(['locked' => 'protected', 'hidden' => 'unprotected']);
            self::assertSame(['protected', 'unprotected'], [$protection->getLocked(), $protection->getHidden()], $kind);
            self::assertFalse($style->getQuotePrefix(), $kind);
            $style->setQuotePrefix(true);
            self::assertTrue($style->getQuotePrefix(), $kind);
        }
        self::assertSame('d-mmm-yy', PHPExcel_Style_NumberFormat::builtInFormatCode(15));
        self::assertSame('', PHPExcel_Style_NumberFormat::builtInFormatCode(5000));
        self::assertLike(49, PHPExcel_Style_NumberFormat::builtInFormatCodeIndex('@'));
        self::assertFalse(PHPExcel_Style_NumberFormat::builtInFormatCodeIndex('nothing'));
    }

    public function testFormattingNumbersDirectly(): void
    {
        foreach ([
            ['1234.5', '#,##0.00', '1,234.50'], ['0.25', '0%', '25%'], ['0.256', '0.00%', '25.60%'], ['-5', '0.00;(0.00)', '(5.00)'], ['5', '000', '005'],
            ['46015.5', 'yyyy-mm-dd hh:mm', '2025-12-24 12:00'], ['1234567', '#,##0', '1,234,567'], ['text', '0.00', 'text'], ['12', 'General', '12'], ['12', '@', '12'],
            ['0.75', '# ?/?', '3/4'], ['1234', '0.0,', '1.2'],
        ] as [$value, $format, $text]) {
            self::assertSame($text, trim((string) PHPExcel_Style_NumberFormat::toFormattedString($value, $format)), "$value $format");
        }
    }

    public function testApplyingArraysToStyles(): void
    {
        foreach (self::styles() as $kind => $style) {
            $style->applyFromArray([
                'font' => ['bold' => true, 'size' => 20], 'fill' => ['type' => 'solid', 'startcolor' => ['rgb' => '00FF00']], 'numberformat' => ['code' => '0.0'],
                'alignment' => ['horizontal' => 'left', 'indent' => 1], 'borders' => ['bottom' => ['style' => 'thin']], 'protection' => ['locked' => 'unprotected'],
            ]);
            self::assertLike([true, 20, 'solid', 'FF00FF00', '0.0', 'left', 'thin', 'unprotected'], [
                $style->getFont()->getBold(), $style->getFont()->getSize(), $style->getFill()->getFillType(), $style->getFill()->getStartColor()->getARGB(),
                $style->getNumberFormat()->getFormatCode(), $style->getAlignment()->getHorizontal(), $style->getBorders()->getBottom()->getBorderStyle(), $style->getProtection()->getLocked(),
            ], $kind);
            foreach ([$style, $style->getFont(), $style->getFill(), $style->getBorders(), $style->getAlignment(), $style->getNumberFormat(), $style->getProtection(), $style->getFont()->getColor(), $style->getBorders()->getTop()] as $object) {
                self::assertThrows(PHPExcel_Exception::class, static function () use ($object) {
                    $object->applyFromArray('bold');
                }, 'Invalid style array passed.');
                self::assertSame($object->getHashCode(), $object->getHashCode(), get_class($object));
                self::assertSame($kind === 'cells', $object->getIsSupervisor(), get_class($object));
            }
        }
    }

    public function testCopiesOfStyles(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet();
        $sheet->getStyle('A1')->getFont()->setBold(true)->setSize(15);
        $sheet->getStyle('B1')->applyFromArray(['font' => ['bold' => true, 'size' => 15]]);
        self::assertLike([true, 15], [$sheet->getStyle('B1')->getFont()->getBold(), $sheet->getStyle('B1')->getFont()->getSize()]);
        $style = $sheet->getStyle('B1')->getSharedComponent();
        self::assertTrue($style->getFont()->getBold());
        $sheet->duplicateStyle($style, 'C1:D2');
        self::assertTrue($sheet->getStyle('D2')->getFont()->getBold());
        $sheet->setSharedStyle($style, 'E1');
        self::assertTrue($sheet->getStyle('E1')->getFont()->getBold());
        $sheet->duplicateStyleArray(['font' => ['italic' => true]], 'F1:F2');
        self::assertTrue($sheet->getStyle('F2')->getFont()->getItalic());
        $sheet->getStyleByColumnAndRow(6, 1, 7, 2)->getFont()->setItalic(true);
        self::assertSame([true, true, false], [$sheet->getStyle('G1')->getFont()->getItalic(), $sheet->getStyleByColumnAndRow(7, 2)->getFont()->getItalic(), $sheet->getStyle('I1')->getFont()->getItalic()]);
        self::assertSame($sheet->getCell('C1')->getXfIndex(), $sheet->getCell('D2')->getXfIndex());
        self::assertNotSame($sheet->getCell('C1')->getXfIndex(), $sheet->getCell('Z9')->getXfIndex());
    }

    public function testColors(): void
    {
        self::assertSame(['12', '34', '56'], [PHPExcel_Style_Color::getRed('FF123456'), PHPExcel_Style_Color::getGreen('FF123456'), PHPExcel_Style_Color::getBlue('123456')]);
        self::assertLike([0x12, 0x34, 0x56], [PHPExcel_Style_Color::getRed('123456', false), PHPExcel_Style_Color::getGreen('FF123456', false), PHPExcel_Style_Color::getBlue('FF123456', false)]);
        self::assertSame(['FF9999', '000000'], [PHPExcel_Style_Color::changeBrightness('FF0000', 0.6), PHPExcel_Style_Color::changeBrightness('FF0000', -1)]);
        self::assertSame('FF99CCFF', PHPExcel_Style_Color::changeBrightness('FF99CCFF', 0));
        self::assertSame('FFFF0000', PHPExcel_Style_Color::indexedColor(3)->getARGB());
        self::assertSame(['FF000000', 'FFFFFFFF'], [PHPExcel_Style_Color::indexedColor(500)->getARGB(), PHPExcel_Style_Color::indexedColor(500, true)->getARGB()]);
        $color = new PHPExcel_Style_Color();
        self::assertSame(['FF000000', '000000'], [$color->getARGB(), $color->getRGB()]);
        self::assertSame('FFABCDEF', $color->setRGB('ABCDEF')->getARGB());
        self::assertSame('FF000000', $color->setRGB('')->getARGB());
        $color->applyFromArray(['rgb' => '111111']);
        self::assertSame('FF111111', $color->getARGB());
        $color->applyFromArray(['argb' => '80222222']);
        self::assertSame('80222222', $color->getARGB());
    }

    public function testConditionalStyles(): void
    {
        $rule = new PHPExcel_Style_Conditional();
        self::assertSame(['none', '', null, []], [$rule->getConditionType(), $rule->getOperatorType(), $rule->getText(), $rule->getConditions()]);
        $rule->setConditionType(PHPExcel_Style_Conditional::CONDITION_CONTAINSTEXT)->setOperatorType(PHPExcel_Style_Conditional::OPERATOR_CONTAINSTEXT)->setText('late');
        self::assertSame(['containsText', 'containsText', 'late'], [$rule->getConditionType(), $rule->getOperatorType(), $rule->getText()]);
        $rule->setCondition('5')->addCondition('10');
        self::assertSame(['5', '10'], $rule->getConditions());
        $rule->setConditions(['1', '2']);
        self::assertSame(['1', '2'], $rule->getConditions());
        $rule->getStyle()->getFont()->setBold(true);
        $copy = clone $rule;
        self::assertSame($rule->getHashCode(), $copy->getHashCode());
        $copy->getStyle()->getFont()->setBold(false);
        self::assertTrue($rule->getStyle()->getFont()->getBold());
        $rule->setStyle($style = new PHPExcel_Style(false, true));
        self::assertSame($style, $rule->getStyle());

        $sheet = (new PHPExcel())->getActiveSheet();
        self::assertFalse($sheet->conditionalStylesExists('A1:A5'));
        $sheet->setConditionalStyles('A1:A5', [$copy]);
        self::assertTrue($sheet->conditionalStylesExists('A1:A5'));
        self::assertSame([$copy], $sheet->getConditionalStyles('A1:A5'));
        self::assertSame(['A1:A5' => [$copy]], $sheet->getConditionalStylesCollection());
        $sheet->removeConditionalStyles('A1:A5');
        self::assertFalse($sheet->conditionalStylesExists('A1:A5'));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->duplicateConditionalStyle(['bold'], 'A1');
        }, 'Style is not a conditional style');
    }

    public function testHashTable(): void
    {
        $red = new PHPExcel_Style_Color(PHPExcel_Style_Color::COLOR_RED);
        $blue = new PHPExcel_Style_Color(PHPExcel_Style_Color::COLOR_BLUE);
        $table = new PHPExcel_HashTable([$red, $blue, new PHPExcel_Style_Color(PHPExcel_Style_Color::COLOR_RED)]);
        self::assertLike(2, $table->count());
        self::assertLike([0, 1], [$table->getIndexForHashCode($red->getHashCode()), $table->getIndexForHashCode($blue->getHashCode())]);
        self::assertSame($blue, $table->getByIndex(1));
        self::assertSame($red, $table->getByHashCode($red->getHashCode()));
        self::assertNull($table->getByIndex(7));
        self::assertNull($table->getByHashCode('x'));
        self::assertSame([$red->getHashCode(), $blue->getHashCode()], array_keys($table->toArray()));
        $table->clear();
        self::assertLike(0, $table->count());
        $table->add($blue);
        self::assertLike(1, $table->count());
    }
}
