<?php

// Old PHPExcel code works with the same names and gives the same results.

function sampleWorkbook(): PHPExcel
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

test('create, save, read back', function () {
    foreach (['Excel2007' => 'xlsx', 'Excel5' => 'xls'] as $type => $extension) {
        $file = temporary("sales.$extension");
        PHPExcel_IOFactory::createWriter(sampleWorkbook(), $type)->save($file);
        equal($type, PHPExcel_IOFactory::identify($file));
        $workbook = PHPExcel_IOFactory::load($file);
        $sheet = $workbook->getActiveSheet();
        equal('Umsätze', $sheet->getTitle());
        equal('José', $workbook->getProperties()->getCreator());
        equal('Report', $workbook->getProperties()->getCategory());
        equal('=SUM(D2:D3)', $sheet->getCell('D4')->getValue());
        equal(30260.0, $sheet->getCell('D4')->getCalculatedValue());
        equal('30,260.00', $sheet->getCell('D4')->getFormattedValue());
        equal(true, $sheet->getStyle('B1')->getFont()->getBold());
        equal('FF1F4E78', $sheet->getStyle('B1')->getFill()->getStartColor()->getARGB());
        equal('thin', $sheet->getStyle('C1')->getBorders()->getBottom()->getBorderStyle());
        equal(['A6:D6'], array_values($sheet->getMergeCells()));
        equal('A2', $sheet->getFreezePane());
        equal('https://example.com', $sheet->getCell('A2')->getHyperlink()->getUrl());
        equal('please check', $sheet->getComment('B2')->getText()->getPlainText());
        equal(6, $sheet->getHighestRow());
        equal('D', $sheet->getHighestColumn());
    }
});

test('cell values and types', function () {
    $sheet = (new PHPExcel())->getActiveSheet();
    foreach ([['12.5', 12.5, 'n'], ['007', '007', 's'], ['=1+1', '=1+1', 'f'], [true, true, 'b'], [null, null, 'null'], ['#N/A', '#N/A', 'e'], ["two\nlines", "two\nlines", 's']] as [$written, $read, $type]) {
        $sheet->setCellValue('A1', $written);
        equal($read, $sheet->getCell('A1')->getValue());
        equal($type, $sheet->getCell('A1')->getDataType());
    }
    $sheet->setCellValueExplicit('A2', '0532', PHPExcel_Cell_DataType::TYPE_STRING);
    equal('0532', $sheet->getCell('A2')->getValue());
    $sheet->getCell('A3')->setValue('text');
    equal('A3', $sheet->getCell('A3')->getCoordinate());
    equal(false, $sheet->cellExists('Z99'));
    $sheet->getCell('Z99');  // looking does not create a cell
    equal(3, $sheet->getHighestRow());
});

test('long numbers are not damaged', function () {
    // Excel shows 8.69012E+12 with the "General" format; PHPExcel and CSV output give the full number.
    $workbook = new PHPExcel();
    $sheet = $workbook->getActiveSheet();
    $sheet->fromArray([[8690123456789, 1234567.891234, 0.1 + 0.2, true, false]], null, 'A1', true);
    equal('8690123456789', $sheet->getCell('A1')->getFormattedValue());
    equal('1234567.891234', $sheet->getCell('B1')->getFormattedValue());
    equal('0.3', $sheet->getCell('C1')->getFormattedValue());
    equal([8690123456789, 1234567.891234, 0.1 + 0.2, true, false], $sheet->toArray()[0]);
    $writer = new PHPExcel_Writer_CSV($workbook);
    equal("\"8690123456789\",\"1234567.891234\",\"0.3\",\"1\",\"\"\n", $writer->toString());
});

test('toArray, rangeToArray and iterators', function () {
    $sheet = sampleWorkbook()->getActiveSheet();
    equal([['Crème', 120, '45.50', '5,460.00']], $sheet->rangeToArray('A2:D2'));
    equal([2 => ['A' => 'Crème', 'B' => 120, 'C' => 45.5, 'D' => '=B2*C2']], $sheet->rangeToArray('A2:D2', null, false, false, true));
    $names = [];
    foreach ($sheet->getRowIterator(1, 2) as $row) {
        $cells = $row->getCellIterator();
        $cells->setIterateOnlyExistingCells(false);
        foreach ($cells as $column => $cell) {
            $names[] = $column . $row->getRowIndex() . '=' . $cell->getValue();
        }
    }
    equal('A1=Product B1=Quantity C1=Price D1=Amount A2=Crème B2=120 C2=45.5 D2==B2*C2', implode(' ', $names));
    $titles = [];
    foreach ($sheet->getParent()->getWorksheetIterator() as $s) {
        $titles[] = $s->getTitle();
    }
    equal(['Umsätze'], $titles);
});

