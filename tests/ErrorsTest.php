<?php

namespace SharpExcel\Tests;

use PHPExcel;
use PHPExcel_Calculation_Exception;
use PHPExcel_Calculation_MathTrig;
use PHPExcel_Calculation_TextData;
use PHPExcel_Cell;
use PHPExcel_Cell_DataType;
use PHPExcel_Chart;
use PHPExcel_Chart_DataSeries;
use PHPExcel_Chart_DataSeriesValues;
use PHPExcel_Chart_Legend;
use PHPExcel_Chart_PlotArea;
use PHPExcel_Exception;
use PHPExcel_IOFactory;
use PHPExcel_NamedRange;
use PHPExcel_Reader_CSV;
use PHPExcel_ReferenceHelper;
use PHPExcel_RichText;
use PHPExcel_Shared_Drawing;
use PHPExcel_Shared_String;
use PHPExcel_Style_Color;
use PHPExcel_Worksheet;
use PHPExcel_Worksheet_BaseDrawing;
use PHPExcel_Worksheet_MemoryDrawing;
use PHPExcel_Writer_Excel2007;
use PHPExcel_Writer_Exception;
use PHPExcel_Writer_HTML;
use SharpExcel\Compat\Book;

/** Wrong input gives an exception that says what is wrong, and unusual but valid calls work. */
final class ErrorsTest extends TestCase
{
    private static function sheet(): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet()->setTitle('Data')->fromArray([[1, 2], [3, 4]]);
    }

    public function testExceptionsOfTheEngineHaveTheNamesOfPhpExcel(): void
    {
        foreach ([
            PHPExcel_Writer_Exception::class => new \SharpExcel\WriterException('w'), PHPExcel_Calculation_Exception::class => new \SharpExcel\CalculationException('c'),
            \PHPExcel_Reader_Exception::class => new \SharpExcel\ReaderException('r'), PHPExcel_Exception::class => new \SharpExcel\Exception('e'),
        ] as $class => $exception) {
            try {
                Book::translate(static function () use ($exception) {
                    throw $exception;
                });
                self::fail('Nothing was thrown.');
            } catch (PHPExcel_Exception $e) {
                self::assertSame([$class, $exception->getMessage(), $exception], [get_class($e), $e->getMessage(), $e->getPrevious()]);
            }
        }
        $own = new PHPExcel_Exception('own');
        try {
            Book::translate(static function () use ($own) {
                throw $own;
            });
        } catch (PHPExcel_Exception $e) {
            self::assertSame($own, $e);
        }
    }

    public function testCells(): void
    {
        $sheet = self::sheet();
        self::assertThrows(PHPExcel_Exception::class, static function () {
            new PHPExcel_Cell('x', PHPExcel_Cell_DataType::TYPE_STRING);
        }, 'A cell needs a worksheet to store its value.');
        self::assertSame(['5', 's'], [(new PHPExcel_Cell('5', 's', $sheet))->getValue(), $sheet->getCell('A1')->getDataType()]);
        self::assertSame(6, (new PHPExcel_Cell('6', null, $sheet))->getValue());
        $cell = $sheet->getCell('B2');
        self::assertNull($cell->getParent());
        $cell->attach(null);
        $cell->detach();
        self::assertSame(4, (clone $cell)->getValue());
        $other = self::sheet()->setCellValue('B2', 'other');
        self::assertSame('other', $cell->rebindParent($other)->getValue());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->fromArray([[null, ['x']]], null, 'A3');
        }, 'Arrays cannot be stored in a cell.');
        self::assertSame([[[1, 1], [3, 1048576]], [[1, 2], [16384, 5]]], [PHPExcel_Cell::rangeBoundaries('A:C'), PHPExcel_Cell::rangeBoundaries('2:5')]);
        foreach ([
            'Column index can not be negative: -1' => static function () {
                PHPExcel_Cell::stringFromColumnIndex(-1);
            },
            'Range is too large to list its cells' => static function () {
                PHPExcel_Cell::extractAllCellReferencesInRange('A1:XFD1048576');
            },
            'Sheet does not exist.' => static function () use ($sheet) {
                $sheet->getParent()->setIndexByName('Missing', 0);
            },
            'No style was given.' => static function () use ($sheet) {
                $sheet->duplicateStyle(null, 'A1');
            },
            'No chart was given.' => static function () use ($sheet) {
                $sheet->addChart();
            },
            'A worksheet is required.' => static function () {
                PHPExcel_ReferenceHelper::getInstance()->insertNewBefore('A1', 1, 1);
            },
        ] as $message => $call) {
            self::assertThrows(PHPExcel_Exception::class, $call, $message);
        }
    }

    public function testAddressesOutsideTheSheet(): void
    {
        $sheet = self::sheet();
        self::assertSame('A7', $sheet->getCell('a007')->getCoordinate());
        self::assertSame(14, strlen(PHPExcel_Cell::stringFromColumnIndex(PHP_INT_MAX)));
        $workbook = $sheet->getParent();
        $workbook->addNamedRange(new PHPExcel_NamedRange('Itself', $sheet, 'Itself'));
        $workbook->addNamedRange(new PHPExcel_NamedRange('Columns', $sheet, 'A:C'));
        foreach (['A0', 'Data!B00', 'FF0000', 'A12345678', 'Itself', 'Columns'] as $address) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $address) {
                $sheet->getCell($address);
            }, 'Invalid cell coordinate ' . substr($address, (int) strrpos("!$address", '!')));
        }
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setCellValueByColumnAndRow(0, 0, 'rows start at 1');
        }, 'Invalid cell coordinate A0');
        foreach (['A0', 'A1048577', 'XFE1'] as $address) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet, $address) {
                $sheet->setBreak($address, PHPExcel_Worksheet::BREAK_ROW);
            }, "Invalid cell coordinate: '$address'");
        }
        foreach (['rangeBoundaries', 'extractAllCellReferencesInRange'] as $method) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($method) {
                PHPExcel_Cell::$method('1:9223372036854775807');
            }, 'Invalid cell coordinate');
        }
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Cell::coordinateFromString(null);
        }, 'Cell coordinate can not be zero-length string');
    }

    /** PHP complains about null where text is expected since version 8.1; PHPExcel treats it like empty text. */
    public function testNullInsteadOfText(): void
    {
        foreach (['StrToUpper', 'StrToLower', 'StrToTitle', 'StrCaseReverse', 'Substring', 'SanitizeUTF8', 'utf16_decode', 'ControlCharacterOOXML2PHP', 'ControlCharacterPHP2OOXML'] as $method) {
            self::assertSame('', (string) PHPExcel_Shared_String::$method(null), $method);
        }
        self::assertSame([0, false, false], [PHPExcel_Shared_String::CountCharacters(null), PHPExcel_Shared_String::IsUTF8(null), PHPExcel_Shared_String::mb_is_upper(null)]);
        self::assertSame(['', 0, 'FFFFFF'], [PHPExcel_Style_Color::getRed(null), PHPExcel_Style_Color::getBlue(null, false), PHPExcel_Style_Color::changeBrightness(null, 1)]);
        self::assertSame(['', ['', '']], [PHPExcel_Worksheet::extractSheetTitle(null), PHPExcel_Worksheet::extractSheetTitle(null, true)]);
        $sheet = self::sheet();
        self::assertNull($sheet->getParent()->getRibbonXMLData(null));
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setBreak(null);
        }, 'No cell coordinate specified.');
    }

    public function testMovingSheetsBetweenWorkbooks(): void
    {
        $sheet = self::sheet();
        $source = $sheet->getParent();
        $source->createSheet()->setTitle('Rest');
        $source->addNamedRange(new PHPExcel_NamedRange('Values', $sheet, 'A1:B2'));
        $text = new PHPExcel_RichText();
        $sheet->setCellValue('C1', $text);
        $target = new PHPExcel();
        self::assertSame($sheet, $target->addSheet($sheet));
        self::assertSame([['Rest'], ['Worksheet', 'Data'], 'A1:B2'], [$source->getSheetNames(), $target->getSheetNames(), $target->getNamedRange('Values')->getRange()]);

        // A sheet that is still in use keeps its content when it is removed, also text that is changed later.
        $target->removeSheetByIndex(1);
        $text->createText('later');
        self::assertSame([3, 'later'], [$sheet->getCell('A2')->getValue(), $sheet->getCell('C1')->getFormattedValue()]);
        $target->addSheet($sheet, 0);
        self::assertSame(['Data', 'Worksheet'], $target->getSheetNames());

        self::assertSame($sheet, $sheet->rebindParent($source));
        self::assertSame([$source, ['Worksheet'], ['Rest']], [$sheet->getParent(), $target->getSheetNames(), $source->getSheetNames()]);
        $source->addSheet($sheet);
        $source->removeCellStyleXfByIndex(0);
        self::assertSame(0, $source->getDefaultStyle()->getIndex());
        $source->getDefaultStyle()->getFont()->setItalic(true);
        $sheet->duplicateStyle($source->getDefaultStyle(), 'F1');
        self::assertSame([0, true], [$sheet->getStyle('F1')->getIndex(), $sheet->getStyle('F1')->getFont()->getItalic()]);
    }

    public function testNothingToDo(): void
    {
        $sheet = self::sheet();
        self::assertSame($sheet, $sheet->setTitle('Data'));
        self::assertSame($sheet, $sheet->insertNewRowBefore(5, 1)->insertNewColumnBefore('E', 1)->removeRow(7)->removeColumnByIndex(9));
        self::assertSame($sheet, $sheet->insertNewRowBefore(1, 0)->insertNewColumnBefore('A', 0)->removeRow(1, 0)->removeColumnByIndex(0, 0));
        self::assertSame([[1, 2], [3, 4]], $sheet->toArray());
        self::assertSame([], $sheet->setMergeCells(['A1:B1'])->setMergeCells([])->getMergeCells());
        self::assertSame($sheet, $sheet->duplicateConditionalStyle([], 'A1:B2'));
        $sheet->getStyle('C')->getFont()->setBold(true);
        $sheet->getStyle('9')->getFont()->setItalic(true);
        self::assertSame([true, true], [$sheet->getStyle('C8')->getFont()->getBold(), $sheet->getStyle('E9')->getFont()->getItalic()], 'whole columns and rows');
        PHPExcel_ReferenceHelper::getInstance()->updateNamedFormulas($sheet->getParent(), 'a', 'b');
        self::assertSame('', (new PHPExcel_Writer_HTML($sheet->getParent()))->generateNavigation());
        (new PHPExcel_Writer_Excel2007($sheet->getParent()))->setIncludeCharts(false)->save($file = $this->temporary('plain.xlsx'));
        self::assertSame(1, PHPExcel_IOFactory::load($file)->getActiveSheet()->getCell('A1')->getValue());
    }

    public function testPendingChanges(): void
    {
        $sheet = self::sheet();
        $sheet->getComment('A1')->getText()->createText('first');
        $sheet->getComment('B1')->getText()->createText('second');
        $sheet->getTabColor()->setRGB('FF0000');
        $native = $sheet->getParent()->getNativeWorkbook()->getSheet(0);
        self::assertSame(['A1', 'B1'], array_keys($native->getComments()));
        $sheet->setComments(['B1' => $sheet->getComment('B1')]);
        $sheet->getParent()->getNativeWorkbook();
        self::assertSame(['B1'], array_keys($native->getComments()));

        // The only sheet cannot be hidden, but it can if another one is added before saving.
        $sheet->setSheetState(PHPExcel_Worksheet::SHEETSTATE_HIDDEN);
        self::assertSame('hidden', $sheet->getSheetState());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->getParent()->toString();
        });
        $sheet->getParent()->createSheet();
        self::assertSame('hidden', PHPExcel_IOFactory::loadString($sheet->getParent()->toString())->getSheet(0)->getSheetState());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setSheetState('invisible');
        });
    }

    public function testCharts(): void
    {
        $sheet = self::sheet();
        $export = static function (PHPExcel_Chart $chart) use ($sheet) {
            return static function () use ($sheet, $chart) {
                $excel = $sheet->getParent()->copy();
                $excel->getActiveSheet()->addChart($chart);
                $excel->toString();
            };
        };
        $plot = static function (string $type, array $values, array $categories = []): PHPExcel_Chart_PlotArea {
            return new PHPExcel_Chart_PlotArea(null, [new PHPExcel_Chart_DataSeries($type, null, array_keys($values), [], $categories, $values)]);
        };
        $values = new PHPExcel_Chart_DataSeriesValues('Number', 'Data!$A$1:$A$2', null, 2);
        self::assertThrows(PHPExcel_Writer_Exception::class, $export(new PHPExcel_Chart('empty')), "Chart 'empty' has no data series.");
        self::assertThrows(PHPExcel_Writer_Exception::class, $export(new PHPExcel_Chart('bubble', null, null, $plot(PHPExcel_Chart_DataSeries::TYPE_BUBBLECHART, [$values]))), "Chart type is not supported: 'bubbleChart'");
        self::assertThrows(PHPExcel_Writer_Exception::class, $export(new PHPExcel_Chart('constant', null, null, $plot('barChart', [new PHPExcel_Chart_DataSeriesValues('Number', null, null, 2, [1, 2])]))), 'Chart series need a cell range');

        $values->setDataSource('Data!$B$1:$B$2');
        $chart = new PHPExcel_Chart('late', null, null, $plot('lineChart', [$values]));
        $sheet->addChart($chart->setTopLeftPosition('D1'));
        self::assertSame([2, 4], $values->getDataValues());
        $values->setDataSource('Data!$A$1:$A$2');
        self::assertSame([1, 3], array_values($values->getDataValues() ?? []));

        // Colors and lines without markers; a number in the plot order without a series is skipped.
        $values->setPointMarker('none');
        $series = new PHPExcel_Chart_DataSeries('lineChart', null, [0, 7], [], [], [$values]);
        $sheet->getChartByIndex(0)->getPlotArea()->setPlotSeries([$series]);
        $native = $sheet->getParent()->getNativeWorkbook()->getSheet(0);
        $charts = $native->getCharts();
        self::assertSame(['line', 1], [$charts[0]['type'], count($charts[0]['series'])]);
        $charts[0]['series'][0]['color'] = 'FF112233';
        $native->setCharts($charts);
        $read = PHPExcel_IOFactory::loadString($native->getWorkbook()->toString('Excel2007'));
        self::assertStringContainsString('112233', json_encode($read->getNativeWorkbook()->getSheet(0)->getCharts()[0]['series'][0]));
        $read->getActiveSheet()->getChartCollection();
        self::assertStringContainsString('112233', json_encode($read->getNativeWorkbook()->getSheet(0)->getCharts()[0]['series'][0]));

        $legend = new PHPExcel_Chart_Legend(PHPExcel_Chart_Legend::POSITION_TOP);
        self::assertTrue($legend->setPositionXL(PHPExcel_Chart_Legend::xlLegendPositionCustom));
        self::assertSame(PHPExcel_Chart_Legend::POSITION_TOP, $legend->getPosition());
    }

    public function testNamesThatAreNotRanges(): void
    {
        $sheet = self::sheet();
        $native = $sheet->getParent()->getNativeWorkbook();
        $native->setName('Rate', '0.25');
        $native->setName('Gone', 'Data!#REF!');
        self::assertNull($sheet->getParent()->getNamedRange('Rate'), 'a constant is not a named range');
        self::assertSame(0.5, $sheet->setCellValue('C1', '=Rate*2')->getCell('C1')->getCalculatedValue());
        $name = new PHPExcel_NamedRange('Free', $sheet, 'A1');
        self::assertSame('B2', $name->setRange('B2')->getRange());
        self::assertNull($sheet->getParent()->getNamedRange('Free'));
    }

    public function testReferencesThatLeaveTheSheet(): void
    {
        $helper = PHPExcel_ReferenceHelper::getInstance();
        self::assertSame(['=#REF!+B5', '=A1+#REF!', '=LOG10(5)+A1', '=Other!A5'], [
            $helper->updateFormulaReferences('=A1+B6', 'A1', 0, -1), $helper->updateFormulaReferences('=A1+XFD1', 'B1', 1, 0),
            $helper->updateFormulaReferences('=LOG10(5)+A1', 'A5', 0, 1), $helper->updateFormulaReferences('=Other!A5', 'A1', 0, 1, 'Data'),
        ]);
    }

    public function testTextHelpers(): void
    {
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Shared_String::ConvertEncoding('x', 'NO-SUCH-ENCODING', 'UTF-8');
        }, 'Cannot convert text from UTF-8 to NO-SUCH-ENCODING.');
        $fraction = '1 1/0';
        self::assertSame([false, '1 1/0'], [PHPExcel_Shared_String::convertToNumberIfFraction($fraction), $fraction]);
        self::assertFalse(PHPExcel_Shared_Drawing::imagecreatefrombmp('phar://x/y.bmp'));
        $sheet = self::sheet();
        (new PHPExcel_Worksheet_MemoryDrawing())->setWorksheet($sheet);
        (new PHPExcel_Worksheet_BaseDrawing())->setWorksheet($sheet);
        self::assertCount(0, PHPExcel_IOFactory::loadString($sheet->getParent()->toString())->getActiveSheet()->getDrawingCollection(), 'nothing to draw');
        self::assertCount(2, $sheet->getDrawingCollection());
        self::assertCount(0, $sheet->insertNewRowBefore(1)->getDrawingCollection());
        self::assertSame([3.0, 'a'], [(float) PHPExcel_Calculation_MathTrig::SUM(1, 2, null), PHPExcel_Calculation_TextData::LEFT('abc', null)]);
    }

    public function testCsvIntoAWorkbookWithFewerSheets(): void
    {
        file_put_contents($file = $this->temporary('a.csv'), "a,b\n");
        $excel = new PHPExcel();
        (new PHPExcel_Reader_CSV())->setSheetIndex(2)->setContiguous(true)->loadIntoExisting($file, $excel);
        self::assertSame([3, 'a'], [$excel->getSheetCount(), $excel->getSheet(2)->getCell('A1')->getValue()]);
    }
}
