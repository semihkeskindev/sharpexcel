<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Cell_DefaultValueBinder;
use PHPExcel_IOFactory;
use PHPExcel_Reader_CSV;
use PHPExcel_Reader_DefaultReadFilter;
use PHPExcel_Reader_Excel2003XML;
use PHPExcel_Reader_Excel2007;
use PHPExcel_Reader_Excel5;
use PHPExcel_Reader_Exception;
use PHPExcel_Reader_HTML;
use PHPExcel_Reader_IReadFilter;
use PHPExcel_Reader_OOCalc;
use SharpExcel\Tests\TestCase;

final class ReaderTest extends TestCase
{
    private function file(string $name, string $data): string
    {
        file_put_contents($path = $this->temporary($name), $data);

        return $path;
    }

    /** A workbook with the sheets "First" and "Second", written with the given writer. */
    private function book(string $type, string $name): string
    {
        $excel = new PHPExcel();
        $excel->getActiveSheet()->setTitle('First')->fromArray([['Name', 'Price'], ['Apple', 1.5], ['Pear', 2]]);
        $excel->getActiveSheet()->getStyle('A1:B1')->getFont()->setBold(true);
        $excel->createSheet()->setTitle('Second')->fromArray([['x', 'y', 'z'], ['x', 'y', 'last']]);
        PHPExcel_IOFactory::createWriter($excel, $type)->save($path = $this->temporary($name));

        return $path;
    }

    public function testOptions(): void
    {
        $reader = new PHPExcel_Reader_Excel2007();
        self::assertSame([false, false, null], [$reader->getReadDataOnly(), $reader->getIncludeCharts(), $reader->getLoadSheetsOnly()]);
        self::assertInstanceOf(PHPExcel_Reader_DefaultReadFilter::class, $reader->getReadFilter());
        self::assertSame($reader, $reader->setReadDataOnly(true)->setIncludeCharts(true)->setLoadSheetsOnly('Second'));
        self::assertSame([true, true, ['Second']], [$reader->getReadDataOnly(), $reader->getIncludeCharts(), $reader->getLoadSheetsOnly()]);
        self::assertSame(['First', 'Second'], $reader->setLoadSheetsOnly(['First', 'Second'])->getLoadSheetsOnly());
        self::assertNull($reader->setLoadAllSheets()->getLoadSheetsOnly());
        self::assertNull($reader->setLoadSheetsOnly(null)->getLoadSheetsOnly());
        self::assertSame($reader, $reader->setReadFilter($filter = new PHPExcel_Reader_DefaultReadFilter()));
        self::assertSame($filter, $reader->getReadFilter());
        self::assertTrue($filter->readCell('A', 1));
    }

    public function testWorkbookFormats(): void
    {
        $this->checkFormat('Excel2007', PHPExcel_Reader_Excel2007::class);
        $this->checkFormat('Excel5', PHPExcel_Reader_Excel5::class);
    }

    private function checkFormat(string $type, string $class): void
    {
        $file = $this->book($type, 'book.bin');
        $reader = new $class();
        self::assertTrue($reader->canRead($file));
        self::assertSame(['First', 'Second'], $reader->listWorksheetNames($file));
        $info = $reader->listWorksheetInfo($file);
        self::assertLike(['First', 'B', 1, 3, 2], [$info[0]['worksheetName'], $info[0]['lastColumnLetter'], $info[0]['lastColumnIndex'], $info[0]['totalRows'], $info[0]['totalColumns']]);
        self::assertSame(['Second', 'C'], [$info[1]['worksheetName'], $info[1]['lastColumnLetter']]);

        $excel = $reader->load($file);
        self::assertLike([['Name', 'Price'], ['Apple', 1.5], ['Pear', 2]], $excel->getSheet(0)->toArray());
        self::assertTrue($excel->getSheet(0)->getStyle('A1')->getFont()->getBold());

        $excel = $reader->setLoadSheetsOnly('Second')->load($file);
        self::assertSame(['Second'], $excel->getSheetNames());
        self::assertSame('last', $excel->getActiveSheet()->getCell('C2')->getValue());

        $reader->setLoadAllSheets()->setReadFilter(new class () implements PHPExcel_Reader_IReadFilter {
            public function readCell($column, $row, $worksheetName = '')
            {
                return $row > 1 && $column === 'A' && $worksheetName === 'First';
            }
        });
        $excel = $reader->load($file);
        self::assertSame(['Apple', 'Pear'], [$excel->getSheet(0)->getCell('A2')->getValue(), $excel->getSheet(0)->getCell('A3')->getValue()]);
        self::assertSame([false, false, false], [$excel->getSheet(0)->cellExists('A1'), $excel->getSheet(0)->cellExists('B2'), $excel->getSheet(1)->cellExists('C2')]);
    }