test('inserting rows and columns', function () {
    $workbook = sampleWorkbook();
    $sheet = $workbook->getActiveSheet();
    $workbook->addNamedRange(new PHPExcel_NamedRange('Quantities', $sheet, 'B2:B3'));
    $sheet->insertNewRowBefore(3, 2);
    equal('=SUM(D2:D5)', $sheet->getCell('D6')->getValue());
    equal(['A8:D8'], array_values($sheet->getMergeCells()));
    equal('B2:B5', $workbook->getNamedRange('Quantities')->getRange());
    $sheet->removeColumn('B');
    equal('Price', $sheet->getCell('B1')->getValue());
    $sheet->removeRow(1);
    equal('Crème', $sheet->getCell('A1')->getValue());
});

test('calling formula functions directly', function () {
    equal(-1037.03208935915, round(PHPExcel_Calculation_Financial::PMT(0.08 / 12, 10, 10000), 11));
    equal(39807.0, PHPExcel_Calculation_DateTime::DATEVALUE('December 25th 2008'));
    equal(true, PHPExcel_Calculation_Functions::IS_NA('#N/A'));
    equal(true, PHPExcel_Calculation_Functions::IS_BLANK(null));
    equal(6.0, PHPExcel_Calculation_MathTrig::SUM([1, 2], 3));
    equal(3.0, PHPExcel_Calculation::getInstance()->calculateFormula('=SUM(1,2)'));
    PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_PHP_NUMERIC);
    try {
        equal(1327968000, PHPExcel_Calculation_DateTime::DATE(2012, 1, 31));
    } finally {
        PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_EXCEL);
    }
});

test('dates', function () {
    equal(1766534400, PHPExcel_Shared_Date::ExcelToPHP(46015));
    equal('2025-12-24', PHPExcel_Shared_Date::ExcelToPHPObject(46015)->format('Y-m-d'));
    equal(46015.5, PHPExcel_Shared_Date::PHPToExcel(1766534400 + 43200));
    equal(46015.0, PHPExcel_Shared_Date::FormattedPHPToExcel(2025, 12, 24));
    $sheet = (new PHPExcel())->getActiveSheet();
    $sheet->setCellValue('A1', 46015)->getStyle('A1')->getNumberFormat()->setFormatCode(PHPExcel_Style_NumberFormat::FORMAT_DATE_DDMMYYYY);
    equal(true, PHPExcel_Shared_Date::isDateTime($sheet->getCell('A1')));
    equal('24/12/25', $sheet->getCell('A1')->getFormattedValue());
});

test('advanced value binder', function () {
    $previous = PHPExcel_Cell::getValueBinder();
    PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_AdvancedValueBinder());
    try {
        $sheet = (new PHPExcel())->getActiveSheet();
        foreach ([['10%', 0.1, '0.00%'], ['1/2', 0.5, '??/??'], ['01:30', 0.0625, 'h:mm'], ['2008-12-31', 39813.0, 'yyyy-mm-dd'], ['$12.50', 12.5, '"$"#,##0.00_-']] as $i => [$text, $value, $format]) {
            $address = 'A' . ($i + 1);
            $sheet->setCellValue($address, $text);
            equal($value, $sheet->getCell($address)->getValue(), $text);
            equal($format, $sheet->getStyle($address)->getNumberFormat()->getFormatCode(), $text);
        }
        $sheet->setCellValue('B1', 'TRUE');
        equal(true, $sheet->getCell('B1')->getValue());
    } finally {
        PHPExcel_Cell::setValueBinder($previous);
    }
});

test('read filter and data only', function () {
    $file = temporary('filter.xlsx');
    PHPExcel_IOFactory::createWriter(sampleWorkbook(), 'Excel2007')->save($file);
    $reader = PHPExcel_IOFactory::createReader('Excel2007');
    $reader->setReadFilter(new class() implements PHPExcel_Reader_IReadFilter {
        public function readCell($column, $row, $worksheetName = '')
        {
            return $row <= 2 && $column === 'A';
        }
    });
    equal([['Product', null], ['Crème', null], [null, null]], $reader->load($file)->getActiveSheet()->rangeToArray('A1:B3'));
    $reader = PHPExcel_IOFactory::createReader('Excel2007')->setReadDataOnly(true);
    equal(false, $reader->load($file)->getActiveSheet()->getStyle('A1')->getFont()->getBold());
    equal(['Umsätze'], $reader->listWorksheetNames($file));
    equal(6, $reader->listWorksheetInfo($file)[0]['totalRows']);
});

