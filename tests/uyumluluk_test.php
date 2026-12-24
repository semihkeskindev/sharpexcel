<?php

// Eski PHPExcel kodunun aynı adlarla ve aynı sonuçlarla çalıştığı.

function ornekKitap(): PHPExcel
{
    $kitap = new PHPExcel();
    $kitap->getProperties()->setCreator('Ayşe')->setTitle('Satış')->setCategory('Rapor');
    $sayfa = $kitap->setActiveSheetIndex(0);
    $sayfa->setTitle('Satışlar')
        ->setCellValue('A1', 'Ürün')->setCellValue('B1', 'Adet')->setCellValue('C1', 'Fiyat')->setCellValue('D1', 'Tutar');
    $sayfa->fromArray([['Çay', 120, 45.5, '=B2*C2'], ['Fındık', 80, 310, '=B3*C3']], null, 'A2');
    $sayfa->setCellValueByColumnAndRow(0, 4, 'Toplam')->setCellValue('D4', '=SUM(D2:D3)');
    $sayfa->getStyle('A1:D1')->applyFromArray([
        'font' => ['bold' => true, 'color' => ['rgb' => 'FFFFFF']],
        'fill' => ['type' => PHPExcel_Style_Fill::FILL_SOLID, 'startcolor' => ['rgb' => '1F4E78']],
        'borders' => ['allborders' => ['style' => PHPExcel_Style_Border::BORDER_THIN]],
        'alignment' => ['horizontal' => PHPExcel_Style_Alignment::HORIZONTAL_CENTER],
    ]);
    $sayfa->getStyle('C2:D4')->getNumberFormat()->setFormatCode(PHPExcel_Style_NumberFormat::FORMAT_NUMBER_COMMA_SEPARATED1);
    $sayfa->getColumnDimension('A')->setWidth(18);
    $sayfa->getRowDimension(1)->setRowHeight(24);
    $sayfa->mergeCells('A6:D6')->setCellValue('A6', 'Not');
    $sayfa->freezePane('A2');
    $sayfa->getCell('A2')->getHyperlink()->setUrl('https://ornek.com')->setTooltip('ipucu');
    $sayfa->getComment('B2')->setAuthor('Ali')->getText()->createTextRun('kontrol et');

    return $kitap;
}

test('oluştur, kaydet, yeniden oku', function () {
    foreach (['Excel2007' => 'xlsx', 'Excel5' => 'xls'] as $tur => $uzanti) {
        $dosya = gecici("satis.$uzanti");
        PHPExcel_IOFactory::createWriter(ornekKitap(), $tur)->save($dosya);
        esit($tur, PHPExcel_IOFactory::identify($dosya));
        $kitap = PHPExcel_IOFactory::load($dosya);
        $sayfa = $kitap->getActiveSheet();
        esit('Satışlar', $sayfa->getTitle());
        esit('Ayşe', $kitap->getProperties()->getCreator());
        esit('Rapor', $kitap->getProperties()->getCategory());
        esit('=SUM(D2:D3)', $sayfa->getCell('D4')->getValue());
        esit(30260.0, $sayfa->getCell('D4')->getCalculatedValue());
        esit('30,260.00', $sayfa->getCell('D4')->getFormattedValue());
        esit(true, $sayfa->getStyle('B1')->getFont()->getBold());
        esit('FF1F4E78', $sayfa->getStyle('B1')->getFill()->getStartColor()->getARGB());
        esit('thin', $sayfa->getStyle('C1')->getBorders()->getBottom()->getBorderStyle());
        esit(['A6:D6'], array_values($sayfa->getMergeCells()));
        esit('A2', $sayfa->getFreezePane());
        esit('https://ornek.com', $sayfa->getCell('A2')->getHyperlink()->getUrl());
        esit('kontrol et', $sayfa->getComment('B2')->getText()->getPlainText());
        esit(6, $sayfa->getHighestRow());
        esit('D', $sayfa->getHighestColumn());
    }
});

