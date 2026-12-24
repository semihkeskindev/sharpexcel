<?php

namespace SharpExcel\Tests;

use PHPExcel;
use PHPExcel_Calculation;
use PHPExcel_Calculation_DateTime;
use PHPExcel_Calculation_Financial;
use PHPExcel_Calculation_Functions;
use PHPExcel_Calculation_MathTrig;
use PHPExcel_Cell;
use PHPExcel_Cell_AdvancedValueBinder;
use PHPExcel_Cell_DataType;
use PHPExcel_Chart;
use PHPExcel_Chart_DataSeries;
use PHPExcel_Chart_DataSeriesValues;
use PHPExcel_Chart_Legend;
use PHPExcel_Chart_PlotArea;
use PHPExcel_Chart_Title;
use PHPExcel_IOFactory;
use PHPExcel_NamedRange;
use PHPExcel_Reader_IReadFilter;
use PHPExcel_Settings;
use PHPExcel_Shared_Date;
use PHPExcel_Style;
use PHPExcel_Style_Alignment;
use PHPExcel_Style_Border;
use PHPExcel_Style_Color;
use PHPExcel_Style_Conditional;
use PHPExcel_Style_Fill;
use PHPExcel_Style_NumberFormat;
use PHPExcel_Worksheet_Drawing;
use PHPExcel_Writer_CSV;

/** Old PHPExcel code works with the same names and gives the same results. */
final class CompatibilityTest extends TestCase
{
    private static function sampleWorkbook(): PHPExcel
    {
        $workbook = new PHPExcel();
        $workbook->getProperties()->setCreator('José')->setTitle('Sales')->setCategory('Report');
        $sheet = $workbook->setActiveSheetIndex(0);
        $sheet->setTitle('Umsätze')
            ->setCellValue('A1', 'Product')->setCellValue('B1', 'Quantity')->setCellValue('C1', 'Price')->setCellValue('D1', 'Amount');
        $sheet->fromArray([['Crème', 120, 45.5, '=B2*C2'], ['Walnut', 80, 310, '=B3*C3']], null, 'A2');
        $sheet->setCellValueByColumnAndRow(0, 4, 'Total')->setCellValue('D4', '=SUM(D2:D3)');
        $sheet->getStyle('A1:D1')->applyFromArray([
            'font' => ['bold' => true, 'color' => ['rgb' => 'FFFFFF']],
            'fill' => ['type' => PHPExcel_Style_Fill::FILL_SOLID, 'startcolor' => ['rgb' => '1F4E78']],
            'borders' => ['allborders' => ['style' => PHPExcel_Style_Border::BORDER_THIN]],
            'alignment' => ['horizontal' => PHPExcel_Style_Alignment::HORIZONTAL_CENTER],
        ]);
        $sheet->getStyle('C2:D4')->getNumberFormat()->setFormatCode(PHPExcel_Style_NumberFormat::FORMAT_NUMBER_COMMA_SEPARATED1);
        $sheet->getColumnDimension('A')->setWidth(18);
        $sheet->getRowDimension(1)->setRowHeight(24);
        $sheet->mergeCells('A6:D6')->setCellValue('A6', 'Note');
        $sheet->freezePane('A2');
        $sheet->getCell('A2')->getHyperlink()->setUrl('https://example.com')->setTooltip('a hint');
        $sheet->getComment('B2')->setAuthor('Ann')->getText()->createTextRun('please check');

        return $workbook;
    }

    public function testCreateSaveReadBack(): void
    {
        foreach (['Excel2007' => 'xlsx', 'Excel5' => 'xls'] as $type => $extension) {
            $file = $this->temporary("sales.$extension");
            PHPExcel_IOFactory::createWriter(self::sampleWorkbook(), $type)->save($file);
            self::assertValue($type, PHPExcel_IOFactory::identify($file));
            $workbook = PHPExcel_IOFactory::load($file);
            $sheet = $workbook->getActiveSheet();
            self::assertValue('Umsätze', $sheet->getTitle());
            self::assertValue('José', $workbook->getProperties()->getCreator());
            self::assertValue('Report', $workbook->getProperties()->getCategory());
            self::assertValue('=SUM(D2:D3)', $sheet->getCell('D4')->getValue());
            self::assertValue(30260.0, $sheet->getCell('D4')->getCalculatedValue());
            self::assertValue('30,260.00', $sheet->getCell('D4')->getFormattedValue());
            self::assertValue(true, $sheet->getStyle('B1')->getFont()->getBold());
            self::assertValue('FF1F4E78', $sheet->getStyle('B1')->getFill()->getStartColor()->getARGB());
            self::assertValue('thin', $sheet->getStyle('C1')->getBorders()->getBottom()->getBorderStyle());
            self::assertValue(['A6:D6'], array_values($sheet->getMergeCells()));
            self::assertValue('A2', $sheet->getFreezePane());
            self::assertValue('https://example.com', $sheet->getCell('A2')->getHyperlink()->getUrl());
            self::assertValue('please check', $sheet->getComment('B2')->getText()->getPlainText());
            self::assertValue(6, $sheet->getHighestRow());
            self::assertValue('D', $sheet->getHighestColumn());
        }
    }