test('reading and writing CSV', function () {
    $file = temporary('data.csv');
    file_put_contents($file, "name;amount;note\nCrème;1234.5;\"a;b\"\n007;-3;=1+1\n");
    $sheet = PHPExcel_IOFactory::createReader('CSV')->setDelimiter(';')->load($file)->getActiveSheet();
    equal([['name', 'amount', 'note'], ['Crème', 1234.5, 'a;b'], ['007', -3, '=1+1']], $sheet->toArray(null, true, false));
    equal('s', $sheet->getCell('C3')->getDataType(), 'a CSV cell must not become a formula');
    $writer = PHPExcel_IOFactory::createWriter($sheet->getParent(), 'CSV');
    $writer->setDelimiter(';')->setEnclosure('')->setUseBOM(true)->setLineEnding("\r\n");
    $writer->save($file);
    equal("\xEF\xBB\xBFname;amount;note\r\nCrème;1234.5;a;b\r\n007;-3;=1+1\r\n", file_get_contents($file));
});

test('picture, chart, validation and conditional format', function () {
    $workbook = sampleWorkbook();
    $sheet = $workbook->getActiveSheet();
    $png = temporary('dot.png');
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

    $file = temporary('rich.xlsx');
    PHPExcel_IOFactory::createWriter($workbook, 'Excel2007')->setIncludeCharts(true)->save($file);
    $reader = PHPExcel_IOFactory::createReader('Excel2007')->setIncludeCharts(true);
    $s = $reader->load($file)->getActiveSheet();
    equal(1, count($s->getDrawingCollection()));
    equal('F2', $s->getDrawingCollection()[0]->getCoordinates());
    equal(1, $s->getChartCount());
    equal('500', $s->getCell('B2')->getDataValidation()->getFormula2());
    $rules = $s->getStyle('B3')->getConditionalStyles();
    equal(['cellIs', 'greaterThan', ['100'], 'FFFF0000'], [$rules[0]->getConditionType(), $rules[0]->getOperatorType(), $rules[0]->getConditions(), $rules[0]->getStyle()->getFont()->getColor()->getARGB()]);
});

test('copying sheets and detached objects', function () {
    $workbook = sampleWorkbook();
    $copy = clone $workbook->getActiveSheet();
    $copy->setTitle('Copy')->setCellValue('A1', 'changed');
    $workbook->addSheet($copy);
    equal(['Umsätze', 'Copy'], $workbook->getSheetNames());
    equal('Product', $workbook->getSheet(0)->getCell('A1')->getValue());
    $external = new PHPExcel();
    $external->addExternalSheet($workbook->getSheetByName('Umsätze'));
    equal(true, $external->getSheetByName('Umsätze')->getStyle('A1')->getFont()->getBold());
    $style = new PHPExcel_Style();
    $style->applyFromArray(['font' => ['italic' => true], 'borders' => ['left' => ['style' => 'thick']]]);
    $external->getSheet(0)->duplicateStyle($style, 'A1:B2');
    equal('thick', $external->getSheet(0)->getStyle('B2')->getBorders()->getLeft()->getBorderStyle());
    $workbook->disconnectWorksheets();
    unset($workbook, $copy, $external);
    gc_collect_cycles();
});

test('reading HTML and 2003 XML', function () {
    $html = temporary('table.html');
    file_put_contents($html, '<html><body><table><tr><th>Name</th><td colspan="2"><b>Ñ</b></td></tr><tr><td>1</td><td>=1+1</td><td>x</td></tr></table></body></html>');
    $sheet = PHPExcel_IOFactory::load($html)->getActiveSheet();
    equal(['Name', 'Ñ', null], $sheet->rangeToArray('A1:C1')[0]);
    equal('s', $sheet->getCell('B2')->getDataType());
    $xml = temporary('old.xml');
    file_put_contents($xml, '<?xml version="1.0"?><?mso-application progid="Excel.Sheet"?><Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Worksheet ss:Name="One"><Table><Row><Cell><Data ss:Type="Number">5</Data></Cell><Cell ss:Formula="=RC[-1]*2"><Data ss:Type="Number">10</Data></Cell></Row></Table></Worksheet></Workbook>');
    $workbook = PHPExcel_IOFactory::load($xml);
    equal('One', $workbook->getActiveSheet()->getTitle());
    equal('=A1*2', $workbook->getActiveSheet()->getCell('B1')->getValue());
    equal(10.0, $workbook->getActiveSheet()->getCell('B1')->getCalculatedValue());
});

test('working without files', function () {
    $data = sampleWorkbook()->toString('Excel2007');
    equal('Excel2007', PHPExcel_IOFactory::identifyData($data));
    equal('Crème', PHPExcel_IOFactory::loadString($data)->getActiveSheet()->getCell('A2')->getValue());
    ob_start();
    PHPExcel_IOFactory::createWriter(sampleWorkbook(), 'Excel5')->save('php://output');
    equal("\xD0\xCF\x11\xE0", substr(ob_get_clean(), 0, 4));
});