test('hücre değerleri ve türleri', function () {
    $sayfa = (new PHPExcel())->getActiveSheet();
    foreach ([['12.5', 12.5, 'n'], ['007', '007', 's'], ['=1+1', '=1+1', 'f'], [true, true, 'b'], [null, null, 'null'], ['#N/A', '#N/A', 'e'], ["çok\nsatır", "çok\nsatır", 's']] as [$yazilan, $okunan, $tur]) {
        $sayfa->setCellValue('A1', $yazilan);
        esit($okunan, $sayfa->getCell('A1')->getValue());
        esit($tur, $sayfa->getCell('A1')->getDataType());
    }
    $sayfa->setCellValueExplicit('A2', '0532', PHPExcel_Cell_DataType::TYPE_STRING);
    esit('0532', $sayfa->getCell('A2')->getValue());
    $sayfa->getCell('A3')->setValue('metin');
    esit('A3', $sayfa->getCell('A3')->getCoordinate());
    esit(false, $sayfa->cellExists('Z99'));
    $sayfa->getCell('Z99');  // bakmak hücre oluşturmaz
    esit(3, $sayfa->getHighestRow());
});

test('uzun numaralar bozulmaz', function () {
    // Excel "General" biçimde 8.69012E+12 gösterir; PHPExcel ve CSV çıktısı tam sayıyı verir.
    $kitap = new PHPExcel();
    $sayfa = $kitap->getActiveSheet();
    $sayfa->fromArray([[8690123456789, 1234567.891234, 0.1 + 0.2, true, false]], null, 'A1', true);
    esit('8690123456789', $sayfa->getCell('A1')->getFormattedValue());
    esit('1234567.891234', $sayfa->getCell('B1')->getFormattedValue());
    esit('0.3', $sayfa->getCell('C1')->getFormattedValue());
    esit([8690123456789, 1234567.891234, 0.1 + 0.2, true, false], $sayfa->toArray()[0]);
    $yazici = new PHPExcel_Writer_CSV($kitap);
    esit("\"8690123456789\",\"1234567.891234\",\"0.3\",\"1\",\"\"\n", $yazici->toString());
});

test('toArray, rangeToArray ve yineleyiciler', function () {
    $sayfa = ornekKitap()->getActiveSheet();
    esit([['Çay', 120, '45.50', '5,460.00']], $sayfa->rangeToArray('A2:D2'));
    esit([2 => ['A' => 'Çay', 'B' => 120, 'C' => 45.5, 'D' => '=B2*C2']], $sayfa->rangeToArray('A2:D2', null, false, false, true));
    $adlar = [];
    foreach ($sayfa->getRowIterator(1, 2) as $satir) {
        $hucreler = $satir->getCellIterator();
        $hucreler->setIterateOnlyExistingCells(false);
        foreach ($hucreler as $sutun => $hucre) {
            $adlar[] = $sutun . $satir->getRowIndex() . '=' . $hucre->getValue();
        }
    }
    esit('A1=Ürün B1=Adet C1=Fiyat D1=Tutar A2=Çay B2=120 C2=45.5 D2==B2*C2', implode(' ', $adlar));
    $basliklar = [];
    foreach ($sayfa->getParent()->getWorksheetIterator() as $s) {
        $basliklar[] = $s->getTitle();
    }
    esit(['Satışlar'], $basliklar);
});

test('satır ve sütun ekleme', function () {
    $kitap = ornekKitap();
    $sayfa = $kitap->getActiveSheet();
    $kitap->addNamedRange(new PHPExcel_NamedRange('Adetler', $sayfa, 'B2:B3'));
    $sayfa->insertNewRowBefore(3, 2);
    esit('=SUM(D2:D5)', $sayfa->getCell('D6')->getValue());
    esit(['A8:D8'], array_values($sayfa->getMergeCells()));
    esit('B2:B5', $kitap->getNamedRange('Adetler')->getRange());
    $sayfa->removeColumn('B');
    esit('Fiyat', $sayfa->getCell('B1')->getValue());
    $sayfa->removeRow(1);
    esit('Çay', $sayfa->getCell('A1')->getValue());
});

