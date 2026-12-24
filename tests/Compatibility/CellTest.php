<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Cell;
use PHPExcel_Cell_DataType;
use PHPExcel_Cell_DataValidation;
use PHPExcel_Cell_DefaultValueBinder;
use PHPExcel_Cell_Hyperlink;
use PHPExcel_Cell_IValueBinder;
use PHPExcel_Exception;
use PHPExcel_RichText;
use PHPExcel_Worksheet;
use SharpExcel\Tests\TestCase;

final class CellTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet();
    }

    public function testTypesOfValues(): void
    {
        $sheet = self::sheet();
        $values = [
            [5, 5, 'n'], [1.5, 1.5, 'n'], ['12', 12, 'n'], ['1.50', 1.5, 'n'], ['-5', -5, 'n'], ['1e3', 1000, 'n'], ['0.5', 0.5, 'n'], ['.5', 0.5, 'n'],
            ['0', 0, 'n'], ['007', '007', 's'], ['00', '00', 's'], ['12a', '12a', 's'], ['', '', 's'], [' 5', ' 5', 's'], ['1,234', '1,234', 's'],
            ['12345678901234567890', '12345678901234567890', 's'], [true, true, 'b'], [false, false, 'b'], [null, null, 'null'],
            ['=1+1', '=1+1', 'f'], ['=', '=', 's'], ['#N/A', '#N/A', 'e'], ['#DIV/0!', '#DIV/0!', 'e'], ["a\r\nb", "a\nb", 's'],
        ];
        foreach ($values as $i => [$written, $value, $type]) {
            $cell = $sheet->setCellValue('A' . ($i + 1), $written, true);
            self::assertLike($value, $cell->getValue(), var_export($written, true));
            self::assertSame($type, $cell->getDataType(), var_export($written, true));
            self::assertSame($type, PHPExcel_Cell_DefaultValueBinder::dataTypeForValue($written), var_export($written, true));
            self::assertSame($type, PHPExcel_Cell_DataType::dataTypeForValue($written), var_export($written, true));
            self::assertSame($type === 'f', $cell->isFormula());
        }
    }

    public function testExplicitTypes(): void
    {
        $sheet = self::sheet();
        foreach ([
            [PHPExcel_Cell_DataType::TYPE_STRING, '=1+2', '=1+2', 's'],
            [PHPExcel_Cell_DataType::TYPE_STRING, 12, '12', 's'],
            [PHPExcel_Cell_DataType::TYPE_STRING2, '12', '12', 's'],
            [PHPExcel_Cell_DataType::TYPE_NUMERIC, '12', 12, 'n'],
            [PHPExcel_Cell_DataType::TYPE_FORMULA, '=1+2', '=1+2', 'f'],
            [PHPExcel_Cell_DataType::TYPE_BOOL, 1, true, 'b'],
            [PHPExcel_Cell_DataType::TYPE_BOOL, 0, false, 'b'],
            [PHPExcel_Cell_DataType::TYPE_ERROR, '#REF!', '#REF!', 'e'],
            [PHPExcel_Cell_DataType::TYPE_ERROR, 'nonsense', '#NULL!', 'e'],
        ] as [$type, $written, $value, $read]) {
            $sheet->setCellValueExplicit('B2', $written, $type);
            $cell = $sheet->getCell('B2');
            self::assertSame([$value, $read], [is_float($cell->getValue()) ? (int) $cell->getValue() : $cell->getValue(), $cell->getDataType()], "$type $written");
        }
        self::assertSame('5', $sheet->setCellValueExplicit('C1', 5, 's', true)->getValue());
        self::assertSame('7', $sheet->setCellValueExplicitByColumnAndRow(3, 1, 7, 's', true)->getValue());
        self::assertSame('D1', $sheet->getCellByColumnAndRow(3, 1)->getCoordinate());
        $sheet->setCellValue('E1', 5)->getCell('E1')->setDataType(PHPExcel_Cell_DataType::TYPE_STRING);
        self::assertLike([5, 's'], [$sheet->getCell('E1')->getValue(), $sheet->getCell('E1')->getDataType()]);
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setCellValueExplicit('B2', 1, 'unknown');
        }, 'Invalid datatype: unknown');
    }

    public function testChecksOfTextAndErrors(): void
    {
        self::assertSame("a\nb\nc", PHPExcel_Cell_DataType::checkString("a\r\nb\rc"));
        self::assertSame(32767, strlen(PHPExcel_Cell_DataType::checkString(str_repeat('x', 40000))));
        $text = new PHPExcel_RichText();
        self::assertSame($text, PHPExcel_Cell_DataType::checkString($text));
        self::assertSame('#N/A', PHPExcel_Cell_DataType::checkErrorCode('#N/A'));
        self::assertSame('#NULL!', PHPExcel_Cell_DataType::checkErrorCode('#WHAT?'));
        self::assertSame(['#NULL!' => 0, '#DIV/0!' => 1, '#VALUE!' => 2, '#REF!' => 3, '#NAME?' => 4, '#NUM!' => 5, '#N/A' => 6], PHPExcel_Cell_DataType::getErrorCodes());
    }

    public function testWhereACellIs(): void
    {
        $sheet = self::sheet();
        $cell = $sheet->setCellValue('AB12', 'x', true);
        self::assertLike(['AB', 12, 'AB12'], [$cell->getColumn(), $cell->getRow(), $cell->getCoordinate()]);
        self::assertSame($sheet, $cell->getWorksheet());
        self::assertSame('x', (string) $cell);
        self::assertTrue($cell->isInRange('AA10:AC20'));
        self::assertFalse($cell->isInRange('A1:AA100'));
        $sheet->mergeCells('B2:D4');
        self::assertTrue($sheet->getCell('C3')->isInMergeRange());
        self::assertSame('B2:D4', $sheet->getCell('C3')->getMergeRange());
        self::assertFalse($sheet->getCell('C3')->isMergeRangeValueCell());
        self::assertTrue($sheet->getCell('B2')->isMergeRangeValueCell());
        self::assertFalse($sheet->getCell('A1')->isInMergeRange());
        self::assertFalse($sheet->getCell('A1')->isMergeRangeValueCell());
        $other = self::sheet();  // in PHPExcel only the last cell taken from a sheet knows where it is
        self::assertSame([-1, 1], [
            PHPExcel_Cell::compareCells($sheet->getCell('Z1'), $other->getCell('A2')),
            PHPExcel_Cell::compareCells($sheet->getCell('AA3'), $other->getCell('Z3')),
        ]);
    }

    public function testFormulasAndTheirResults(): void
    {
        $sheet = self::sheet();
        $cell = $sheet->setCellValue('A1', '=2*3', true);
        self::assertLike(6, $cell->getCalculatedValue());
        self::assertSame('6', $cell->getFormattedValue());
        $cell->setCalculatedValue(7);
        self::assertLike(7, $cell->getOldCalculatedValue());
        self::assertSame('plain', $sheet->setCellValue('A2', 'plain', true)->getCalculatedValue());
        $cell->setFormulaAttributes(['t' => 'array', 'ref' => 'A1']);
        self::assertSame(['t' => 'array', 'ref' => 'A1'], $cell->getFormulaAttributes());
        self::assertNull($sheet->getCell('A2')->getFormulaAttributes());
    }

    public function testValidationAndHyperlinkOfACell(): void
    {
        $sheet = self::sheet();
        $cell = $sheet->setCellValue('A1', 1, true);
        self::assertFalse($cell->hasDataValidation());
        self::assertFalse($cell->hasHyperlink());
        $cell->setDataValidation($validation = new PHPExcel_Cell_DataValidation());
        $validation->setType(PHPExcel_Cell_DataValidation::TYPE_WHOLE)->setFormula1(1);
        self::assertTrue($cell->hasDataValidation());
        self::assertLike(1, $sheet->getDataValidation('A1')->getFormula1());
        $cell->setHyperlink(new PHPExcel_Cell_Hyperlink('sheet://Two!A1', 'go there'));
        self::assertTrue($cell->hasHyperlink());
        self::assertTrue($cell->getHyperlink()->isInternal());
        self::assertSame('go there', $cell->getHyperlink()->getTooltip());
        self::assertFalse((new PHPExcel_Cell_Hyperlink('http://a'))->isInternal());
        self::assertSame((new PHPExcel_Cell_Hyperlink('http://a'))->getHashCode(), (new PHPExcel_Cell_Hyperlink('http://a'))->getHashCode());
        self::assertNotSame((new PHPExcel_Cell_Hyperlink('http://a'))->getHashCode(), (new PHPExcel_Cell_Hyperlink('http://b'))->getHashCode());
    }

    public function testDataValidation(): void
    {
        $validation = new PHPExcel_Cell_DataValidation();
        self::assertSame(['none', 'stop', '', false, false, false, false, '', '', '', ''], [
            $validation->getType(), $validation->getErrorStyle(), $validation->getOperator(), $validation->getAllowBlank(), $validation->getShowDropDown(),
            $validation->getShowInputMessage(), $validation->getShowErrorMessage(), $validation->getErrorTitle(), $validation->getError(),
            $validation->getPromptTitle(), $validation->getPrompt(),
        ]);
        $before = $validation->getHashCode();
        $validation->setType('list')->setErrorStyle('warning')->setOperator('between')->setAllowBlank(true)->setShowDropDown(true)->setShowInputMessage(true)
            ->setShowErrorMessage(true)->setErrorTitle('a')->setError('b')->setPromptTitle('c')->setPrompt('d')->setFormula1('"x,y"')->setFormula2('2');
        self::assertSame(['list', 'warning', 'between', true, true, true, true, 'a', 'b', 'c', 'd', '"x,y"', '2'], [
            $validation->getType(), $validation->getErrorStyle(), $validation->getOperator(), $validation->getAllowBlank(), $validation->getShowDropDown(),
            $validation->getShowInputMessage(), $validation->getShowErrorMessage(), $validation->getErrorTitle(), $validation->getError(),
            $validation->getPromptTitle(), $validation->getPrompt(), $validation->getFormula1(), $validation->getFormula2(),
        ]);
        self::assertNotSame($before, $validation->getHashCode());
        $copy = clone $validation;
        $copy->setError('changed');
        self::assertSame('b', $validation->getError());
    }

    public function testReadingCoordinates(): void
    {
        self::assertSame(['B', '3'], PHPExcel_Cell::coordinateFromString('B3'));
        self::assertSame(['$B', '$3'], PHPExcel_Cell::coordinateFromString('$B$3'));
        foreach ([['A1:B2', 'Cell coordinate string can not be a range of cells'], ['', 'Cell coordinate can not be zero-length string'], ['11', 'Invalid cell coordinate 11']] as [$text, $message]) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($text) {
                PHPExcel_Cell::coordinateFromString($text);
            }, $message);
        }
        self::assertSame(['$C$4', "'My sheet'!\$C\$4"], [PHPExcel_Cell::absoluteCoordinate('C4'), PHPExcel_Cell::absoluteCoordinate("'My sheet'!C4")]);
        self::assertSame(['$C$4', '$C', '$4', 'One!$C$4'], array_map([PHPExcel_Cell::class, 'absoluteReference'], ['C4', 'C', '4', 'One!C4']));
        foreach (['absoluteCoordinate', 'absoluteReference'] as $method) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($method) {
                PHPExcel_Cell::$method('A1:B2');
            }, 'Cell coordinate string can not be a range of cells');
        }
        self::assertSame([['A1', 'B2'], ['C3']], PHPExcel_Cell::splitRange('A1:B2,C3'));
        self::assertSame('A1:B2,C3', PHPExcel_Cell::buildRange([['A1', 'B2'], ['C3']]));
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Cell::buildRange([]);
        }, 'Range does not contain any information');
        self::assertLike([[2, 3], [4, 9]], PHPExcel_Cell::rangeBoundaries('B3:D9'));
        self::assertLike([['B', '3'], ['D', '9']], PHPExcel_Cell::getRangeBoundaries('B3:D9'));
        self::assertLike([3, 7], PHPExcel_Cell::rangeDimension('B3:D9'));
        self::assertSame(['A1', 'A2', 'B1', 'B2', 'D4'], PHPExcel_Cell::extractAllCellReferencesInRange('A1:B2 D4'));
    }

    public function testColumnNumbersAndLetters(): void
    {
        foreach (['A' => 1, 'Z' => 26, 'AA' => 27, 'IV' => 256, 'ZZ' => 702, 'AAA' => 703, 'XFD' => 16384, 'az' => 52] as $letters => $number) {
            self::assertLike($number, PHPExcel_Cell::columnIndexFromString($letters));
            self::assertSame(strtoupper($letters), PHPExcel_Cell::stringFromColumnIndex($number - 1));
        }
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Cell::columnIndexFromString('ABCD');
        }, 'Column string index can not be longer than 3 characters');
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Cell::columnIndexFromString('');
        }, 'Column string index can not be ');
    }

    public function testValueBinder(): void
    {
        $previous = PHPExcel_Cell::getValueBinder();
        PHPExcel_Cell::setValueBinder(new class () extends PHPExcel_Cell_DefaultValueBinder implements PHPExcel_Cell_IValueBinder {
            public function bindValue(PHPExcel_Cell $cell, $value = null)
            {
                if ($value === 'refuse') {
                    return false;
                }

                return parent::bindValue($cell, is_string($value) ? strtoupper($value) : $value);
            }
        });
        try {
            $sheet = self::sheet();
            $sheet->fromArray([['abc', 5], ['x', null]], null, 'B2');
            self::assertLike([['ABC', 5], ['X', null]], $sheet->rangeToArray('B2:C3', null, true, false));
            $sheet->fromArray(['one', 'two'], null, 'B5', true);
            self::assertSame([['ONE', 'TWO']], $sheet->rangeToArray('B5:C5'));
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
                $sheet->setCellValue('A1', 'refuse');
            }, 'Value could not be bound to cell.');
        } finally {
            PHPExcel_Cell::setValueBinder($previous);
        }
        self::assertSame($previous, PHPExcel_Cell::getValueBinder());
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Cell::setValueBinder(null);
        }, 'A PHPExcel_Cell_IValueBinder is required for PHPExcel to function correctly.');
    }
}
