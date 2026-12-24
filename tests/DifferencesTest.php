<?php

namespace SharpExcel\Tests;

use DateTime;
use PHPExcel;
use PHPExcel_Calculation;
use PHPExcel_Calculation_Exception;
use PHPExcel_Cell;
use PHPExcel_Cell_DataType;
use PHPExcel_Chart_Axis;
use PHPExcel_Chart_GridLines;
use PHPExcel_Exception;
use PHPExcel_IOFactory;
use PHPExcel_Reader_CSV;
use PHPExcel_Reader_Excel2003XML;
use PHPExcel_Reader_Excel2007;
use PHPExcel_Reader_Exception;
use PHPExcel_Reader_Gnumeric;
use PHPExcel_Reader_HTML;
use PHPExcel_Reader_SYLK;
use PHPExcel_RichText;
use PHPExcel_Shared_String;
use PHPExcel_Style;
use PHPExcel_Style_Border;
use PHPExcel_Style_Conditional;
use PHPExcel_Style_Protection;
use PHPExcel_Worksheet;
use PHPExcel_Writer_Excel2007;

/** Where this package does something else than PHPExcel 1.8.2 on purpose, mostly because PHPExcel is wrong there. */
final class DifferencesTest extends TestCase
{
    private static function sheet(array $rows = []): PHPExcel_Worksheet
    {
        return (new PHPExcel())->getActiveSheet()->setTitle('Data')->fromArray($rows ?: [[1, 2], [3, 4]]);
    }

    public function testReferencesMoveEverywhere(): void
    {
        $sheet = self::sheet([[1, '=$A$1+A3'], [2, null], [3, null]]);
        $other = $sheet->getParent()->createSheet()->setTitle('Other')->setCellValue('A1', '=SUM(Data!$A$1:$A$3)')->setCellValue('A2', '=Data!A3');
        $condition = (new PHPExcel_Style_Conditional())->setConditionType(PHPExcel_Style_Conditional::CONDITION_EXPRESSION)->setConditions(['$A$3>1']);
        $sheet->getStyle('A1:A3')->setConditionalStyles([$condition]);
        $sheet->insertNewRowBefore(2, 2);
        self::assertSame(['=$A$1+A5', '=SUM(Data!$A$1:$A$5)', '=Data!A5'], [$sheet->getCell('B1')->getValue(), $other->getCell('A1')->getValue(), $other->getCell('A2')->getValue()]);
        self::assertSame(['$A$5>1'], $sheet->getConditionalStyles('A1')[0]->getConditions());
        $sheet->removeRow(5);
        self::assertSame(['=$A$1+#REF!', '=Data!#REF!'], [$sheet->getCell('B1')->getValue(), $other->getCell('A2')->getValue()]);
    }