test('formül işlevleri doğrudan', function () {
    esit(-1037.03208935915, round(PHPExcel_Calculation_Financial::PMT(0.08 / 12, 10, 10000), 11));
    esit(39807.0, PHPExcel_Calculation_DateTime::DATEVALUE('December 25th 2008'));
    esit(true, PHPExcel_Calculation_Functions::IS_NA('#N/A'));
    esit(true, PHPExcel_Calculation_Functions::IS_BLANK(null));
    esit(6.0, PHPExcel_Calculation_MathTrig::SUM([1, 2], 3));
    esit(3.0, PHPExcel_Calculation::getInstance()->calculateFormula('=SUM(1,2)'));
    PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_PHP_NUMERIC);
    try {
        esit(1327968000, PHPExcel_Calculation_DateTime::DATE(2012, 1, 31));
    } finally {
        PHPExcel_Calculation_Functions::setReturnDateType(PHPExcel_Calculation_Functions::RETURNDATE_EXCEL);
    }
});

test('tarihler', function () {
    esit(1766534400, PHPExcel_Shared_Date::ExcelToPHP(46015));
    esit('2025-12-24', PHPExcel_Shared_Date::ExcelToPHPObject(46015)->format('Y-m-d'));
    esit(46015.5, PHPExcel_Shared_Date::PHPToExcel(1766534400 + 43200));
    esit(46015.0, PHPExcel_Shared_Date::FormattedPHPToExcel(2025, 12, 24));
    $sayfa = (new PHPExcel())->getActiveSheet();
    $sayfa->setCellValue('A1', 46015)->getStyle('A1')->getNumberFormat()->setFormatCode(PHPExcel_Style_NumberFormat::FORMAT_DATE_DDMMYYYY);
    esit(true, PHPExcel_Shared_Date::isDateTime($sayfa->getCell('A1')));
    esit('24/12/25', $sayfa->getCell('A1')->getFormattedValue());
});

test('gelişmiş değer bağlayıcı', function () {
    $eski = PHPExcel_Cell::getValueBinder();
    PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_AdvancedValueBinder());
    try {
        $sayfa = (new PHPExcel())->getActiveSheet();
        foreach ([['10%', 0.1, '0.00%'], ['1/2', 0.5, '??/??'], ['01:30', 0.0625, 'h:mm'], ['2008-12-31', 39813.0, 'yyyy-mm-dd'], ['$12.50', 12.5, '"$"#,##0.00_-']] as $i => [$metin, $deger, $bicim]) {
            $adres = 'A' . ($i + 1);
            $sayfa->setCellValue($adres, $metin);
            esit($deger, $sayfa->getCell($adres)->getValue(), $metin);
            esit($bicim, $sayfa->getStyle($adres)->getNumberFormat()->getFormatCode(), $metin);
        }
        $sayfa->setCellValue('B1', 'TRUE');
        esit(true, $sayfa->getCell('B1')->getValue());
    } finally {
        PHPExcel_Cell::setValueBinder($eski);
    }
});