    public function testCellValuesAndTypes(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet();
        foreach ([['12.5', 12.5, 'n'], ['007', '007', 's'], ['=1+1', '=1+1', 'f'], [true, true, 'b'], [null, null, 'null'], ['#N/A', '#N/A', 'e'], ["two\nlines", "two\nlines", 's']] as [$written, $read, $type]) {
            $sheet->setCellValue('A1', $written);
            self::assertValue($read, $sheet->getCell('A1')->getValue());
            self::assertValue($type, $sheet->getCell('A1')->getDataType());
        }
        $sheet->setCellValueExplicit('A2', '0532', PHPExcel_Cell_DataType::TYPE_STRING);
        self::assertValue('0532', $sheet->getCell('A2')->getValue());
        $sheet->getCell('A3')->setValue('text');
        self::assertValue('A3', $sheet->getCell('A3')->getCoordinate());
        self::assertValue(false, $sheet->cellExists('Z99'));
        $sheet->getCell('Z99');  // looking does not create a cell
        self::assertValue(3, $sheet->getHighestRow());
    }

    public function testLongNumbersAreNotDamaged(): void
    {
        // Excel shows 8.69012E+12 with the "General" format; PHPExcel and CSV output give the full number.
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet();
        $sheet->fromArray([[8690123456789, 1234567.891234, 0.1 + 0.2, true, false]], null, 'A1', true);
        self::assertValue('8690123456789', $sheet->getCell('A1')->getFormattedValue());
        self::assertValue('1234567.891234', $sheet->getCell('B1')->getFormattedValue());
        self::assertValue('0.3', $sheet->getCell('C1')->getFormattedValue());
        self::assertValue([8690123456789, 1234567.891234, 0.1 + 0.2, true, false], $sheet->toArray()[0]);
        $writer = new PHPExcel_Writer_CSV($workbook);
        self::assertValue("\"8690123456789\",\"1234567.891234\",\"0.3\",\"1\",\"\"\n", $writer->toString());
    }

    public function testToArrayRangeToArrayAndIterators(): void
    {
        $sheet = self::sampleWorkbook()->getActiveSheet();
        self::assertValue([['Crème', 120, '45.50', '5,460.00']], $sheet->rangeToArray('A2:D2'));
        self::assertValue([2 => ['A' => 'Crème', 'B' => 120, 'C' => 45.5, 'D' => '=B2*C2']], $sheet->rangeToArray('A2:D2', null, false, false, true));
        $names = [];
        foreach ($sheet->getRowIterator(1, 2) as $row) {
            $cells = $row->getCellIterator();
            $cells->setIterateOnlyExistingCells(false);
            foreach ($cells as $column => $cell) {
                $names[] = $column . $row->getRowIndex() . '=' . $cell->getValue();
            }
        }
        self::assertValue('A1=Product B1=Quantity C1=Price D1=Amount A2=Crème B2=120 C2=45.5 D2==B2*C2', implode(' ', $names));
        $titles = [];
        foreach ($sheet->getParent()->getWorksheetIterator() as $s) {
            $titles[] = $s->getTitle();
        }
        self::assertValue(['Umsätze'], $titles);
    }

    public function testInsertingRowsAndColumns(): void
    {
        $workbook = self::sampleWorkbook();
        $sheet = $workbook->getActiveSheet();
        $workbook->addNamedRange(new PHPExcel_NamedRange('Quantities', $sheet, 'B2:B3'));
        $sheet->insertNewRowBefore(3, 2);
        self::assertValue('=SUM(D2:D5)', $sheet->getCell('D6')->getValue());
        self::assertValue(['A8:D8'], array_values($sheet->getMergeCells()));
        self::assertValue('B2:B5', $workbook->getNamedRange('Quantities')->getRange());
        $sheet->removeColumn('B');
        self::assertValue('Price', $sheet->getCell('B1')->getValue());
        $sheet->removeRow(1);
        self::assertValue('Crème', $sheet->getCell('A1')->getValue());
    }

