<?php

namespace SharpExcel\Tests;

use ArrayObject;
use DateTimeImmutable;
use PHPExcel;
use PHPExcel_Autoloader;
use PHPExcel_CachedObjectStorageFactory;
use PHPExcel_Calculation;
use PHPExcel_Calculation_Exception;
use PHPExcel_Calculation_Functions;
use PHPExcel_Calculation_MathTrig;
use PHPExcel_Cell;
use PHPExcel_Cell_AdvancedValueBinder;
use PHPExcel_Cell_DefaultValueBinder;
use PHPExcel_Exception;
use PHPExcel_Helper_HTML;
use PHPExcel_IOFactory;
use PHPExcel_NamedRange;
use PHPExcel_Reader_CSV;
use PHPExcel_Reader_Excel2007;
use PHPExcel_Reader_Exception;
use PHPExcel_Reader_HTML;
use PHPExcel_Settings;
use PHPExcel_Shared_Drawing;
use PHPExcel_Shared_Font;
use PHPExcel_Shared_String;
use PHPExcel_Style_Font;
use PHPExcel_Worksheet;
use PHPExcel_Worksheet_Drawing;
use PHPExcel_Writer_Excel5;
use PHPExcel_Writer_Exception;
use SharpExcel\Workbook;

/** What this package can do and PHPExcel cannot. */
final class AdditionsTest extends TestCase
{
    /** A PNG picture of 1 × 1 pixel */
    private const PNG = 'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC';

    private static function workbook(string ...$titles): PHPExcel
    {
        $workbook = new PHPExcel();
        foreach ($titles ?: ['One'] as $i => $title) {
            ($i === 0 ? $workbook->getActiveSheet() : $workbook->createSheet())->setTitle($title)->setCellValue('A1', $title);
        }

        return $workbook;
    }