test('okuma süzgeci ve yalnızca veri', function () {
    $dosya = gecici('suzgec.xlsx');
    PHPExcel_IOFactory::createWriter(ornekKitap(), 'Excel2007')->save($dosya);
    $okuyucu = PHPExcel_IOFactory::createReader('Excel2007');
    $okuyucu->setReadFilter(new class() implements PHPExcel_Reader_IReadFilter {
        public function readCell($column, $row, $worksheetName = '')
        {
            return $row <= 2 && $column === 'A';
        }
    });
    esit([['Ürün', null], ['Çay', null], [null, null]], $okuyucu->load($dosya)->getActiveSheet()->rangeToArray('A1:B3'));
    $okuyucu = PHPExcel_IOFactory::createReader('Excel2007')->setReadDataOnly(true);
    esit(false, $okuyucu->load($dosya)->getActiveSheet()->getStyle('A1')->getFont()->getBold());
    esit(['Satışlar'], $okuyucu->listWorksheetNames($dosya));
    esit(6, $okuyucu->listWorksheetInfo($dosya)[0]['totalRows']);
});

test('CSV okuma ve yazma', function () {
    $dosya = gecici('veri.csv');
    file_put_contents($dosya, "ad;tutar;not\nÇay;1234.5;\"a;b\"\n007;-3;=1+1\n");
    $sayfa = PHPExcel_IOFactory::createReader('CSV')->setDelimiter(';')->load($dosya)->getActiveSheet();
    esit([['ad', 'tutar', 'not'], ['Çay', 1234.5, 'a;b'], ['007', -3, '=1+1']], $sayfa->toArray(null, true, false));
    esit('s', $sayfa->getCell('C3')->getDataType(), 'CSV hücresi formül olmamalı');
    $yazici = PHPExcel_IOFactory::createWriter($sayfa->getParent(), 'CSV');
    $yazici->setDelimiter(';')->setEnclosure('')->setUseBOM(true)->setLineEnding("\r\n");
    $yazici->save($dosya);
    esit("\xEF\xBB\xBFad;tutar;not\r\nÇay;1234.5;a;b\r\n007;-3;=1+1\r\n", file_get_contents($dosya));
});

test('resim, grafik, doğrulama ve koşullu biçim', function () {
    $kitap = ornekKitap();
    $sayfa = $kitap->getActiveSheet();
    $png = gecici('nokta.png');
    file_put_contents($png, base64_decode('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC'));
    $resim = new PHPExcel_Worksheet_Drawing();
    $resim->setName('Logo')->setPath($png)->setCoordinates('F2')->setHeight(36)->setWorksheet($sayfa);
    $etiket = [new PHPExcel_Chart_DataSeriesValues('String', 'Satışlar!$D$1', null, 1)];
    $eksen = [new PHPExcel_Chart_DataSeriesValues('String', 'Satışlar!$A$2:$A$3', null, 2)];
    $deger = [new PHPExcel_Chart_DataSeriesValues('Number', 'Satışlar!$D$2:$D$3', null, 2)];
    $seri = new PHPExcel_Chart_DataSeries(PHPExcel_Chart_DataSeries::TYPE_BARCHART, PHPExcel_Chart_DataSeries::GROUPING_CLUSTERED, [0], $etiket, $eksen, $deger);
    $grafik = new PHPExcel_Chart('g1', new PHPExcel_Chart_Title('Satış'), new PHPExcel_Chart_Legend(), new PHPExcel_Chart_PlotArea(null, [$seri]));
    $sayfa->addChart($grafik->setTopLeftPosition('F5')->setBottomRightPosition('M20'));
    $sayfa->getCell('B2')->getDataValidation()->setType('whole')->setOperator('between')->setFormula1('1')->setFormula2('500')->setShowErrorMessage(true);
    $kosul = new PHPExcel_Style_Conditional();
    $kosul->setConditionType(PHPExcel_Style_Conditional::CONDITION_CELLIS)->setOperatorType(PHPExcel_Style_Conditional::OPERATOR_GREATERTHAN)->addCondition('100');
    $kosul->getStyle()->getFont()->getColor()->setARGB(PHPExcel_Style_Color::COLOR_RED);
    $sayfa->getStyle('B2:B3')->setConditionalStyles([$kosul]);

    $dosya = gecici('zengin.xlsx');
    PHPExcel_IOFactory::createWriter($kitap, 'Excel2007')->setIncludeCharts(true)->save($dosya);
    $okuyucu = PHPExcel_IOFactory::createReader('Excel2007')->setIncludeCharts(true);
    $s = $okuyucu->load($dosya)->getActiveSheet();
    esit(1, count($s->getDrawingCollection()));
    esit('F2', $s->getDrawingCollection()[0]->getCoordinates());
    esit(1, $s->getChartCount());
    esit('500', $s->getCell('B2')->getDataValidation()->getFormula2());
    $kurallar = $s->getStyle('B3')->getConditionalStyles();
    esit(['cellIs', 'greaterThan', ['100'], 'FFFF0000'], [$kurallar[0]->getConditionType(), $kurallar[0]->getOperatorType(), $kurallar[0]->getConditions(), $kurallar[0]->getStyle()->getFont()->getColor()->getARGB()]);
});