    public function testCallingFormulaFunctionsDirectly(): void
    {
        self::assertValue(-1037.03208935915, round(PHPExcel_Calculation_Financial::PMT(0.08 / 12, 10, 10000), 11));
        self::assertValue(39807.0, PHPExcel_Calculation_DateTime::DATEVALUE('December 25th 2008'));
        self::assertValue(true, PHPExcel_Calculation_Functions::IS_NA('#N/A'));
        self::assertValue(true, PHPExcel_Calculation_Functions::IS_BLANK(null));
        self::assertValue(6.0, PHPExcel_Calculation_MathTrig::SUM([1, 2], 3));
        self::assertValue(3.0, PHPExcel_Calculation::getInstance()->calculateFormula('=SUM(1,2)'));
        PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_PHP_NUMERIC);
        try {
            self::assertValue(1327968000, PHPExcel_Calculation_DateTime::DATE(2012, 1, 31));
        } finally {
            PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_EXCEL);
        }
    }

    public function testFormulasInOtherLanguages(): void
    {
        $calculation = PHPExcel_Calculation::getInstance();
        try {
            foreach ([
                'de' => ['=SUMME(A1:A3;0,5)', 'WAHR'],
                'fr_fr' => ['=SOMME(A1:A3;0,5)', 'VRAI'],
                'pt_br' => ['=SOMA(A1:A3;0,5)', 'VERDADEIRO'],
                'no' => ['=SUMMER(A1:A3;0,5)', 'SANN'],
                'en_uk' => ['=SUM(A1:A3,0.5)', 'TRUE'],
            ] as $locale => [$formula, $true]) {
                self::assertTrue(PHPExcel_Settings::setLocale($locale), $locale);
                self::assertSame($locale, $calculation->getLocale());
                self::assertSame($formula, $calculation->_translateFormulaToLocale('=SUM(A1:A3,0.5)'));
                self::assertSame('=SUM(A1:A3,0.5)', $calculation->_translateFormulaToEnglish($formula));
                self::assertSame($true, PHPExcel_Calculation::getTRUE());
            }
            self::assertFalse($calculation->setLocale('xx'));
            self::assertSame('en_uk', $calculation->getLocale());
        } finally {
            $calculation->setLocale('en_us');
        }
    }

    public function testCsvEncodings(): void
    {
        foreach (['CP1251' => 'Привет', 'ISO-8859-2' => 'žluťoučký', 'SJIS' => '日本', 'UTF-16LE' => 'größe'] as $encoding => $text) {
            $reader = PHPExcel_IOFactory::createReader('CSV')->setInputEncoding($encoding);
            $sheet = $reader->loadString(mb_convert_encoding("$text,2", $encoding, 'UTF-8'))->getActiveSheet();
            self::assertSame($text, $sheet->getCell('A1')->getValue(), $encoding);
        }
        $sheet = PHPExcel_IOFactory::createReader('CSV')->loadString("caf\xE9,2")->getActiveSheet();
        self::assertSame('café', $sheet->getCell('A1')->getValue(), 'windows-1252 if it is not UTF-8');
    }

    public function testDates(): void
    {
        self::assertValue(1766534400, PHPExcel_Shared_Date::ExcelToPHP(46015));
        self::assertValue('2025-12-24', PHPExcel_Shared_Date::ExcelToPHPObject(46015)->format('Y-m-d'));
        self::assertValue(46015.5, PHPExcel_Shared_Date::PHPToExcel(1766534400 + 43200));
        self::assertValue(46015.0, PHPExcel_Shared_Date::FormattedPHPToExcel(2025, 12, 24));
        $sheet = (new PHPExcel())->getActiveSheet();
        $sheet->setCellValue('A1', 46015)->getStyle('A1')->getNumberFormat()->setFormatCode(PHPExcel_Style_NumberFormat::FORMAT_DATE_DDMMYYYY);
        self::assertValue(true, PHPExcel_Shared_Date::isDateTime($sheet->getCell('A1')));
        self::assertValue('24/12/25', $sheet->getCell('A1')->getFormattedValue());
    }

    public function testAdvancedValueBinder(): void
    {
        $previous = PHPExcel_Cell::getValueBinder();
        PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_AdvancedValueBinder());
        try {
            $sheet = (new PHPExcel())->getActiveSheet();
            foreach ([['10%', 0.1, '0.00%'], ['1/2', 0.5, '??/??'], ['01:30', 0.0625, 'h:mm'], ['2008-12-31', 39813.0, 'yyyy-mm-dd'], ['$12.50', 12.5, '"$"#,##0.00_-']] as $i => [$text, $value, $format]) {
                $address = 'A' . ($i + 1);
                $sheet->setCellValue($address, $text);
                self::assertValue($value, $sheet->getCell($address)->getValue(), $text);
                self::assertValue($format, $sheet->getStyle($address)->getNumberFormat()->getFormatCode(), $text);
            }
            $sheet->setCellValue('B1', 'TRUE');
            self::assertValue(true, $sheet->getCell('B1')->getValue());
        } finally {
            PHPExcel_Cell::setValueBinder($previous);
        }
    }

    public function testReadFilterAndDataOnly(): void
    {
        $file = $this->temporary('filter.xlsx');
        PHPExcel_IOFactory::createWriter(self::sampleWorkbook(), 'Excel2007')->save($file);
        $reader = PHPExcel_IOFactory::createReader('Excel2007');
        $reader->setReadFilter(new class () implements PHPExcel_Reader_IReadFilter {
            public function readCell($column, $row, $worksheetName = '')
            {
                return $row <= 2 && $column === 'A';
            }
        });
        self::assertValue([['Product', null], ['Crème', null], [null, null]], $reader->load($file)->getActiveSheet()->rangeToArray('A1:B3'));
        $reader = PHPExcel_IOFactory::createReader('Excel2007')->setReadDataOnly(true);
        self::assertValue(false, $reader->load($file)->getActiveSheet()->getStyle('A1')->getFont()->getBold());
        self::assertValue(['Umsätze'], $reader->listWorksheetNames($file));
        self::assertValue(6, $reader->listWorksheetInfo($file)[0]['totalRows']);
    }

    public function testReadingAndWritingCsv(): void
    {
        $file = $this->temporary('data.csv');
        file_put_contents($file, "name;amount;note\nCrème;1234.5;\"a;b\"\n007;-3;=1+1\n");
        $sheet = PHPExcel_IOFactory::createReader('CSV')->setDelimiter(';')->load($file)->getActiveSheet();
        self::assertValue([['name', 'amount', 'note'], ['Crème', 1234.5, 'a;b'], ['007', -3, '=1+1']], $sheet->toArray(null, true, false));
        self::assertValue('s', $sheet->getCell('C3')->getDataType(), 'a CSV cell must not become a formula');
        $writer = PHPExcel_IOFactory::createWriter($sheet->getParent(), 'CSV');
        $writer->setDelimiter(';')->setEnclosure('')->setUseBOM(true)->setLineEnding("\r\n");
        $writer->save($file);
        self::assertValue("\xEF\xBB\xBFname;amount;note\r\nCrème;1234.5;a;b\r\n007;-3;=1+1\r\n", file_get_contents($file));
    }

    public function testPictureChartValidationAndConditionalFormat(): void
    {
        $workbook = self::sampleWorkbook();
        $sheet = $workbook->getActiveSheet();
        $png = $this->temporary('dot.png');
        file_put_contents($png, base64_decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC'));
        $picture = new PHPExcel_Worksheet_Drawing();
        $picture->setName('Logo')->setPath($png)->setCoordinates('F2')->setHeight(36)->setWorksheet($sheet);
        $label = [new PHPExcel_Chart_DataSeriesValues('String', 'Umsätze!$D$1', null, 1)];
        $categories = [new PHPExcel_Chart_DataSeriesValues('String', 'Umsätze!$A$2:$A$3', null, 2)];
        $value = [new PHPExcel_Chart_DataSeriesValues('Number', 'Umsätze!$D$2:$D$3', null, 2)];
        $series = new PHPExcel_Chart_DataSeries(PHPExcel_Chart_DataSeries::TYPE_BARCHART, PHPExcel_Chart_DataSeries::GROUPING_CLUSTERED, [0], $label, $categories, $value);
        $chart = new PHPExcel_Chart('g1', new PHPExcel_Chart_Title('Sales'), new PHPExcel_Chart_Legend(), new PHPExcel_Chart_PlotArea(null, [$series]));
        $sheet->addChart($chart->setTopLeftPosition('F5')->setBottomRightPosition('M20'));
        $sheet->getCell('B2')->getDataValidation()->setType('whole')->setOperator('between')->setFormula1('1')->setFormula2('500')->setShowErrorMessage(true);
        $condition = new PHPExcel_Style_Conditional();
        $condition->setConditionType(PHPExcel_Style_Conditional::CONDITION_CELLIS)->setOperatorType(PHPExcel_Style_Conditional::OPERATOR_GREATERTHAN)->addCondition('100');
        $condition->getStyle()->getFont()->getColor()->setARGB(PHPExcel_Style_Color::COLOR_RED);
        $sheet->getStyle('B2:B3')->setConditionalStyles([$condition]);

        $file = $this->temporary('rich.xlsx');
        PHPExcel_IOFactory::createWriter($workbook, 'Excel2007')->setIncludeCharts(true)->save($file);
        $reader = PHPExcel_IOFactory::createReader('Excel2007')->setIncludeCharts(true);
        $s = $reader->load($file)->getActiveSheet();
        self::assertValue(1, count($s->getDrawingCollection()));
        self::assertValue('F2', $s->getDrawingCollection()[0]->getCoordinates());
        self::assertValue(1, $s->getChartCount());
        self::assertValue('500', $s->getCell('B2')->getDataValidation()->getFormula2());
        $rules = $s->getStyle('B3')->getConditionalStyles();
        self::assertValue(['cellIs', 'greaterThan', ['100'], 'FFFF0000'], [$rules[0]->getConditionType(), $rules[0]->getOperatorType(), $rules[0]->getConditions(), $rules[0]->getStyle()->getFont()->getColor()->getARGB()]);
    }

    public function testCopyingSheetsAndDetachedObjects(): void
    {
        $workbook = self::sampleWorkbook();
        $copy = clone $workbook->getActiveSheet();
        $copy->setTitle('Copy')->setCellValue('A1', 'changed');
        $workbook->addSheet($copy);
        self::assertValue(['Umsätze', 'Copy'], $workbook->getSheetNames());
        self::assertValue('Product', $workbook->getSheet(0)->getCell('A1')->getValue());
        $external = new PHPExcel();
        $external->addExternalSheet($workbook->getSheetByName('Umsätze'));
        self::assertValue(true, $external->getSheetByName('Umsätze')->getStyle('A1')->getFont()->getBold());
        $style = new PHPExcel_Style();
        $style->applyFromArray(['font' => ['italic' => true], 'borders' => ['left' => ['style' => 'thick']]]);
        $external->getSheet(0)->duplicateStyle($style, 'A1:B2');
        self::assertValue('thick', $external->getSheet(0)->getStyle('B2')->getBorders()->getLeft()->getBorderStyle());
        $workbook->disconnectWorksheets();
        unset($workbook, $copy, $external);
        gc_collect_cycles();
    }

    public function testReadingHtmlAnd2003Xml(): void
    {
        $html = $this->temporary('table.html');
        file_put_contents($html, '<html><body><table><tr><th>Name</th><td colspan="2"><b>Ñ</b></td></tr><tr><td>1</td><td>=1+1</td><td>x</td></tr></table></body></html>');
        $sheet = PHPExcel_IOFactory::load($html)->getActiveSheet();
        self::assertValue(['Name', 'Ñ', null], $sheet->rangeToArray('A1:C1')[0]);
        self::assertValue('s', $sheet->getCell('B2')->getDataType());
        $xml = $this->temporary('old.xml');
        file_put_contents($xml, '<?xml version="1.0"?><?mso-application progid="Excel.Sheet"?><Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Worksheet ss:Name="One"><Table><Row><Cell><Data ss:Type="Number">5</Data></Cell><Cell ss:Formula="=RC[-1]*2"><Data ss:Type="Number">10</Data></Cell></Row></Table></Worksheet></Workbook>');
        $workbook = PHPExcel_IOFactory::load($xml);
        self::assertValue('One', $workbook->getActiveSheet()->getTitle());
        self::assertValue('=A1*2', $workbook->getActiveSheet()->getCell('B1')->getValue());
        self::assertValue(10.0, $workbook->getActiveSheet()->getCell('B1')->getCalculatedValue());
    }

    public function testWorkingWithoutFiles(): void
    {
        $data = self::sampleWorkbook()->toString('Excel2007');
        self::assertValue('Excel2007', PHPExcel_IOFactory::identifyData($data));
        self::assertValue('Crème', PHPExcel_IOFactory::loadString($data)->getActiveSheet()->getCell('A2')->getValue());
        ob_start();
        PHPExcel_IOFactory::createWriter(self::sampleWorkbook(), 'Excel5')->save('php://output');
        self::assertValue("\xD0\xCF\x11\xE0", substr(ob_get_clean(), 0, 4));
    }
}