    public function testFilesAsStrings(): void
    {
        $workbook = self::workbook('One', 'Two');
        foreach (['Excel2007' => 'Excel2007', 'Excel5' => 'Excel5', 'OpenDocument' => 'OOCalc', 'CSV' => 'CSV', 'HTML' => 'HTML'] as $writer => $reader) {
            $data = $workbook->toString($writer);
            self::assertSame($reader, PHPExcel_IOFactory::identifyData($data));
            self::assertSame($data !== '', PHPExcel_IOFactory::createWriter($workbook, $writer)->toString() !== '');
            self::assertStringContainsString('One', implode('|', array_column(PHPExcel_IOFactory::loadString($data)->getSheet(0)->toArray(), 0)), $writer);
        }
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () use ($workbook) {
            $workbook->toString('Papyrus');
        });
        self::assertThrows(PHPExcel_Reader_Exception::class, static function () {
            PHPExcel_IOFactory::loadString("\0\1\2\3");
        });
        $workbook->disconnectWorksheets();
        self::assertThrows(PHPExcel_Writer_Exception::class, static function () use ($workbook) {
            $workbook->toString();
        }, 'The workbook has no worksheets.');
    }

    public function testCopiesDoNotShareAnything(): void
    {
        $workbook = self::workbook('One', 'Two');
        $workbook->getProperties()->setTitle('original');
        $workbook->getSecurity()->setLockStructure(true);
        $workbook->getSheet(0)->getStyle('A1')->getFont()->setBold(true);
        $workbook->getSheet(1)->setCodeName('Second');
        $workbook->addNamedRange(new PHPExcel_NamedRange('Everywhere', $workbook->getSheet(0), 'A1'));
        $workbook->addNamedRange(new PHPExcel_NamedRange('Local', $workbook->getSheet(1), 'A1', true));
        $copy = $workbook->copy();
        $copy->getSheet(0)->setCellValue('A1', 'changed')->getStyle('A1')->getFont()->setBold(false);
        $copy->getSheet(1)->setTitle('Renamed');
        $copy->getProperties()->setTitle('copy');
        $copy->getSecurity()->setLockStructure(false);
        self::assertSame(['One', 'Two'], $workbook->getSheetNames());
        self::assertSame(['One', 'original', true], [$workbook->getSheet(0)->getCell('A1')->getValue(), $workbook->getProperties()->getTitle(), $workbook->getSecurity()->getLockStructure()]);
        self::assertTrue($workbook->getSheet(0)->getStyle('A1')->getFont()->getBold());
        self::assertSame(['One', 'Renamed'], $copy->getSheetNames());
        self::assertSame(['changed', 'copy', 'Second'], [$copy->getSheet(0)->getCell('A1')->getValue(), $copy->getProperties()->getTitle(), $copy->getSheet(1)->getCodeName()]);
        self::assertSame($copy->getSheet(1), $copy->getNamedRange('Local', $copy->getSheet(1))->getScope());
        self::assertSame($copy->getSheet(0), $copy->getNamedRange('Everywhere')->getWorksheet());
        self::assertNotSame($workbook->getID(), $copy->getID());
        $workbook->disconnectWorksheets();
        self::assertSame(0, $workbook->copy()->getSheetCount());
    }

    public function testNativeInterface(): void
    {
        $workbook = self::workbook();
        $workbook->getProperties()->setTitle('Report');
        $workbook->getSecurity()->setLockWindows(true);
        $native = $workbook->getNativeWorkbook();
        self::assertInstanceOf(Workbook::class, $native);
        self::assertSame(['Report', true, 'One'], [$native->get('properties')['title'], $native->get('security')['lockWindows'], $native->getSheet(0)->getValue('A1')]);
        $read = PHPExcel_IOFactory::loadString($workbook->toString());
        self::assertTrue($read->getSecurity()->getLockWindows());
    }

    public function testOwnFunctions(): void
    {
        $workbook = self::workbook();
        $workbook->getActiveSheet()->setCellValue('B1', '=VAT(100)')->setCellValue('B2', '=VAT(100, 0.5)+1')->setCellValue('B3', '=VAT()');
        $calculation = PHPExcel_Calculation::getInstance($workbook);
        self::assertSame($calculation, $calculation->registerFunction('VAT', static function (float $amount, float $rate = 0.2) {
            return $amount * $rate;
        }, 1, 2));
        self::assertEquals([20, 51], [$workbook->getActiveSheet()->getCell('B1')->getCalculatedValue(), $workbook->getActiveSheet()->getCell('B2')->getCalculatedValue()]);
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($workbook) {
            $workbook->getActiveSheet()->getCell('B3')->getCalculatedValue();
        }, 'Wrong number of arguments for VAT()');
        self::assertThrows(PHPExcel_Calculation_Exception::class, static function () use ($calculation) {
            $calculation->_calculateFormulaValue('=1+*2');
        }, 'Formula Error');
        $calculation->suppressFormulaErrors = true;
        self::assertFalse($calculation->calculateFormula('=1+*2'));
        self::assertStringContainsString('Formula Error', (string) $calculation->formulaError);
    }

    public function testLimitOnExpandedSize(): void
    {
        $data = self::workbook()->toString();
        $reader = (new PHPExcel_Reader_Excel2007())->setMaxExpandedSize(100);
        self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($reader, $data) {
            $reader->loadString($data);
        });
        self::assertSame('One', $reader->setMaxExpandedSize(null)->loadString($data)->getActiveSheet()->getTitle());
    }

    public function testCellsThatOnlyHaveAFormat(): void
    {
        $workbook = self::workbook();
        $workbook->getActiveSheet()->getStyle('C3')->getFont()->setBold(true);
        $reader = new PHPExcel_Reader_Excel2007();
        self::assertTrue($reader->getReadEmptyCells());
        self::assertTrue($reader->loadString($workbook->toString())->getActiveSheet()->cellExists('C3'));
        self::assertFalse($reader->setReadEmptyCells(false)->getReadEmptyCells());
        self::assertFalse($reader->loadString($workbook->toString())->getActiveSheet()->cellExists('C3'));
    }

    public function testObjectsAsValues(): void
    {
        $sheet = self::workbook()->getActiveSheet();
        $sheet->setCellValue('A1', new DateTimeImmutable('2025-12-24 08:30:00'));
        self::assertSame('2025-12-24 08:30:00', $sheet->getCell('A1')->getValue());
        $sheet->setCellValue('A2', new class () {
            public function __toString(): string
            {
                return '12.5';
            }
        });
        self::assertSame(12.5, $sheet->getCell('A2')->getValue());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($sheet) {
            $sheet->setCellValue('A3', new ArrayObject());
        });
        if (PHP_VERSION_ID >= 80100) {
            eval('namespace SharpExcel\Tests; enum Size: string { case Big = "XL"; } enum Plain { case One; }');
            $sheet->setCellValue('A4', constant('SharpExcel\Tests\Size::Big'))->setCellValue('A5', constant('SharpExcel\Tests\Plain::One'));
            self::assertSame(['XL', 'One'], [$sheet->getCell('A4')->getValue(), $sheet->getCell('A5')->getValue()]);
        }
        PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_AdvancedValueBinder());
        try {
            $sheet->setCellValue('B1', '€ 1,234.50')->setCellValue('B2', new DateTimeImmutable('2025-12-24'));
            self::assertSame([1234.5, '2025-12-24 00:00:00'], [$sheet->getCell('B1')->getValue(), $sheet->getCell('B2')->getValue()]);
        } finally {
            PHPExcel_Cell::setValueBinder(new PHPExcel_Cell_DefaultValueBinder());
        }
    }

    public function testFunctionsWithDatesAndSpareArguments(): void
    {
        self::assertSame(2025.0, (float) \PHPExcel_Calculation_DateTime::YEAR(new DateTimeImmutable('2025-12-24')));
        self::assertSame(3.0, (float) PHPExcel_Calculation_MathTrig::SUM(1, 2, null, null));
        self::assertSame(-2.0, (float) PHPExcel_Calculation_MathTrig::ROUNDUP(-1.2, 0));
        foreach (['25/12/2008' => 39807, '12/25/2008' => 39807, '2008-12-25' => 39807, '25 Dec 2008' => 39807] as $text => $serial) {
            self::assertSame((float) $serial, (float) \PHPExcel_Calculation_DateTime::DATEVALUE($text), $text);
        }
        self::assertSame('#VALUE!', \PHPExcel_Calculation_DateTime::DATEVALUE('no date'));
        self::assertTrue(PHPExcel_Calculation_Functions::IS_NA(PHPExcel_Calculation_Functions::NA()));
    }

    public function testTotalsWithoutHiddenRows(): void
    {
        $sheet = self::workbook()->createSheet()->fromArray([[1, '=SUBTOTAL(9,A1:A4)'], [2, '=SUBTOTAL(109,A1:A4)'], [3, '=AGGREGATE(9,5,A1:A4)'], [4]]);
        $totals = static function () use ($sheet): array {
            return array_map('floatval', array_column($sheet->rangeToArray('B1:B3', null, true, false), 0));
        };
        self::assertSame([10.0, 10.0, 10.0], $totals());
        $sheet->getRowDimension(2)->setVisible(false);
        self::assertSame([10.0, 8.0, 8.0], $totals());
        $sheet->getRowDimension(2)->setVisible(true);
        self::assertSame([10.0, 10.0, 10.0], $totals());
        $sheet->setAutoFilter('A1:A4')->getAutoFilter()->getColumn('A')->createRule()->setRule('equal', '3');
        $sheet->getAutoFilter()->showHideRows();
        self::assertSame([4.0, 4.0, 4.0], $totals());
    }

    public function testHtmlEncodings(): void
    {
        $html = '<html><head>%s</head><body><table><tr><td>%s</td></tr></table></body></html>';
        $read = static function (string $data, ?string $encoding = null): string {
            $reader = new PHPExcel_Reader_HTML();

            return (string) ($encoding === null ? $reader : $reader->setInputEncoding($encoding))->loadString($data)->getActiveSheet()->getCell('A1')->getValue();
        };
        self::assertSame('größe', $read("\xEF\xBB\xBF" . sprintf($html, '', 'größe')));
        foreach (['UTF-16LE' => "\xFF\xFE", 'UTF-16BE' => "\xFE\xFF"] as $encoding => $mark) {
            self::assertSame('größe', $read($mark . mb_convert_encoding(sprintf($html, '', 'größe'), $encoding, 'UTF-8')));
        }
        self::assertSame('größe', $read(mb_convert_encoding(sprintf($html, '', 'größe'), 'CP1252', 'UTF-8')), 'windows-1252 if nothing is stated');
        self::assertSame('żółw', $read(mb_convert_encoding(sprintf($html, '<meta charset="iso-8859-2">', 'żółw'), 'ISO-8859-2', 'UTF-8')));
        self::assertSame('жук', $read(mb_convert_encoding(sprintf($html, '', 'жук'), 'CP1251', 'UTF-8'), 'CP1251'));
        self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($read) {
            $read('just text');
        }, 'The file is not an HTML document.');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($read) {
            $read("<p>\xE4</p>", 'NO-SUCH-ENCODING');
        }, 'Cannot convert text from NO-SUCH-ENCODING to UTF-8.');
    }

    public function testHtmlDetails(): void
    {
        $sheet = (new PHPExcel_Reader_HTML())->loadString('<html><head><style>p{}</style></head><body>before<table><tr><th>head</th><td><i>line 1<br>line 2</i><script>evil()</script></td>'
            . '<td>x<table><tr><td>in</td><td>side</td></tr></table></td></tr></table>after<br><a href="javascript:alert(1)">bad link</a><blockquote>quote</blockquote></body></html>')->getActiveSheet();
        self::assertSame([['before', null, null], ['head', "line 1\nline 2", "x\nin side"], [null, null, null], ['after', null, null], ['bad link', null, null], ['quote', null, null]], $sheet->toArray());
        self::assertSame([true, true, true], [$sheet->getStyle('A2')->getFont()->getBold(), $sheet->getStyle('B2')->getFont()->getItalic(), $sheet->getStyle('B2')->getAlignment()->getWrapText()]);
        self::assertFalse($sheet->hyperlinkExists('A5'));
        $reader = (new PHPExcel_Reader_HTML())->setReadDataOnly(true);
        self::assertFalse($reader->loadString('<h1>Title</h1><hr><table><tr><th>a</th></tr></table>')->getActiveSheet()->getStyle('A1')->getFont()->getBold());
        self::assertSame(['Page'], $reader->listWorksheetNames($this->write('page.html', '<title>Page</title><p>x</p>')));
        $sheet = $reader->loadString('<table><tr><td rowspan="2" colspan="2">a</td><td>b</td><td rowspan="3">c</td></tr><tr><td>d</td><td>e</td></tr><tr><td>f</td><td rowspan="65535" colspan="2">g</td></tr></table><table><tr><td>h</td></tr></table>')->getActiveSheet();
        self::assertSame([['a', null, 'b', 'c', null], [null, null, 'd', null, 'e'], ['f', 'g', null, null, null], [null, null, null, null, null], ['h', null, null, null, null]], $sheet->toArray());
        $merged = array_values($sheet->getMergeCells());
        sort($merged);
        self::assertSame(['A1:B2', 'B3:C3', 'D1:D3'], $merged, 'a cell does not reach below its table');
        self::assertSame([['ab', 'c']], $reader->loadString("\0<table><tr><td>a\0b</td><td>c</td></tr></table>")->getActiveSheet()->toArray());
        self::assertSame([[null]], $reader->loadString('<!-- <p>the comment does not end</p>')->getActiveSheet()->toArray());
    }

    public function testHtmlThatIsTooLarge(): void
    {
        foreach ([
            'too many columns' => '<table><tr><td colspan="16384">a</td><td>b</td></tr></table>',
            'The HTML document has too many rows' => str_repeat('<hr>', 349526) . '<p>end</p>',
            'The HTML table has too many rows' => str_repeat('<hr>', 349526) . '<table><tr><td>end</td></tr></table>',
        ] as $message => $html) {
            self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($html) {
                (new PHPExcel_Reader_HTML())->loadString("<html><body>$html</body></html>");
            }, $message);
        }
    }

    public function testRichTextFromHtml(): void
    {
        $helper = new PHPExcel_Helper_HTML();
        self::assertSame("Title\nfirst\nsecond", $helper->toRichTextObject("<h1>Title</h1>\n<p>first</p><div>second</div><script>no()</script>")->getPlainText());
        self::assertSame("before\ninside\nafter", $helper->toRichTextObject('before<p>inside</p>after')->getPlainText());
        $runs = $helper->toRichTextObject('<h2>big</h2><font color="rebeccapurple">violet</font><font color="nothing">plain</font>')->getRichTextElements();
        self::assertSame([true, 18.0], [$runs[0]->getFont()->getBold(), (float) $runs[0]->getFont()->getSize()]);
        self::assertSame('663399', $runs[1]->getFont()->getColor()->getRGB());
        self::assertSame('', $helper->toRichTextObject('')->getPlainText());
        self::assertSame('', $helper->toRichTextObject(str_repeat('<b>', 250) . 'deep')->getPlainText());
    }

    public function testPicturesFromDataAddresses(): void
    {
        $workbook = self::workbook();
        $drawing = (new PHPExcel_Worksheet_Drawing())->setPath('data:image/png;base64,' . self::PNG)->setCoordinates('B2');
        self::assertSame('png', $drawing->getExtension());
        $drawing->setWorksheet($workbook->getActiveSheet());
        $read = PHPExcel_IOFactory::loadString($workbook->toString())->getActiveSheet()->getDrawingCollection();
        self::assertSame([1, 'B2'], [count($read), $read[0]->getCoordinates()]);
    }

    public function testStreamWrappersCanBeAllowed(): void
    {
        $wrapper = new class () {
            /** @var array<string, string> */
            public static $files = [];

            /** @var resource|null */
            public $context;

            /** @var string */
            private $path = '';

            /** @var int */
            private $position = 0;

            public function stream_open(string $path, string $mode): bool
            {
                $this->path = $path;
                if ($mode[0] === 'w') {
                    self::$files[$path] = '';
                }

                return isset(self::$files[$path]);
            }

            public function stream_read(int $count): string
            {
                $data = (string) substr(self::$files[$this->path], $this->position, $count);
                $this->position += strlen($data);

                return $data;
            }

            public function stream_write(string $data): int
            {
                self::$files[$this->path] .= $data;

                return strlen($data);
            }

            /** From PHP 8.6 on, file_put_contents() fails if this is missing. */
            public function stream_flush(): bool
            {
                return true;
            }

            public function stream_eof(): bool
            {
                return $this->position >= strlen(self::$files[$this->path]);
            }

            public function stream_stat(): array
            {
                return [];
            }
        };
        stream_wrapper_register('storage', get_class($wrapper));
        try {
            self::assertThrows(PHPExcel_Reader_Exception::class, static function () {
                (new PHPExcel_Reader_CSV())->load('storage://list.csv');
            }, 'Stream wrapper is not allowed');
            PHPExcel_Settings::allowStreamWrapper('storage');
            PHPExcel_IOFactory::createWriter(self::workbook('Clouds'), 'CSV')->save('storage://list.csv');
            self::assertTrue((new PHPExcel_Reader_CSV())->canRead('storage://list.csv'));
            self::assertSame('Clouds', (new PHPExcel_Reader_CSV())->load('storage://list.csv')->getActiveSheet()->getCell('A1')->getValue());
            self::assertFalse((new PHPExcel_Reader_CSV())->canRead('storage://missing.csv'));
            self::assertThrows(PHPExcel_Reader_Exception::class, static function () {
                (new PHPExcel_Reader_CSV())->load('storage://missing.csv');
            }, 'Could not open storage://missing.csv for reading.');
        } finally {
            stream_wrapper_unregister('storage');
        }
    }

    public function testSmallThings(): void
    {
        self::assertTrue(PHPExcel_Autoloader::register());
        self::assertTrue(PHPExcel_Autoloader::load('PHPExcel_Cell'));
        self::assertFalse(PHPExcel_Autoloader::load('PHPExcel_Nothing'));
        $sheet = self::workbook()->getActiveSheet();
        self::assertNull(PHPExcel_CachedObjectStorageFactory::getInstance($sheet));
        self::assertNull($sheet->getCellCacheController());
        self::assertSame([], $sheet->getStyles());
        self::assertTrue(PHPExcel_Shared_String::buildCharacterSets());
        self::assertSame([7.5, 0.0], [(float) PHPExcel_Shared_Drawing::pixelsToPoints(10), (float) PHPExcel_Shared_Drawing::pixelsToPoints()]);
        $font = new PHPExcel_Style_Font();
        self::assertSame(PHPExcel_Shared_Font::getTextWidthPixelsApprox('text', $font), PHPExcel_Shared_Font::getTextWidthPixelsExact('text', $font));
        $writer = new PHPExcel_Writer_Excel5(self::workbook());
        self::assertSame($writer, $writer->setTempDir('/tmp'));
        self::assertSame(['Worksheet'], (new PHPExcel_Reader_CSV())->listWorksheetNames($this->write('a.csv', 'x')));
        self::assertSame('<a/>', (new PHPExcel_Reader_Excel2007())->securityScanFile($this->write('a.xml', '<a/>')));
        $self = PHPExcel_Cell::stringFromColumnIndex(16383);
        self::assertSame('XFD', $self);
        self::assertInstanceOf(PHPExcel_Worksheet::class, $sheet->rebindParent($sheet->getParent()));
    }

    private function write(string $name, string $data): string
    {
        file_put_contents($path = $this->temporary($name), $data);

        return $path;
    }
}