    public function testValuesOnly(): void
    {
        foreach (['Excel2007', 'Excel5'] as $type) {
            $excel = PHPExcel_IOFactory::createReader($type)->setReadDataOnly(true)->load($this->book($type, 'values.bin'));
            self::assertFalse($excel->getSheet(0)->getStyle('A1')->getFont()->getBold(), $type);
            self::assertLike(1.5, $excel->getSheet(0)->getCell('B2')->getValue());
        }
    }

    public function testMissingFiles(): void
    {
        foreach ([PHPExcel_Reader_Excel2007::class, PHPExcel_Reader_Excel5::class, PHPExcel_Reader_OOCalc::class, PHPExcel_Reader_CSV::class, PHPExcel_Reader_Excel2003XML::class] as $class) {
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($class) {
                (new $class())->load($this->directory() . '/missing');
            }, 'Could not open', $class);
        }
        self::assertThrows(PHPExcel_Reader_Exception::class, function () {
            (new PHPExcel_Reader_Excel2007())->canRead($this->directory() . '/missing');
        }, 'for reading! File does not exist.');
    }

    public function testOpenDocument(): void
    {
        $file = $this->book('OpenDocument', 'book.ods');
        $reader = new PHPExcel_Reader_OOCalc();
        self::assertTrue($reader->canRead($file));
        self::assertSame(['First', 'Second'], $reader->listWorksheetNames($file));
        self::assertLike([['Name', 'Price'], ['Apple', 1.5], ['Pear', 2]], $reader->load($file)->getSheet(0)->toArray());
        $existing = new PHPExcel();
        $existing->getActiveSheet()->setCellValue('A2', 'old')->setCellValue('D1', 'stays');
        $reader->loadIntoExisting($file, $existing);
        self::assertSame(['Apple', 'stays', 'last'], [$existing->getSheet(0)->getCell('A2')->getValue(), $existing->getSheet(0)->getCell('D1')->getValue(), $existing->getSheet(1)->getCell('C2')->getValue()]);
    }

    public function testCsvOptions(): void
    {
        $reader = new PHPExcel_Reader_CSV();
        self::assertSame(['UTF-8', ',', '"', 0, false], [$reader->getInputEncoding(), $reader->getDelimiter(), $reader->getEnclosure(), $reader->getSheetIndex(), $reader->getContiguous()]);
        $reader->setInputEncoding('CP1252')->setDelimiter(';')->setEnclosure("'")->setSheetIndex(1)->setContiguous(true);
        self::assertSame(['CP1252', ';', "'", 1, true], [$reader->getInputEncoding(), $reader->getDelimiter(), $reader->getEnclosure(), $reader->getSheetIndex(), $reader->getContiguous()]);
        self::assertSame('"', $reader->setEnclosure('')->getEnclosure());
    }

    public function testCsv(): void
    {
        $file = $this->file('a.csv', "Name;Price\r\nCaf\xE9;1.5\r\n'a;b';2\r\n");
        $reader = (new PHPExcel_Reader_CSV())->setDelimiter(';')->setEnclosure("'")->setInputEncoding('CP1252');
        self::assertTrue($reader->canRead($file));
        self::assertLike([['Name', 'Price'], ['Café', 1.5], ['a;b', 2]], $reader->load($file)->getActiveSheet()->toArray());
        $info = $reader->listWorksheetInfo($file);
        self::assertLike(['Worksheet', 'B', 3, 2], [$info[0]['worksheetName'], $info[0]['lastColumnLetter'], $info[0]['totalRows'], $info[0]['totalColumns']]);

        $file = $this->file('b.csv', "\xEF\xBB\xBFä,TRUE,\"line 1\nline 2\"\n");
        self::assertLike(['ä', 'TRUE', "line 1\nline 2"], (new PHPExcel_Reader_CSV())->load($file)->getActiveSheet()->toArray(null, true, false)[0]);
    }

    public function testCsvIntoExistingWorkbook(): void
    {
        $excel = new PHPExcel();
        $reader = (new PHPExcel_Reader_CSV())->setSheetIndex(1);
        $reader->loadIntoExisting($this->file('1.csv', "a,1\nb,2\n"), $excel);
        self::assertLike([2, [['a', 1], ['b', 2]]], [$excel->getSheetCount(), $excel->getSheet(1)->toArray()]);
        $reader->setContiguous(true);
        $reader->loadIntoExisting($this->file('2.csv', "c,3\nd,4\n"), $excel);
        $reader->loadIntoExisting($this->file('3.csv', "e,5\n"), $excel);
        self::assertLike(['c', 'd', 'e'], [$excel->getSheet(1)->getCell('A2')->getValue(), $excel->getSheet(1)->getCell('A3')->getValue(), $excel->getSheet(1)->getCell('A4')->getValue()]);
        $reader->setContiguous(false)->loadIntoExisting($this->file('4.csv', "first\n"), $excel);
        self::assertSame('first', $excel->getSheet(1)->getCell('A1')->getValue());
    }

    public function testCsvWithValueBinder(): void
    {
        \PHPExcel_Cell::setValueBinder(new class () extends PHPExcel_Cell_DefaultValueBinder {
            public function bindValue(\PHPExcel_Cell $cell, $value = null)
            {
                if ($value === 'yes') {
                    $cell->setValueExplicit(true, \PHPExcel_Cell_DataType::TYPE_BOOL);

                    return true;
                }

                return parent::bindValue($cell, $value);
            }
        });
        try {
            $sheet = (new PHPExcel_Reader_CSV())->load($this->file('binder.csv', "yes,no,5\n"))->getActiveSheet();
            self::assertLike([true, 'no', 5], [$sheet->getCell('A1')->getValue(), $sheet->getCell('B1')->getValue(), $sheet->getCell('C1')->getValue()]);
        } finally {
            \PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_DefaultValueBinder());
        }
    }

    public function testExcel2003Xml(): void
    {
        $file = $this->file(
            'book.xml',
            <<<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<?mso-application progid="Excel.Sheet"?>
<Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:o="urn:schemas-microsoft-com:office:office" xmlns:x="urn:schemas-microsoft-com:office:excel" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet" xmlns:html="http://www.w3.org/TR/REC-html40">
 <Styles>
  <Style ss:ID="Default" ss:Name="Normal"><Alignment ss:Vertical="Bottom"/><Font ss:FontName="Arial" ss:Size="10"/></Style>
  <Style ss:ID="s1">
   <Alignment ss:Horizontal="Center" ss:Vertical="Top" ss:WrapText="1"/>
   <Borders><Border ss:Position="Bottom" ss:LineStyle="Double" ss:Weight="3" ss:Color="#FF0000"/><Border ss:Position="Left" ss:LineStyle="Dash" ss:Weight="1"/></Borders>
   <Font ss:FontName="Verdana" ss:Size="14" ss:Bold="1" ss:Italic="1" ss:Underline="Single" ss:Color="#0000FF"/>
   <Interior ss:Color="#FFFF00" ss:Pattern="Solid"/>
   <NumberFormat ss:Format="0.00"/>
  </Style>
  <Style ss:ID="s2"><NumberFormat ss:Format="Short Date"/></Style>
 </Styles>
 <Worksheet ss:Name="One">
  <Table>
   <Column ss:Index="2" ss:Width="105"/>
   <Row ss:Height="30">
    <Cell ss:StyleID="s1"><Data ss:Type="String">Title</Data></Cell>
    <Cell><Data ss:Type="Number">2.5</Data></Cell>
    <Cell ss:MergeAcross="1" ss:MergeDown="1"><Data ss:Type="Boolean">1</Data></Cell>
   </Row>
   <Row ss:Index="3">
    <Cell ss:Index="2" ss:Formula="=R[-2]C*2"><Data ss:Type="Number">5</Data></Cell>
    <Cell ss:StyleID="s2"><Data ss:Type="DateTime">2025-12-24T00:00:00.000</Data></Cell>
    <Cell ss:HRef="https://example.com/"><Data ss:Type="String">link</Data><Comment ss:Author="Ann"><Data xmlns="http://www.w3.org/TR/REC-html40">Note</Data></Comment></Cell>
    <Cell><Data ss:Type="Error">#N/A</Data></Cell>
   </Row>
  </Table>
 </Worksheet>
 <Worksheet ss:Name="Two"><Table><Row><Cell><Data ss:Type="String">second</Data></Cell></Row></Table></Worksheet>
</Workbook>
XML
        );
        $reader = new PHPExcel_Reader_Excel2003XML();
        self::assertTrue($reader->canRead($file));
        self::assertSame(['One', 'Two'], $reader->listWorksheetNames($file));
        self::assertLike(['Two', 1, 'A'], [$reader->listWorksheetInfo($file)[1]['worksheetName'], $reader->listWorksheetInfo($file)[1]['totalRows'], $reader->listWorksheetInfo($file)[1]['lastColumnLetter']]);

        $excel = $reader->load($file);
        $sheet = $excel->getSheet(0);
        self::assertLike(['Title', 2.5, true, '=B1*2', 5, 46015, 'link', '#N/A'], [
            $sheet->getCell('A1')->getValue(), $sheet->getCell('B1')->getValue(), $sheet->getCell('C1')->getValue(), $sheet->getCell('B3')->getValue(),
            $sheet->getCell('B3')->getCalculatedValue(), $sheet->getCell('C3')->getValue(), $sheet->getCell('D3')->getValue(), $sheet->getCell('E3')->getValue(),
        ]);
        $style = $sheet->getStyle('A1');
        self::assertLike(['Verdana', 14, true, true, 'single', 'FF0000FF'], [$style->getFont()->getName(), $style->getFont()->getSize(), $style->getFont()->getBold(), $style->getFont()->getItalic(), $style->getFont()->getUnderline(), strtoupper($style->getFont()->getColor()->getARGB())]);
        self::assertSame(['center', 'top', true, '0.00'], [$style->getAlignment()->getHorizontal(), $style->getAlignment()->getVertical(), $style->getAlignment()->getWrapText(), $style->getNumberFormat()->getFormatCode()]);
        self::assertSame('FFFFFF00', strtoupper($style->getFill()->getStartColor()->getARGB()));
        self::assertSame(['C1:D2' => 'C1:D2'], $sheet->getMergeCells());
        self::assertSame('Ann', $sheet->getComment('D3')->getAuthor());
        self::assertLike(30, (float) $sheet->getRowDimension(1)->getRowHeight());
        self::assertGreaterThan(15, $sheet->getColumnDimension('B')->getWidth());
        self::assertSame('second', $excel->getSheet(1)->getCell('A1')->getValue());

        self::assertSame(['Two'], $reader->setLoadSheetsOnly('Two')->load($file)->getSheetNames());
    }

    public function testExcel2003XmlErrors(): void
    {
        $reader = new PHPExcel_Reader_Excel2003XML();
        self::assertFalse($reader->canRead($this->file('no.xml', '<?xml version="1.0"?><a/>')));
        self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($reader) {
            $reader->load($this->file('attack.xml', '<?xml version="1.0"?><!DOCTYPE a [<!ENTITY x SYSTEM "file:///etc/passwd">]><Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet">&x;</Workbook>'));
        });
    }

    public function testHtml(): void
    {
        $file = $this->file('page.html', '<html><head><meta charset="utf-8"><title>Page</title></head><body><table>'
            . '<tr><th>Name</th><th colspan="2">Prices</th></tr><tr><td rowspan="2">Apple</td><td>1.5</td><td>2</td></tr><tr><td>3</td><td><a href="https://example.com/">x</a></td></tr></table></body></html>');
        $reader = new PHPExcel_Reader_HTML();
        self::assertTrue($reader->canRead($file));
        self::assertSame(['ANSI', 0], [$reader->getInputEncoding(), $reader->getSheetIndex()]);
        self::assertSame(['UTF-8', 1], [$reader->setInputEncoding('UTF-8')->getInputEncoding(), $reader->setSheetIndex(1)->getSheetIndex()]);
        $sheet = $reader->setSheetIndex(0)->load($file)->getActiveSheet();
        self::assertLike(['Name', 'Prices', 'Apple', 1.5, 2, 'x'], [
            $sheet->getCell('A1')->getValue(), $sheet->getCell('B1')->getValue(), $sheet->getCell('A2')->getValue(), $sheet->getCell('B2')->getValue(), $sheet->getCell('C2')->getValue(), trim($sheet->getCell('C3')->getValue()),
        ]);
        self::assertSame('Page', $sheet->getTitle());
        self::assertArrayHasKey('B1:C1', $sheet->getMergeCells());
        self::assertSame(['https://example.com/', 'single'], [$sheet->getCell('C3')->getHyperlink()->getUrl(), $sheet->getStyle('C3')->getFont()->getUnderline()]);

        $existing = new PHPExcel();
        $existing->getActiveSheet()->setCellValue('A1', 'stays');
        $reader->setSheetIndex(2)->loadIntoExisting($file, $existing);
        self::assertLike([3, 'stays', 'Name'], [$existing->getSheetCount(), $existing->getSheet(0)->getCell('A1')->getValue(), $existing->getSheet(2)->getCell('A1')->getValue()]);
    }

    public function testHtmlTextOutsideTables(): void
    {
        $file = $this->file('text.html', '<html><head><meta charset="utf-8"></head><body><h1>Report</h1><p>first</p><p></p><p>third <a href="https://example.com/">link</a></p>'
            . '<table><tr><td>a</td><td>b</td></tr></table><ul><li>one</li><li>two</li></ul><hr><h3>End</h3></body></html>');
        $sheet = (new PHPExcel_Reader_HTML())->load($file)->getActiveSheet();
        $found = [];
        foreach ($sheet->getCellCollection() as $coordinate) {
            if ((string) $sheet->getCell($coordinate)->getValue() !== '') {
                $found[$coordinate] = $sheet->getCell($coordinate)->getValue();
            }
        }
        self::assertSame(['A1' => 'Report', 'A2' => 'first', 'A4' => 'third link', 'A5' => 'a', 'B5' => 'b', 'A8' => 'one', 'A9' => 'two', 'A13' => 'End'], $found);
        self::assertLike([24, 13.5, 11], [$sheet->getStyle('A1')->getFont()->getSize(), $sheet->getStyle('A13')->getFont()->getSize(), $sheet->getStyle('A2')->getFont()->getSize()]);
        self::assertSame([true, false], [$sheet->getStyle('A1')->getFont()->getBold(), $sheet->getStyle('A2')->getFont()->getBold()]);
        self::assertSame('https://example.com/', $sheet->getCell('A4')->getHyperlink()->getUrl());
        self::assertSame('thin', $sheet->getStyle('A11')->getBorders()->getBottom()->getBorderStyle());
    }

    public function testFactory(): void
    {
        $locations = PHPExcel_IOFactory::getSearchLocations();
        self::assertCount(2, $locations);
        foreach (['Excel2007' => 'xlsx', 'Excel5' => 'xls', 'CSV' => 'csv', 'HTML' => 'html'] as $type => $extension) {
            $file = $this->book($type, "factory.$extension");
            self::assertSame($type, PHPExcel_IOFactory::identify($file));
            self::assertInstanceOf("PHPExcel_Reader_$type", PHPExcel_IOFactory::createReaderForFile($file));
            self::assertInstanceOf(PHPExcel::class, PHPExcel_IOFactory::load($file));
        }
        self::assertSame('OOCalc', PHPExcel_IOFactory::identify($this->book('OpenDocument', 'factory.ods')));
        PHPExcel_IOFactory::addSearchLocation('IReader', 'Nowhere/{0}.php', 'Nowhere_{0}');
        self::assertCount(3, PHPExcel_IOFactory::getSearchLocations());
        PHPExcel_IOFactory::setSearchLocations($locations);
        self::assertSame($locations, PHPExcel_IOFactory::getSearchLocations());
        self::assertThrows(PHPExcel_Reader_Exception::class, static function () {
            PHPExcel_IOFactory::setSearchLocations('here');
        }, 'Invalid parameter passed.');
    }
}