test('sayfa kopyalama ve ayrık nesneler', function () {
    $kitap = ornekKitap();
    $kopya = clone $kitap->getActiveSheet();
    $kopya->setTitle('Kopya')->setCellValue('A1', 'değişti');
    $kitap->addSheet($kopya);
    esit(['Satışlar', 'Kopya'], $kitap->getSheetNames());
    esit('Ürün', $kitap->getSheet(0)->getCell('A1')->getValue());
    $dis = new PHPExcel();
    $dis->addExternalSheet($kitap->getSheetByName('Satışlar'));
    esit(true, $dis->getSheetByName('Satışlar')->getStyle('A1')->getFont()->getBold());
    $stil = new PHPExcel_Style();
    $stil->applyFromArray(['font' => ['italic' => true], 'borders' => ['left' => ['style' => 'thick']]]);
    $dis->getSheet(0)->duplicateStyle($stil, 'A1:B2');
    esit('thick', $dis->getSheet(0)->getStyle('B2')->getBorders()->getLeft()->getBorderStyle());
    $kitap->disconnectWorksheets();
    unset($kitap, $kopya, $dis);
    gc_collect_cycles();
});

test('HTML ve 2003 XML okuma', function () {
    $html = gecici('sharpexcel.html');
    file_put_contents($html, '<html><body><table><tr><th>Ad</th><td colspan="2"><b>Ğ</b></td></tr><tr><td>1</td><td>=1+1</td><td>x</td></tr></table></body></html>');
    $sayfa = PHPExcel_IOFactory::load($html)->getActiveSheet();
    esit(['Ad', 'Ğ', null], $sayfa->rangeToArray('A1:C1')[0]);
    esit('s', $sayfa->getCell('B2')->getDataType());
    $xml = gecici('eski.xml');
    file_put_contents($xml, '<?xml version="1.0"?><?mso-application progid="Excel.Sheet"?><Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Worksheet ss:Name="Bir"><Table><Row><Cell><Data ss:Type="Number">5</Data></Cell><Cell ss:Formula="=RC[-1]*2"><Data ss:Type="Number">10</Data></Cell></Row></Table></Worksheet></Workbook>');
    $kitap = PHPExcel_IOFactory::load($xml);
    esit('Bir', $kitap->getActiveSheet()->getTitle());
    esit('=A1*2', $kitap->getActiveSheet()->getCell('B1')->getValue());
    esit(10.0, $kitap->getActiveSheet()->getCell('B1')->getCalculatedValue());
});

test('dosyasız çalışma', function () {
    $veri = ornekKitap()->toString('Excel2007');
    esit('Excel2007', PHPExcel_IOFactory::identifyData($veri));
    esit('Çay', PHPExcel_IOFactory::loadString($veri)->getActiveSheet()->getCell('A2')->getValue());
    ob_start();
    PHPExcel_IOFactory::createWriter(ornekKitap(), 'Excel5')->save('php://output');
    esit("\xD0\xCF\x11\xE0", substr(ob_get_clean(), 0, 4));
});
