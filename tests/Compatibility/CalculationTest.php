<?php

namespace SharpExcel\Tests\Compatibility;

use DateTime;
use PHPExcel;
use PHPExcel_Calculation;
use PHPExcel_Calculation_Database;
use PHPExcel_Calculation_DateTime;
use PHPExcel_Calculation_Engineering;
use PHPExcel_Calculation_Exception;
use PHPExcel_Calculation_Financial;
use PHPExcel_Calculation_Function;
use PHPExcel_Calculation_Functions;
use PHPExcel_Calculation_Logical;
use PHPExcel_Calculation_LookupRef;
use PHPExcel_Calculation_MathTrig;
use PHPExcel_Calculation_Statistical;
use PHPExcel_Calculation_TextData;
use PHPExcel_Exception;
use PHPExcel_NamedRange;
use PHPExcel_ReferenceHelper;
use PHPExcel_Worksheet;
use SharpExcel\Tests\TestCase;

final class CalculationTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet()->setTitle('Data')->fromArray([[1, 2, '=A1+B1'], [4, 5, '=SUM(A1:B2)']]);
    }

    public function testCalculatingCellsAndFormulas(): void
    {
        $sheet = self::sheet();
        $calculation = PHPExcel_Calculation::getInstance($sheet->getParent());
        self::assertLike(3, $calculation->calculate($sheet->getCell('C1')));
        self::assertLike(12, $calculation->calculateCellValue($sheet->getCell('C2')));
        self::assertNull($calculation->calculateCellValue(null));
        self::assertLike(17, $calculation->calculateFormula('=C2+B2', 'D1', $sheet->getCell('D1')));
        $sheet->setCellValue('A1', 10);
        $calculation->flushInstance();
        $calculation->clearCalculationCache();
        self::assertLike(12, $calculation->calculate($sheet->getCell('C1')));
        $sheet->setCellValue('E1', '=1+');
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($sheet) {
            $sheet->getCell('E1')->getCalculatedValue();
        }, 'Data!E1 -> Formula Error');
    }

    public function testCacheSwitches(): void
    {
        $sheet = self::sheet();
        $calculation = PHPExcel_Calculation::getInstance($sheet->getParent());
        self::assertTrue($calculation->getCalculationCacheEnabled());
        $calculation->disableCalculationCache();
        self::assertFalse($calculation->getCalculationCacheEnabled());
        self::assertLike(3, $sheet->getCell('C1')->getCalculatedValue());
        $calculation->enableCalculationCache();
        self::assertTrue($calculation->getCalculationCacheEnabled());
        $calculation->clearCalculationCacheForWorksheet('Data');
        $calculation->renameCalculationCacheForWorksheet('Data', 'Other');
        self::assertLike(3, $sheet->getCell('C1')->getCalculatedValue());
    }

    public function testRangesAsArrays(): void
    {
        $sheet = self::sheet();
        $calculation = PHPExcel_Calculation::getInstance($sheet->getParent());
        $range = 'A1:B2';
        self::assertLike([1 => ['A' => 1, 'B' => 2], 2 => ['A' => 4, 'B' => 5]], $calculation->extractCellRange($range, $sheet));
        $range = 'Data!A1:A2';
        self::assertLike([1 => ['A' => 1], 2 => ['A' => 4]], $calculation->extractCellRange($range, $sheet));
        $sheet->getParent()->addNamedRange(new PHPExcel_NamedRange('Pair', $sheet, 'A2:B2'));
        $range = 'Pair';
        self::assertLike([2 => ['A' => 4, 'B' => 5]], $calculation->extractNamedRange($range, $sheet));
        $range = 'Nothing';
        self::assertSame('#REF!', $calculation->extractNamedRange($range, $sheet));
    }

    public function testArrayReturnType(): void
    {
        self::assertTrue(PHPExcel_Calculation::setArrayReturnType(PHPExcel_Calculation::RETURN_ARRAY_AS_ARRAY));
        self::assertSame('array', PHPExcel_Calculation::getArrayReturnType());
        self::assertFalse(PHPExcel_Calculation::setArrayReturnType('list'));
        self::assertTrue(PHPExcel_Calculation::setArrayReturnType(PHPExcel_Calculation::RETURN_ARRAY_AS_VALUE));
        self::assertSame('value', PHPExcel_Calculation::getArrayReturnType());
    }

    public function testListsOfFunctions(): void
    {
        $calculation = PHPExcel_Calculation::getInstance();
        self::assertTrue($calculation->isImplemented('sum'));
        self::assertTrue($calculation->isImplemented('VLOOKUP'));
        self::assertFalse($calculation->isImplemented('NOTHING'));
        self::assertContains('SUM', $calculation->listFunctionNames());
        self::assertArrayHasKey('SUM', $calculation->listFunctions());
        self::assertGreaterThan(300, count($calculation->listAllFunctionNames()));
        self::assertSame(['TRUE', 'FALSE'], [PHPExcel_Calculation::getTRUE(), PHPExcel_Calculation::getFALSE()]);
        self::assertSame(['"text"', 5], [PHPExcel_Calculation::wrapResult('text'), PHPExcel_Calculation::wrapResult(5)]);
        self::assertSame(['text', 5], [PHPExcel_Calculation::unwrapResult('"text"'), PHPExcel_Calculation::unwrapResult(5)]);
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($calculation) {
            clone $calculation;
        }, 'Cloning the calculation engine is not allowed!');
        $log = $calculation->getDebugLog();
        $log->setWriteDebugLog(true);
        $log->setEchoDebugLog(false);
        self::assertSame([true, false], [$log->getWriteDebugLog(), $log->getEchoDebugLog()]);
        $log->setWriteDebugLog(false);
        $log->clearLog();
        self::assertSame([], $log->getLog());
    }

    public function testFunctionsCalledFromPhp(): void
    {
        foreach ([
            [120, PHPExcel_Calculation_MathTrig::FACT(5)], [6, PHPExcel_Calculation_MathTrig::GCD(12, 18)], ['MMXXVI', PHPExcel_Calculation_MathTrig::ROMAN(2026)],
            [2.5, PHPExcel_Calculation_Statistical::AVERAGE([1, 2, 3, 4])], [3, PHPExcel_Calculation_Statistical::MEDIAN([1, 3, 9])], [2, PHPExcel_Calculation_Statistical::COUNTIF([1, 5, 7], '>3')],
            [true, PHPExcel_Calculation_Logical::LOGICAL_AND(true, 1)], [false, PHPExcel_Calculation_Logical::LOGICAL_OR(false, 0)], ['b', PHPExcel_Calculation_Logical::STATEMENT_IF(false, 'a', 'b')],
            ['1010', PHPExcel_Calculation_Engineering::DECTOBIN(10)], [255, PHPExcel_Calculation_Engineering::HEXTODEC('FF')], [1000, PHPExcel_Calculation_Engineering::CONVERTUOM(1, 'km', 'm')],
            ['ell', PHPExcel_Calculation_TextData::MID('hello', 2, 3)], ['a b', PHPExcel_Calculation_TextData::TRIMSPACES('  a   b ')], [5, PHPExcel_Calculation_TextData::STRINGLENGTH('hello')],
            [3, PHPExcel_Calculation_LookupRef::MATCH('c', ['a', 'b', 'c'], 0)], ['two', PHPExcel_Calculation_LookupRef::CHOOSE(2, 'one', 'two')],
            [30, PHPExcel_Calculation_Database::DSUM([['Tree', 'Yield'], ['Apple', 10], ['Pear', 7], ['Apple', 20]], 'Yield', [['Tree'], ['Apple']])],
        ] as $i => [$expected, $actual]) {
            self::assertLike($expected, $actual, "number $i");
        }
        self::assertEqualsWithDelta(2.0407, PHPExcel_Calculation_Financial::IRR([-100, 200, 300, 50]), 0.001);
    }

    public function testDateFunctions(): void
    {
        self::assertLike([2025, 12, 24], [PHPExcel_Calculation_DateTime::YEAR(46015), PHPExcel_Calculation_DateTime::MONTHOFYEAR(46015), PHPExcel_Calculation_DateTime::DAYOFMONTH(46015)]);
        self::assertLike([46015, 0.5], [PHPExcel_Calculation_DateTime::DATE(2025, 12, 24), PHPExcel_Calculation_DateTime::TIME(12, 0, 0)]);
        self::assertLike(5, PHPExcel_Calculation_DateTime::NETWORKDAYS('2025-12-22', '2025-12-28'));
        self::assertLike(3, PHPExcel_Calculation_DateTime::NETWORKDAYS('2025-12-22', '2025-12-28', ['2025-12-25', '2025-12-26']));
        self::assertSame([true, false, true, false], [PHPExcel_Calculation_DateTime::isLeapYear(2024), PHPExcel_Calculation_DateTime::isLeapYear(2025), PHPExcel_Calculation_DateTime::isLeapYear(2000), PHPExcel_Calculation_DateTime::isLeapYear(1900)]);
        self::assertLike([46015, 46015], [PHPExcel_Calculation_DateTime::getDateValue(46015), PHPExcel_Calculation_DateTime::getDateValue('2025-12-24')]);

        self::assertFalse(PHPExcel_Calculation_Functions::setReturnDateType('X'));
        self::assertTrue(PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_PHP_OBJECT));
        try {
            self::assertSame('O', PHPExcel_Calculation_Functions::getReturnDateType());
            $date = PHPExcel_Calculation_DateTime::DATE(2025, 12, 24);
            self::assertInstanceOf(DateTime::class, $date);
            self::assertSame('2025-12-24', $date->format('Y-m-d'));
        } finally {
            PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_EXCEL);
        }
    }

    public function testErrorsAndHelpers(): void
    {
        self::assertSame(['#DIV/0!', '#N/A', '#NUM!', '#NAME?', '#REF!', '#NULL!', '#VALUE!', '#Not Yet Implemented'], [
            PHPExcel_Calculation_Functions::DIV0(), PHPExcel_Calculation_Functions::NA(), PHPExcel_Calculation_Functions::NaN(), PHPExcel_Calculation_Functions::NAME(),
            PHPExcel_Calculation_Functions::REF(), PHPExcel_Calculation_Functions::null(), PHPExcel_Calculation_Functions::VALUE(), PHPExcel_Calculation_Functions::DUMMY(),
        ]);
        self::assertSame([true, false, true, true, false], [
            PHPExcel_Calculation_Functions::IS_ERROR('#REF!'), PHPExcel_Calculation_Functions::IS_ERROR(5), PHPExcel_Calculation_Functions::IS_NUMBER(5),
            PHPExcel_Calculation_Functions::IS_TEXT('a'), PHPExcel_Calculation_Functions::IS_LOGICAL('a'),
        ]);
        self::assertSame([1, 2, 3], PHPExcel_Calculation_Functions::flattenArray([1, [2, [3]]]));
        self::assertSame([5, 'x'], [PHPExcel_Calculation_Functions::flattenSingleValue([[5]]), PHPExcel_Calculation_Functions::flattenSingleValue('x')]);
        self::assertSame('Excel', PHPExcel_Calculation_Functions::getCompatibilityMode());
        self::assertTrue(PHPExcel_Calculation_Functions::setCompatibilityMode(PHPExcel_Calculation_Functions::COMPATIBILITY_EXCEL));
        self::assertFalse(PHPExcel_Calculation_Functions::setCompatibilityMode('Abacus'));
        self::assertNotSame('', PHPExcel_Calculation_Functions::VERSION());
    }

    public function testFunctionDescription(): void
    {
        $function = new PHPExcel_Calculation_Function('Math', 'SUM', 'MathTrig::SUM');
        self::assertSame(['Math', 'SUM', 'MathTrig::SUM'], [$function->getCategory(), $function->getExcelName(), $function->getPHPExcelName()]);
        $function->setCategory('Other');
        $function->setExcelName('ADD');
        $function->setPHPExcelName('add');
        self::assertSame(['Other', 'ADD', 'add'], [$function->getCategory(), $function->getExcelName(), $function->getPHPExcelName()]);
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () {
            new PHPExcel_Calculation_Function('Math');
        }, 'Invalid parameters passed.');
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($function) {
            $function->setCategory(null);
        }, 'Invalid parameter passed.');
    }

    public function testReferenceHelper(): void
    {
        $helper = PHPExcel_ReferenceHelper::getInstance();
        self::assertSame($helper, PHPExcel_ReferenceHelper::getInstance());
        self::assertSame('=A1+B4', $helper->updateFormulaReferences('=A1+B2', 'A2', 0, 2));
        self::assertSame('=A1+D2', $helper->updateFormulaReferences('=A1+B2', 'B1', 2, 0));
        self::assertSame('=SUM(A1:A5)&"A2"', $helper->updateFormulaReferences('=SUM(A1:A3)&"A2"', 'A2', 0, 2));
        self::assertSame(['A3', 'A1:B4'], [$helper->updateCellReference('A2', 'A2', 0, 1), $helper->updateCellReference('A1:B3', 'A2', 0, 1)]);
        $letters = ['B', 'AA', 'A'];
        usort($letters, [PHPExcel_ReferenceHelper::class, 'columnSort']);
        self::assertSame(['A', 'B', 'AA'], $letters);
        usort($letters, [PHPExcel_ReferenceHelper::class, 'columnReverseSort']);
        self::assertSame(['AA', 'B', 'A'], $letters);
        $cells = ['B1', 'A10', 'A2'];
        usort($cells, [PHPExcel_ReferenceHelper::class, 'cellSort']);
        self::assertSame(['B1', 'A2', 'A10'], $cells);
        usort($cells, [PHPExcel_ReferenceHelper::class, 'cellReverseSort']);
        self::assertSame(['A10', 'A2', 'B1'], $cells);

        $sheet = self::sheet();
        $helper->insertNewBefore('A2', 0, 1, $sheet);
        self::assertSame('=SUM(A1:B3)', $sheet->getCell('C3')->getValue());
        $helper->insertNewBefore('B1', 1, 0, $sheet);
        self::assertSame('=A1+C1', $sheet->getCell('D1')->getValue());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($helper) {
            clone $helper;
        }, 'Cloning a Singleton is not allowed!');
    }
}