    public function testLookingChangesNothing(): void
    {
        $sheet = self::sheet();
        $sheet->getParent()->createSheet()->getStyle('C9');
        self::assertSame(0, $sheet->getParent()->getActiveSheetIndex());
        self::assertNull($sheet->getCell('Z99')->getValue());
        self::assertFalse($sheet->cellExists('Z99'));
        self::assertSame('B2', $sheet->getHighestColumn() . $sheet->getHighestRow());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->getCell('Missing!A1');
        }, 'Sheet not found for name: Missing');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setCellValue('Missing!A1', 1);
        }, 'Sheet not found for name: Missing');
    }

    public function testCircularFormulas(): void
    {
        $sheet = self::sheet([['=B1', '=A1']]);
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($sheet) {
            $sheet->getCell('A1')->getCalculatedValue();
        }, 'Circular reference at Data!');
    }

    public function testFormulaErrorsNameTheCell(): void
    {
        $sheet = self::sheet([['=1+', '=A1']])->setTitle("It's a test");
        foreach (['A1' => "It's a test!A1 -> Formula Error: ", 'B1' => "It's a test!B1 -> 'It''s a test'!A1: Formula Error: "] as $cell => $message) {
            self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($sheet, $cell) {
                $sheet->getCell($cell)->getCalculatedValue();
            }, $message);
        }
    }

    public function testWholeNumbersStayWhole(): void
    {
        $file = $this->temporary('numbers.xlsx');
        (new PHPExcel_Writer_Excel2007(self::sheet([[5, 2.5, '7', '=A1*2']])->getParent()))->save($file);
        $row = PHPExcel_IOFactory::load($file)->getActiveSheet()->toArray(null, true, false)[0];
        self::assertSame([5, 2.5, 7], array_slice($row, 0, 3));
        self::assertEquals(10, $row[3]);
    }

    public function testExcel2007FilesContainTheResultsOfFormulas(): void
    {
        $file = $this->temporary('results.xlsx');
        $writer = new PHPExcel_Writer_Excel2007(self::sheet([[2, '=A1*21']])->getParent());
        self::assertTrue($writer->getPreCalculateFormulas());
        $writer->save($file);
        self::assertEquals(42, PHPExcel_IOFactory::load($file)->getActiveSheet()->getCell('B1')->getOldCalculatedValue());
    }

    public function testTextThatLooksLikeAFormula(): void
    {
        $sheet = (new PHPExcel_Reader_CSV())->loadString("=1+1,\"=HYPERLINK(\"\"http://x\"\")\"\n")->getActiveSheet();
        self::assertSame(['=1+1', 's', 's'], [$sheet->getCell('A1')->getValue(), $sheet->getCell('A1')->getDataType(), $sheet->getCell('B1')->getDataType()]);
        $sheet = (new PHPExcel_Reader_HTML())->loadString('<table><tr><td>=1+1</td></tr></table>')->getActiveSheet();
        self::assertSame(['=1+1', 's'], [$sheet->getCell('A1')->getValue(), $sheet->getCell('A1')->getDataType()]);
    }

    public function testFormatsThatCannotBeRead(): void
    {
        file_put_contents($file = $this->temporary('old.slk'), "ID;PWXL;N;E\r\nC;Y1;X1;K1\r\nE\r\n");
        self::assertSame('SYLK', PHPExcel_IOFactory::identify($file));
        foreach ([new PHPExcel_Reader_SYLK(), new PHPExcel_Reader_Gnumeric()] as $reader) {
            self::assertFalse($reader->canRead($file));
            foreach (['load', 'listWorksheetNames'] as $method) {
                self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($reader, $method, $file) {
                    $reader->$method($file);
                }, 'files are not supported; save the file as .xlsx or .ods first.');
            }
        }
    }

    public function testUnknownTypesThrowAnException(): void
    {
        foreach (['Papyrus', '', '../../evil', 'Abstract', 'Exception', "CSV\n"] as $type) {
            self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($type) {
                PHPExcel_IOFactory::createReader($type);
            }, "No IReader found for type $type");
            self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($type) {
                PHPExcel_IOFactory::createWriter(new PHPExcel(), $type);
            }, "No IWriter found for type $type");
        }
    }

    public function testExplicitTypes(): void
    {
        $sheet = self::sheet();
        $sheet->setCellValueExplicit('A1', 'text', PHPExcel_Cell_DataType::TYPE_INLINE);
        self::assertSame(['text', 'text'], [(string) $sheet->getCell('A1')->getValue(), $sheet->getCell('A1')->getFormattedValue()]);
        $sheet->setCellValueExplicit('A1', 'ignored', PHPExcel_Cell_DataType::TYPE_NULL);
        self::assertNull($sheet->getCell('A1')->getValue());
        $sheet->setCellValue('A2', '0012')->getCell('A2')->setDataType(PHPExcel_Cell_DataType::TYPE_NUMERIC);
        self::assertEquals(12, $sheet->getCell('A2')->getValue(), 'the value is converted to the type');
        $sheet->getCell('B1')->setValueExplicit(new DateTime('2025-12-24 10:00:00'), PHPExcel_Cell_DataType::TYPE_STRING);
        self::assertSame('2025-12-24 10:00:00', $sheet->getCell('B1')->getValue());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->getCell('B1')->setValueExplicit([1], PHPExcel_Cell_DataType::TYPE_STRING);
        }, 'Arrays cannot be stored in a cell.');
        self::assertSame(0, PHPExcel_Cell::compareCells($sheet->getCell('B1'), $sheet->getCell('B1')));
    }

    public function testBordersOfAnAreaAsObjects(): void
    {
        $sheet = self::sheet();
        $sheet->getStyle('B2:D4')->getBorders()->getAllBorders()->setBorderStyle(PHPExcel_Style_Border::BORDER_THIN);
        self::assertSame(['thin', 'thin'], [$sheet->getStyle('C3')->getBorders()->getLeft()->getBorderStyle(), $sheet->getStyle('D4')->getBorders()->getBottom()->getBorderStyle()]);
        $borders = $sheet->getStyle('F2:H4')->getBorders();
        $borders->getOutline()->setBorderStyle('thick');
        $borders->getInside()->setBorderStyle('dotted');
        self::assertSame(['thick', 'dotted', 'dotted'], [$sheet->getStyle('F2')->getBorders()->getLeft()->getBorderStyle(), $sheet->getStyle('F2')->getBorders()->getRight()->getBorderStyle(), $sheet->getStyle('G3')->getBorders()->getTop()->getBorderStyle()]);
        $borders = $sheet->getStyle('J2:L4')->getBorders();
        $borders->getVertical()->setBorderStyle('hair');
        $borders->getHorizontal()->setBorderStyle('double');
        self::assertSame(['hair', 'double', 'none'], [$sheet->getStyle('K3')->getBorders()->getLeft()->getBorderStyle(), $sheet->getStyle('K3')->getBorders()->getTop()->getBorderStyle(), $sheet->getStyle('J2')->getBorders()->getLeft()->getBorderStyle()]);
    }

    public function testStyleDetails(): void
    {
        $style = self::sheet()->getStyle('A1');
        self::assertSame(['protected', 'unprotected'], [$style->getProtection()->getLocked(), $style->getProtection()->getHidden()], 'what "inherit" means in a new workbook');
        $style->getProtection()->setLocked(PHPExcel_Style_Protection::PROTECTION_UNPROTECTED);
        self::assertSame('unprotected', $style->getProtection()->getLocked());
        $style->getFill()->setFillType('');
        self::assertSame('none', $style->getFill()->getFillType());
        $other = new PHPExcel_Style();
        $other->getFont()->setItalic(true)->setSize(20);
        $style->setFont($other->getFont());
        self::assertTrue($style->getFont()->getItalic());
        self::assertSame($style->getActiveSheet(), $style->getParent());
        $font = $other->getFont();
        self::assertSame($font, $font->bindParent($other));
    }

    public function testClonesAreIndependent(): void
    {
        $sheet = self::sheet();
        $sheet->getStyle('A1')->getFont()->setBold(true);
        $font = clone $sheet->getStyle('A1')->getFont();
        $font->setBold(false);
        self::assertTrue($sheet->getStyle('A1')->getFont()->getBold());

        $text = new PHPExcel_RichText();
        $text->createTextRun('red')->getFont()->getColor()->setRGB('FF0000');
        $copy = clone $text;
        $copy->getRichTextElements()[0]->setText('blue')->getFont()->getColor()->setRGB('0000FF');
        self::assertSame(['red', 'FF0000'], [$text->getPlainText(), $text->getRichTextElements()[0]->getFont()->getColor()->getRGB()]);
        self::assertSame('blue', $copy->getPlainText());
    }

    public function testRichTextFromACell(): void
    {
        $sheet = self::sheet([['hello']]);
        $sheet->getStyle('A1')->getFont()->setItalic(true);
        $text = new PHPExcel_RichText($sheet->getCell('A1'));
        self::assertTrue($text->getRichTextElements()[0]->getFont()->getItalic());
        $text->createTextRun(' world')->getFont()->setBold(true);
        $sheet->setCellValue('C1', '=A1&"!"');
        self::assertSame(['hello world', 'hello world!'], [$sheet->getCell('A1')->getFormattedValue(), $sheet->getCell('C1')->getCalculatedValue()]);
        $text->setRichTextElements([]);
        self::assertSame(['', '!'], [$sheet->getCell('A1')->getFormattedValue(), $sheet->getCell('C1')->getCalculatedValue()]);
        $text->createText('still attached');
        $moved = new PHPExcel();
        $moved->addExternalSheet($sheet);
        $text->createText(' here');
        self::assertSame('still attached here', $moved->getSheetByName('Data')->toArray()[0][0]);
        unset($text);
        self::assertSame('still attached here', $sheet->getCell('A1')->getFormattedValue());
        self::assertSame('', (new PHPExcel_RichText($sheet->getCell('B1')))->getPlainText());
    }

    public function testCommentsInXls(): void
    {
        $sheet = self::sheet();
        $sheet->getComment('B2')->setAuthor('Ann')->getText()->createText('look');
        $sheet->getParent()->setActiveSheetIndex(0);
        PHPExcel_IOFactory::createWriter($sheet->getParent(), 'Excel5')->save($file = $this->temporary('comment.xls'));
        self::assertSame('look', PHPExcel_IOFactory::load($file)->getActiveSheet()->getComment('B2')->getText()->getPlainText());
    }

    public function testConditionalStylesOfEveryCellInTheRange(): void
    {
        $sheet = self::sheet();
        $condition = (new PHPExcel_Style_Conditional())->setConditionType(PHPExcel_Style_Conditional::CONDITION_CELLIS)->setOperatorType('greaterThan')->addCondition('2');
        $sheet->getStyle('A1:B2')->setConditionalStyles([$condition]);
        self::assertCount(1, $sheet->getConditionalStyles('B2'));
        self::assertSame('2', $sheet->getStyle('B2')->getConditionalStyles()[0]->getCondition());
        self::assertSame([], $sheet->getConditionalStyles('C3'));
        self::assertSame([], $sheet->getConditionalStyles('C:C'));
    }

    public function testShrinkingRanges(): void
    {
        $sheet = self::sheet();
        self::assertSame(['A1:B2', 'A:C', 'A2:B2', 'B1 A1:B2'], array_map([$sheet, 'shrinkRangeToFit'], ['A1:XFD1048576', 'A:C', 'A2:C9', 'b1 A1:C5']));
    }

    public function testSeparatorsApplyToEveryNumberFormat(): void
    {
        $sheet = self::sheet([[1.5, 1234.5]]);
        $sheet->getStyle('A1')->getNumberFormat()->setFormatCode('0.00');
        $sheet->getStyle('B1')->getNumberFormat()->setFormatCode('0.0');
        PHPExcel_Shared_String::setDecimalSeparator(',');
        PHPExcel_Shared_String::setThousandsSeparator('.');
        try {
            self::assertSame(['1,50', '1234,5'], [$sheet->getCell('A1')->getFormattedValue(), $sheet->getCell('B1')->getFormattedValue()]);
        } finally {
            PHPExcel_Shared_String::setDecimalSeparator('.');
            PHPExcel_Shared_String::setThousandsSeparator(',');
        }
        self::assertSame('aä', PHPExcel_Shared_String::utf16_decode("\xFF\xFEa\0\xE4\0"));
    }

    public function testDecorationsOfChartAxesAreStoredAsGiven(): void
    {
        $axis = new PHPExcel_Chart_Axis();
        $axis->setAxisOptionsProperties('high', 5, 'max', 'maxMin', 'in', 'cross', 1, 9, 2, 0.5);
        self::assertSame(['high', 5, 'maxMin', 0.5], array_map([$axis, 'getAxisOptionsProperty'], ['axis_labels', 'horizontal_crosses_value', 'orientation', 'minor_unit']));
        $axis->setAxisOrientation('minMax');
        self::assertSame('minMax', $axis->getAxisOptionsProperty('orientation'));
        $axis->setFillParameters('FF0000', 30, 'srgbClr');
        $axis->setLineParameters('00FF00', 10, 'srgbClr');
        self::assertSame(['FF0000', 30, '00FF00', 10], [$axis->getFillProperty('value'), $axis->getFillProperty('alpha'), $axis->getLineProperty('value'), $axis->getLineProperty('alpha')]);
        $lines = new PHPExcel_Chart_GridLines();
        self::assertFalse($lines->getObjectState());
        $lines->setLineColorProperties('112233', 5, 'srgbClr');
        self::assertTrue($lines->getObjectState());
        self::assertSame(['112233', 5], [$lines->getLineColorProperty('value'), $lines->getLineColorProperty('alpha')]);
        foreach ([$axis, $lines] as $object) {
            $object->setLineStyleProperties(3, 'dbl', 'dash', 'rnd', 'miter', 'triangle', 5, 'oval', 9);
            self::assertSame([3, 'dbl', 'triangle', 9], [$object->getLineStyleProperty('width'), $object->getLineStyleProperty('compound'), $object->getLineStyleProperty(['arrow', 'head', 'type']), $object->getLineStyleProperty(['arrow', 'end', 'size'])]);
            $object->setShadowProperties(5, '112233', 'srgbClr', 40, 6, 50, 7);
            self::assertSame([5, '112233', 6, 50, 7], [$object->getShadowProperty('presets'), $object->getShadowProperty(['color', 'value']), $object->getShadowProperty('blur'), $object->getShadowProperty('direction'), $object->getShadowProperty('distance')]);
            $object->setGlowProperties(10, '334455', 20, 'srgbClr');
        }
        self::assertSame([5, 9], [$axis->getLineStyleArrowWidth('head'), $axis->getLineStyleArrowLength('end')]);
        self::assertSame([10, 10, '334455'], [$axis->getGlowProperty('size'), $lines->getGlowSize(), $lines->getGlowColor('value')]);
        self::assertNull($lines->getLineStyleArrowParameters('head', 'w'));
        $axis->setSoftEdges(4);
        $lines->setSoftEdgesSize(6);
        self::assertSame([4, 6], [$axis->getSoftEdgesSize(), $lines->getSoftEdgesSize()]);
    }

    public function testCalculationSwitchesWithoutEffect(): void
    {
        $calculation = PHPExcel_Calculation::getInstance(self::sheet()->getParent());
        $value = null;
        self::assertFalse($calculation->getValueFromCache('Data!A1', $value));
        $calculation->saveValueToCache('Data!A1', 5);
        self::assertSame(2, (int) $calculation->calculateFormula('=B1'));
        $calculation->getDebugLog()->writeDebugLog('not kept');
        self::assertSame([], $calculation->getDebugLog()->getLog());
        $range = 'Missing!A1:B2';
        self::assertSame('#REF!', $calculation->extractCellRange($range));
    }

    public function testHtmlNamesTheSheetAfterThePage(): void
    {
        foreach (['Sales [2025]: a/b?' => 'Sales 2025 a b', str_repeat('long ', 20) => 'long long long long long long l', '  ' => 'Worksheet', str_repeat('😀', 20) => str_repeat('😀', 15)] as $title => $expected) {
            $excel = (new PHPExcel_Reader_HTML())->loadString("<html><head><meta charset=utf-8><title>$title</title></head><body><p>x</p></body></html>");
            self::assertSame($expected, $excel->getActiveSheet()->getTitle());
        }
    }

    public function testExcel2003XmlKeepsMore(): void
    {
        $xml = '<?xml version="1.0"?><Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Styles>'
            . '<Style ss:ID="a"><Interior ss:Color="#00FF00" ss:Pattern="Solid"/></Style><Style ss:ID="b" ss:Parent="a"><Font ss:Bold="1"/></Style></Styles>'
            . '<Worksheet ss:Name="a/b"><Table><Row><Cell ss:StyleID="b" ss:HRef="https://example.com/"><Data ss:Type="String">x</Data><Comment ss:Author="Ann"><Data>Note</Data></Comment></Cell>'
            . '<Cell ss:Formula="=IF(RC[-1]=&quot;R1C1&quot;,1,R1C[1])"><Data ss:Type="Number">2</Data></Cell><Cell><Data ss:Type="DateTime">never</Data></Cell></Row></Table></Worksheet></Workbook>';
        $reader = new PHPExcel_Reader_Excel2003XML();
        $sheet = $reader->loadString($xml)->getActiveSheet();
        self::assertSame('Sheet1', $sheet->getTitle(), 'Excel does not accept the name');
        self::assertSame(['solid', 'FF00FF00', true], [$sheet->getStyle('A1')->getFill()->getFillType(), $sheet->getStyle('A1')->getFill()->getStartColor()->getARGB(), $sheet->getStyle('A1')->getFont()->getBold()]);
        self::assertSame(['https://example.com/', 'Note'], [$sheet->getCell('A1')->getHyperlink()->getUrl(), $sheet->getComment('A1')->getText()->getPlainText()]);
        self::assertSame(['=IF(A1="R1C1",1,C$1)', 'never'], [$sheet->getCell('B1')->getValue(), $sheet->getCell('C1')->getValue()]);
        file_put_contents($file = $this->temporary('book.xml'), $xml);
        $excel = $reader->loadIntoExisting($file, new PHPExcel());
        self::assertSame('x', $excel->getActiveSheet()->getCell('A1')->getValue());
        self::assertFalse($reader->setReadDataOnly(true)->load($file)->getActiveSheet()->getStyle('A1')->getFont()->getBold());
    }

    public function testExcel2003XmlWithAbsurdValues(): void
    {
        $read = static function (string $table, string $styles = ''): PHPExcel_Worksheet {
            return (new PHPExcel_Reader_Excel2003XML())->loadString('<Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet">'
                . "<Styles>$styles</Styles><Worksheet ss:Name=\"Data\"><Table>$table</Table></Worksheet></Workbook>")->getActiveSheet();
        };
        $sheet = $read('<Column ss:Span="99999999999999999999" ss:Width="52.5"/><Column ss:Index="-9223372036854775808" ss:Span="9223372036854775807" ss:Width="5"/><Row><Cell ss:Formula="=R[9223372036854775807]C+RC[99999]+R1048577C+RC"/></Row>');
        self::assertSame('=#REF!+#REF!+#REF!+A1', $sheet->getCell('A1')->getValue());
        self::assertSame([10.0, 10.0], [(float) $sheet->getColumnDimension('A')->getWidth(), (float) $sheet->getColumnDimension('XFD')->getWidth()]);
        foreach (['<Row ss:Span="9223372036854775807"/><Row><Cell><Data/></Cell></Row>', '<Row><Cell ss:MergeAcross="9223372036854775807"/></Row>', '<Row ss:Index="-3"><Cell ss:MergeDown="9223372036854775807"/></Row>', '<Row><Cell ss:Index="-1"/></Row>'] as $table) {
            self::assertThrows(PHPExcel_Exception::class, static function () use ($read, $table) {
                $read($table);
            });
        }
        $style = $read('<Row><Cell ss:StyleID="a"/></Row>', '<Style ss:ID="a"><Font ss:Underline="Wavy" ss:Bold="1"/><Alignment ss:Horizontal="Top" ss:Vertical="Left"/></Style>')->getStyle('A1');
        self::assertSame([true, 'none', 'general', 'bottom'], [$style->getFont()->getBold(), $style->getFont()->getUnderline(), $style->getAlignment()->getHorizontal(), $style->getAlignment()->getVertical()]);
    }

    public function testEmptySheetsHaveNoRows(): void
    {
        $file = $this->temporary('empty.xlsx');
        (new PHPExcel_Writer_Excel2007(new PHPExcel()))->save($file);
        self::assertSame([0, 'A'], [(new PHPExcel_Reader_Excel2007())->listWorksheetInfo($file)[0]['totalRows'], (new PHPExcel_Reader_Excel2007())->listWorksheetInfo($file)[0]['lastColumnLetter']]);
    }
}
