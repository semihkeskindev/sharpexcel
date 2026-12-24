<?php

namespace SharpExcel\Tests;

use DOMDocument;
use DOMXPath;
use Exception;
use PHPExcel;
use PHPExcel_Calculation;
use PHPExcel_Calculation_Exception;
use PHPExcel_Calculation_MathTrig;
use PHPExcel_Cell_DataType;
use PHPExcel_Exception;
use PHPExcel_IOFactory;
use PHPExcel_Reader_CSV;
use PHPExcel_Reader_Excel2003XML;
use PHPExcel_Reader_Exception;
use PHPExcel_Reader_HTML;
use PHPExcel_RichText;
use PHPExcel_Worksheet_Drawing;
use PHPExcel_Worksheet_MemoryDrawing;
use PHPExcel_Writer_CSV;
use PHPExcel_Writer_Exception;
use PHPExcel_Writer_HTML;
use ReflectionClass;
use SharpExcel\Compat\NotSerializable;
use Throwable;

/** Behavior with untrusted files, paths and text. */
final class SecurityTest extends TestCase
{
    public function testPathsWithStreamWrappersAreRefused(): void
    {
        $paths = ['phar://x.phar/a.xlsx', 'PHAR://x', 'http://127.0.0.1/a.xlsx', 'https://example.com/a', 'ftp://a/b', 'data:text/plain,1', 'data://text/plain,1', 'php://filter/read=string.rot13/resource=/etc/passwd',
            'php://fd/3', 'zip://a#b', 'glob:///etc/*', 'expect://id', 'compress.zlib:///etc/passwd', 'ssh2.exec://a/ls', "/etc/passwd\0.xlsx",
            '/dev/zero', 'file:///dev/zero'];
        foreach ($paths as $path) {
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($path) {
                PHPExcel_IOFactory::load($path);
            });
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($path) {
                PHPExcel_IOFactory::identify($path);
            });
            foreach (['Excel2007', 'Excel5', 'OOCalc', 'CSV', 'HTML', 'Excel2003XML'] as $type) {
                self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($path, $type) {
                    PHPExcel_IOFactory::createReader($type)->load($path);
                });
            }
            if (strpos($path, '/dev/') === false) {
                self::assertThrows(PHPExcel_Writer_Exception::class, function () use ($path) {
                    PHPExcel_IOFactory::createWriter(new PHPExcel(), 'CSV')->save($path);
                });
            }
            self::assertThrows(PHPExcel_Exception::class, function () use ($path) {
                (new PHPExcel_Worksheet_Drawing())->setPath($path);
            });
        }
    }

    public function testAFileThatIsNotAPictureIsNotEmbeddedAsOne(): void
    {
        $secret = $this->temporary('secret.txt');
        file_put_contents($secret, 'SECRET=1234');
        foreach (['Excel2007', 'Excel5', 'HTML'] as $type) {
            $workbook = new PHPExcel();
            $picture = new PHPExcel_Worksheet_Drawing();
            try {
                $picture->setPath($secret)->setWorksheet($workbook->getActiveSheet());
                $output = $workbook->toString($type);
            } catch (PHPExcel_Exception $e) {
                $output = '';
            }
            self::assertTrue(strpos($output, 'SECRET') === false && strpos($output, base64_encode('SECRET')) === false, $type);
        }
    }

    public function testXxeDocumentTypeDefinitionsAreNotProcessed(): void
    {
        $secret = $this->temporary('secret2.txt');
        file_put_contents($secret, 'KEY-7391');
        $doctype = '<!DOCTYPE x [<!ENTITY e SYSTEM "file://' . $secret . '"><!ENTITY % p SYSTEM "http://127.0.0.1:9/x.dtd"> %p;]>';
        $xml = '<?xml version="1.0"?>' . $doctype . '<Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Worksheet ss:Name="S"><Table><Row><Cell><Data ss:Type="String">&e;</Data></Cell></Row></Table></Worksheet></Workbook>';
        foreach (['UTF-8' => $xml, 'UTF-16LE' => "\xFF\xFE" . mb_convert_encoding(str_replace('1.0"', '1.0" encoding="UTF-16"', $xml), 'UTF-16LE', 'UTF-8'), 'UTF-7' => str_replace(['1.0"', '<!DOCTYPE'], ['1.0" encoding="UTF-7"', '+ADwAIQ-DOCTYPE'], $xml)] as $name => $data) {
            $file = $this->temporary('xxe.xml');
            file_put_contents($file, $data);
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($file) {
                (new PHPExcel_Reader_Excel2003XML())->load($file);
            });
        }
        $file = $this->temporary('xxe.html');
        file_put_contents($file, $doctype . '<html><body><table><tr><td>&e;</td></tr></table></body></html>');
        try {
            $sheet = (new PHPExcel_Reader_HTML())->load($file)->getActiveSheet();
            self::assertTrue(strpos(implode('|', $sheet->toArray()[0]), 'KEY') === false);
        } catch (PHPExcel_Reader_Exception $e) {
            self::assertTrue(true);
        }
    }

    public function testXxeXlsxPartsInEveryEncoding(): void
    {
        $secret = $this->temporary('secret3.txt');
        file_put_contents($secret, 'KEY-7391');
        $doctype = '<!DOCTYPE x [<!ENTITY e SYSTEM "file://' . $secret . '"><!ENTITY % p SYSTEM "http://127.0.0.1:9/x.dtd"> %p;]>';
        $main = 'http://schemas.openxmlformats.org/spreadsheetml/2006/main';
        $strings = $doctype . '<sst xmlns="' . $main . '"><si><t>[&e;]</t></si></sst>';
        $formats = [
            'plain' => $strings,
            'UTF-8' => '<?xml version="1.0" encoding="UTF-8"?>' . $strings,
            'spaced' => "<?xml version='1.0'  encoding = 'UTF-8' ?>" . $strings,  // as in CVE-2024-45293
            'UTF-16LE' => "\xFF\xFE" . mb_convert_encoding('<?xml version="1.0" encoding="UTF-16"?>' . $strings, 'UTF-16LE', 'UTF-8'),
            'UTF-16BE' => "\xFE\xFF" . mb_convert_encoding('<?xml version="1.0" encoding="UTF-16"?>' . $strings, 'UTF-16BE', 'UTF-8'),
            'UTF-7' => '<?xml version="1.0" encoding="UTF-7"?>' . mb_convert_encoding($strings, 'UTF-7', 'UTF-8'),  // CVE-2019-12331, CVE-2024-47873
            'commented' => '<?xml version="1.0" encoding="UTF-7"?><!-- encoding="UTF-8" -->' . mb_convert_encoding($strings, 'UTF-7', 'UTF-8'),  // CVE-2024-48917
            'EBCDIC' => '<?xml version="1.0" encoding="IBM037"?>' . $strings,
        ];
        foreach ($formats as $name => $xml) {
            foreach (['xl/sharedStrings.xml', 'xl/workbook.xml', '_rels/.rels', 'docProps/core.xml', 'xl/styles.xml', 'xl/worksheets/sheet1.xml'] as $part) {
                try {
                    $workbook = PHPExcel_IOFactory::loadString(XlsxFile::create([$part => $xml], '<row r="1"><c r="A1" t="s"><v>0</v></c></row>'));
                    $everything = print_r($workbook->getActiveSheet()->toArray(), true) . $workbook->getProperties()->getTitle() . $workbook->toString('HTML') . $workbook->toString('CSV');
                    self::assertTrue(strpos($everything, 'KEY-7391') === false, "$name $part");
                } catch (PHPExcel_Exception $e) {
                    self::assertTrue(strpos($e->getMessage(), 'KEY-7391') === false, "$name $part");
                }
            }
        }
    }

    public function testPicturePathsInAFileAreNotFollowed(): void
    {
        // CVE-2024-45290 and 45291: an xlsx whose picture points to a file on the server or an address on the
        // internal network
        $secret = $this->temporary('secret4.txt');
        file_put_contents($secret, 'KEY-7391');
        $server = stream_socket_server('tcp://127.0.0.1:0');
        $http = 'http://' . stream_socket_get_name($server, false) . '/a.png';
        $name = 'http://schemas.openxmlformats.org/';
        foreach ([[$secret, true], ["file://$secret", true], [$http, true], ['../../../../../../../../' . ltrim($secret, '/'), false], [$secret, false], ['php://filter/resource=' . $secret, true]] as [$target, $outside]) {
            foreach (['r:embed', 'r:link'] as $attribute) {
                $drawing = '<xdr:wsDr xmlns:xdr="' . $name . 'drawingml/2006/spreadsheetDrawing" xmlns:a="' . $name . 'drawingml/2006/main" xmlns:r="' . $name . 'officeDocument/2006/relationships"><xdr:oneCellAnchor><xdr:from><xdr:col>1</xdr:col><xdr:colOff>0</xdr:colOff><xdr:row>1</xdr:row><xdr:rowOff>0</xdr:rowOff></xdr:from><xdr:ext cx="9525" cy="9525"/><xdr:pic><xdr:nvPicPr><xdr:cNvPr id="2" name="r"/><xdr:cNvPicPr/></xdr:nvPicPr><xdr:blipFill><a:blip ' . $attribute . '="rId1"/></xdr:blipFill><xdr:spPr/></xdr:pic><xdr:clientData/></xdr:oneCellAnchor></xdr:wsDr>';
                $workbook = PHPExcel_IOFactory::loadString(XlsxFile::create([
                    'xl/worksheets/_rels/sheet1.xml.rels' => XlsxFile::relationships(['rId1' => ['drawing', '../drawings/drawing1.xml']]),
                    'xl/drawings/drawing1.xml' => $drawing,
                    'xl/drawings/_rels/drawing1.xml.rels' => XlsxFile::relationships(['rId1' => ['image', $target, $outside]]),
                ], '', '<drawing r:id="rId1"/>'));
                foreach (['HTML', 'Excel2007', 'Excel5'] as $type) {
                    $output = $workbook->toString($type);
                    self::assertTrue(strpos($output, 'KEY-7391') === false && strpos($output, base64_encode('KEY-7391')) === false && strpos($output, $http) === false, "$target $type");
                }
            }
        }
        stream_set_blocking($server, false);
        self::assertValue(false, @stream_socket_accept($server, 0), 'the server received a connection');
        fclose($server);
    }

    public function testXssHyperlinkProtocols(): void
    {
        // CVE-2024-45292, 56412 and 2025-23210: browsers ignore control characters in the protocol name.
        $addresses = ['javascript:alert(1)', 'JaVaScRiPt:alert(1)', ' javascript:alert(1)', "java\tscript:alert(1)", "java\nscript:alert(1)", "\x01javascript:alert(1)", "javascript\x0D:alert(1)", 'vbscript:msgbox(1)', 'data:text/html,<script>alert(1)</script>',
            'jav&#x09;ascript:alert(1)', "\u{A0}javascript:alert(1)", "\u{FEFF}javascript:alert(1)", 'file:///etc/passwd', 'sheet://javascript:alert(1)', '//example.com/x', 'https://example.com/"onmouseover="alert(1)'];
        foreach ($addresses as $address) {
            $workbook = new PHPExcel();
            $workbook->getActiveSheet()->setCellValue('A1', 'x')->getCell('A1')->getHyperlink()->setUrl($address);
            $document = new DOMDocument();
            @$document->loadHTML($workbook->toString('HTML'), LIBXML_NONET);
            foreach ((new DOMXPath($document))->query('//a') as $a) {
                // What the browser sees: leading spaces and control characters, and tabs and line breaks inside,
                // are dropped.
                $visible = strtolower(preg_replace('/[\t\r\n]/', '', ltrim($a->getAttribute('href'), "\0..\x20")));
                self::assertTrue($visible === '' || preg_match('~^(?:https?://|mailto:|ftp://|tel:|#|//)~', $visible), json_encode($address) . ' → ' . $visible);
                self::assertTrue(!$a->hasAttribute('onmouseover'));
            }
        }
    }

    public function testXssHtmlWithSeveralSheetsAndDocumentProperties(): void
    {
        // CVE-2025-22131 (sheet names), CVE-2024-56410 (custom properties), CVE-2024-45046 (style information)
        $workbook = new PHPExcel();
        $workbook->getActiveSheet()->setTitle('<img src=x onerror=a()>');
        $workbook->createSheet()->setTitle('"><svg onload=a()>')->setCellValue('A1', 1);
        $workbook->getProperties()->setCustomProperty('<script>a()</script>', '<script>a()</script>')->setManager('"><script>a()</script>')->setLastModifiedBy('"><script>a()</script>');
        $workbook->getDefaultStyle()->getFont()->setName('x;}</style><script>a()</script>');
        $workbook->getSheet(0)->getStyle('A1')->getFont()->setName('x" onclick="a()');
        $workbook->getSheet(0)->setCellValue('A1', 1)->getComment('A1')->getText()->createTextRun('<script>a()</script>');
        foreach ([true, false] as $allSheets) {
            $writer = new PHPExcel_Writer_HTML($workbook);
            $allSheets ? $writer->writeAllSheets() : $writer->setSheetIndex(1);
            $file = $this->temporary('sheets.html');
            $writer->save($file);
            $document = new DOMDocument();
            @$document->loadHTML(file_get_contents($file), LIBXML_NONET);
            $xpath = new DOMXPath($document);
            self::assertValue(0, $xpath->query('//script | //svg | //img | //@*[starts-with(name(), "on")]')->length);
            self::assertValue(false, strpos(file_get_contents($file), '<script'));
        }
    }

    public function testXssNoTextTurnsIntoATagInHtmlOutput(): void
    {
        $bad = ['<script>alert(1)</script>', '"><img src=x onerror=alert(1)>', "' onmouseover='alert(1)", 'javascript:alert(1)', '</style><script>alert(1)</script>', '</title><script>alert(1)</script>', '&lt;script&gt;', "\u{2028}<svg/onload=alert(1)>"];
        foreach ($bad as $text) {
            $workbook = new PHPExcel();
            $sheet = $workbook->getActiveSheet();
            $workbook->getProperties()->setTitle($text)->setCreator($text)->setKeywords($text)->setDescription($text)->setCompany($text)->setCategory($text);
            $sheet->setTitle(trim(substr(str_replace(['/', '\\', '*', '?', ':', '[', ']'], '', $text), 0, 28), "'"));
            $sheet->setCellValueExplicit('A1', $text, 's');
            $sheet->getCell('A2')->setValueExplicit('link', 's');
            $sheet->getCell('A2')->getHyperlink()->setUrl($text)->setTooltip($text);
            $sheet->getComment('A3')->setAuthor($text)->getText()->createTextRun($text);
            $sheet->setCellValue('A3', 1)->getStyle('A3')->getNumberFormat()->setFormatCode('0"' . str_replace('"', '', $text) . '"');
            $sheet->getStyle('A1')->getFont()->setName($text);
            $rich = new PHPExcel_RichText();
            $rich->createTextRun($text)->getFont()->setName($text);
            $sheet->setCellValue('A4', $rich);
            $sheet->getHeaderFooter()->setOddHeader('&C' . $text)->setOddFooter($text);
            $picture = new PHPExcel_Worksheet_MemoryDrawing();
            $picture->setName($text)->setDescription($text);
            if (function_exists('imagecreatetruecolor')) {
                $picture->setImageResource(imagecreatetruecolor(1, 1))->setRenderingFunction(PHPExcel_Worksheet_MemoryDrawing::RENDERING_PNG)->setMimeType('image/png')->setCoordinates('B1')->setWorksheet($sheet);
            }
            // Both the workbook that was built and the one read back from a file
            foreach ([$workbook, PHPExcel_IOFactory::loadString($workbook->toString('Excel2007'))] as $k) {
                $html = $k->toString('HTML');
                $document = new DOMDocument();
                @$document->loadHTML($html, LIBXML_NONET);
                $xpath = new DOMXPath($document);
                self::assertValue(0, $xpath->query('//script | //svg | //iframe | //object')->length, $text);
                self::assertValue(0, $xpath->query('//@*[starts-with(name(), "on")]')->length, $text);
                foreach ($xpath->query('//@href | //@src') as $address) {
                    self::assertTrue((bool) preg_match('~^(?:https?:|mailto:|ftp:|tel:|#|data:image/(?:png|jpeg|gif|bmp|webp|svg\+xml|x-emf|x-wmf|tiff);|[^:]*$)~i', trim($address->nodeValue)), $text . ' → ' . $address->nodeValue);
                }
            }
        }
    }

    public function testCsvFormulaInjection(): void
    {
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet();
        foreach (["=cmd|' /C calc'!A0", '+1+cmd', '-2+3', '@SUM(1)', "\t=1", "\r=1", ' =1', '-5', '＝1+1'] as $i => $text) {
            $sheet->setCellValueExplicit('A' . ($i + 1), $text, 's');
        }
        $sheet->setCellValue('B1', -5);
        $writer = new PHPExcel_Writer_CSV($workbook);
        self::assertTrue(strpos($writer->toString(), '"=cmd|') !== false, 'the default output must not change');
        $rows = explode("\n", $writer->setEscapeFormulas(true)->toString());
        foreach (["=cmd|' /C calc'!A0", '+1+cmd', '-2+3', '@SUM(1)', "\t=1"] as $i => $text) {
            self::assertValue("\"'" . $text . '"', explode(',"', $rows[$i])[0], $text);
        }
        self::assertValue('"-5"', '"' . explode(',"', $rows[0])[1], 'negative numbers are left alone');
        // "=" stays text on reading as well; the person who uploads a file cannot run formulas.
        $read = (new PHPExcel_Reader_CSV())->loadString("=HYPERLINK(\"http://evil\"),=1+1\n")->getActiveSheet();
        self::assertValue(['s', 's'], [$read->getCell('A1')->getDataType(), $read->getCell('B1')->getDataType()]);
    }

    public function testSerializationIsOff(): void
    {
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet();
        foreach ([$workbook, $sheet, $sheet->getCell('A1'), $workbook->getNativeWorkbook()] as $object) {
            self::assertThrows(Exception::class, function () use ($object) {
                serialize($object);
            });
        }
        foreach (['PHPExcel', 'PHPExcel_Worksheet', 'PHPExcel_Cell', 'PHPExcel_Writer_CSV', 'PHPExcel_Writer_PDF', 'PHPExcel_Writer_PDF_mPDF'] as $class) {
            self::assertThrows(PHPExcel_Exception::class, function () use ($class) {
                unserialize('O:' . strlen($class) . ':"' . $class . '":0:{}');
            }, "$class objects cannot be unserialized.");
        }
        // There are no classes with destructors: unserialize() cannot build a chain that deletes or writes files
        // with this package.
        foreach (get_declared_classes() as $class) {
            $r = new ReflectionClass($class);
            if (strncmp($class, 'PHPExcel', 8) === 0 || strncmp($class, 'SharpExcel\\', 11) === 0) {
                foreach (['__destruct', '__invoke', '__call', '__get'] as $method) {
                    $harmless = $r->isSubclassOf(Throwable::class) || in_array(NotSerializable::class, $r->getTraitNames(), true);
                    self::assertTrue(!$r->hasMethod($method) || $harmless, "$class::$method");
                }
            }
        }
    }

    public function testClassAndFunctionNameInjection(): void
    {
        foreach (['../../etc', 'Excel2007;phpinfo()', "CSV\0", 'IReadFilter', 'Abstract', 'stdClass', ''] as $type) {
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($type) {
                PHPExcel_IOFactory::createReader($type);
            });
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($type) {
                PHPExcel_IOFactory::createWriter(new PHPExcel(), $type);
            });
        }
        $picture = new PHPExcel_Worksheet_MemoryDrawing();
        foreach (['system', 'phpinfo', 'unlink', 'assert'] as $function) {
            self::assertThrows(PHPExcel_Exception::class, function () use ($picture, $function) {
                $picture->setRenderingFunction($function);
            });
        }
        foreach (['system', '__construct', 'WEBSERVICE', 'CALL', 'EXEC'] as $function) {
            self::assertThrows(Throwable::class, function () use ($function) {
                PHPExcel_Calculation_MathTrig::$function('id');
            });
            $result = null;
            try {
                $result = PHPExcel_Calculation::getInstance()->calculateFormula("=$function(\"id\")");
            } catch (PHPExcel_Calculation_Exception $e) {
            }
            self::assertTrue($result === null || $result === '#NAME?', $function);
        }
    }

    public function testLinksInAFileAreNotFollowed(): void
    {
        // Linked picture, external workbook, WEBSERVICE: no request goes anywhere while reading or calculating.
        $server = stream_socket_server('tcp://127.0.0.1:0', $errno, $error);
        $address = 'http://' . stream_socket_get_name($server, false) . '/x.png';
        $html = $this->temporary('linked.html');
        file_put_contents($html, "<html><head><link rel=\"stylesheet\" href=\"$address\"></head><body><img src=\"$address\"><table background=\"$address\"><tr><td><img src=\"$address\">a</td></tr></table></body></html>");
        PHPExcel_IOFactory::load($html);
        $workbook = new PHPExcel();
        $workbook->getActiveSheet()->setCellValue('A1', "=WEBSERVICE(\"$address\")")->setCellValue('A2', "=IMAGE(\"$address\")")->setCellValue('A3', "='[$address]S'!A1");
        foreach (['A1', 'A2', 'A3'] as $h) {
            try {
                $workbook->getActiveSheet()->getCell($h)->getCalculatedValue();
            } catch (PHPExcel_Exception $e) {
            }
        }
        stream_set_blocking($server, false);
        self::assertValue(false, @stream_socket_accept($server, 0), 'the server received a connection');
        fclose($server);
    }

    public function testCompressionBombsAndDamagedFiles(): void
    {
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet();
        for ($i = 1; $i <= 2000; ++$i) {
            $sheet->setCellValue('A' . $i, str_repeat('0', 5000) . $i);
        }
        foreach (['Excel2007', 'OOCalc'] as $type) {
            $data = $workbook->toString($type === 'OOCalc' ? 'OpenDocument' : $type);
            self::assertTrue(strlen($data) < 300000);
            $reader = PHPExcel_IOFactory::createReader($type)->setMaxExpandedSize(1000000);
            self::assertThrows(PHPExcel_Reader_Exception::class, function () use ($reader, $data) {
                $reader->loadString($data);
            }, 'expands');
        }
        mt_srand(7);
        foreach (['Excel2007', 'Excel5', 'OpenDocument'] as $type) {
            $good = (new PHPExcel())->toString($type);
            for ($i = 0; $i < 300; ++$i) {
                $bad = $good;
                for ($k = mt_rand(1, 8); $k > 0; --$k) {
                    $bad[mt_rand(0, strlen($bad) - 1)] = chr(mt_rand(0, 255));
                }
                try {
                    PHPExcel_IOFactory::loadString($bad)->getActiveSheet()->toArray();
                } catch (PHPExcel_Exception $e) {
                }
            }
        }
        self::assertTrue(true);
    }

    public function testNoSingleCellFormulaHangsOrOverflows(): void
    {
        // Each of these once read past the end of an array or was a calculation that never ended.
        $formulas = [
            '=AGGREGATE(14,1,{3,1,2})' => '#VALUE!', '=AGGREGATE(19,1,{3,1,2})' => '#VALUE!',
            '=ACCRINTM(1,1E+300,0.1,1000,1)' => '#NUM!', '=PRICEMAT(1,1E+300,1,0.1,0.1,1)' => '#NUM!', '=YIELDMAT(1,1E+300,1,0.1,100,1)' => '#NUM!',
            '=CUMIPMT(1,1E+300,1,1E+300,1E+300,0)' => '#NUM!', '=CUMPRINC(1,1E+300,1,1E+300,1E+300,0)' => '#NUM!', '=BINOM.INV(1E+300,0.5,0.5)' => '#NUM!',
            '=LCM(1E+300,7)' => '#NUM!', '=REPT("",2147483647)' => '', '=SMALL(MMULT({1E+300,1E+300;1E+300,1E+300},{1E+300,1;-1E+300,1}),1)' => '#NUM!',
        ];
        $rows = '';
        foreach (array_keys($formulas) as $i => $formula) {
            $rows .= '<row r="' . ($i + 1) . '"><c r="A' . ($i + 1) . '"><f>' . htmlspecialchars(substr($formula, 1), ENT_XML1) . '</f></c></row>';
        }
        $start = microtime(true);
        $sheet = PHPExcel_IOFactory::loadString(XlsxFile::create([], $rows))->getActiveSheet();
        foreach (array_values($formulas) as $i => $result) {
            self::assertValue($result, $sheet->getCell('A' . ($i + 1))->getCalculatedValue(), array_keys($formulas)[$i]);
        }
        self::assertTrue(microtime(true) - $start < 30, 'time');
    }

    public function testLongColumnsThatDependOnABrokenCell(): void
    {
        // If the error is not remembered, every row walks the chain from the start and the time grows with the
        // square of the number of rows.
        foreach (['=A1', '=1+', '=A20000'] as $first) {
            $workbook = new PHPExcel();
            $sheet = $workbook->getActiveSheet();
            $data = [[$first]];
            for ($i = 1; $i < 20000; ++$i) {
                $data[] = ["=A$i+1"];
            }
            $sheet->fromArray($data);
            $start = microtime(true);
            $workbook->toString('Excel2007');
            self::assertTrue(microtime(true) - $start < 30, "$first: time");  // would take more than two minutes if it were quadratic
            self::assertThrows(PHPExcel_Calculation_Exception::class, function () use ($sheet) {
                $sheet->getCell('A20000')->getCalculatedValue();
            });
            $sheet->setCellValue('A1', 1);
            self::assertValue(20000.0, $sheet->getCell('A20000')->getCalculatedValue());
        }
    }

    /** Small documents and texts that kept the parts written in PHP busy for minutes, or used up the memory. */
    public function testInputMadeToBeSlow(): void
    {
        $spreadsheet = static function (string $content): string {
            return '<Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Worksheet ss:Name="Data">' . $content . '</Worksheet></Workbook>';
        };
        $columns = '<Column ss:Index="1" ss:Span="16383" ss:Width="5"/>';
        $start = microtime(true);
        self::assertSame('s', PHPExcel_Cell_DataType::dataTypeForValue(str_repeat('1', 300000) . '%'));
        foreach (['<Table>' . str_repeat($columns, 5000) . '</Table>', str_repeat("<Table>$columns</Table>", 5000)] as $content) {
            self::assertCount(1, (new PHPExcel_Reader_Excel2003XML())->loadString($spreadsheet($content))->getAllSheets());
        }
        self::assertSame('x', (new PHPExcel_Reader_HTML())->loadString(str_repeat('<meta ', 50000) . '><p>x</p>')->getActiveSheet()->getCell('A1')->getValue());
        self::assertThrows(PHPExcel_Reader_Exception::class, static function () {
            (new PHPExcel_Reader_HTML())->loadString('<table><tr>' . str_repeat('<td rowspan="9999" colspan="16">', 1000) . str_repeat('<tr><td>', 9999));
        }, 'too many cells that span several rows');
        self::assertTrue(microtime(true) - $start < 30, 'time');
    }

    public function testEveryFunctionWithEveryKindOfValue(): void
    {
        mt_srand(2026);
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet();
        $sheet->fromArray([[1, 'one', true], [2, 'two', null], [3, '=1/0', '=A1+1'], ['=NA()', '5', -4.5]]);
        $values = ['1', '0', '-1', '2.5', '14', '19', '1E+300', '-1E+300', '1E-300', '2147483647', '""', '"a"', '"5"', '"*"', '"2026-12-24"', 'TRUE', 'NA()', '1/0', '', 'A1', 'F1',
            'A1:C4', 'A:A', '1:1', '{1,2;3,4}', '(A1:B2,C3)', 'Missing!A1', 'NOSUCHFN(1)', 'INDIRECT("A1:B2")', 'A1:A3*2', '46015', '-A1:A3'];
        $count = 0;
        foreach (\SharpExcel\Workbook::getFunctionNames() as $name) {
            [$min, $max] = \SharpExcel\Workbook::getFunctionArguments($name);
            $max = $max < 0 ? $min + 3 : min($max, $min + 3);
            for ($n = $min; $n <= $max; ++$n) {
                for ($type = 0; $type < ($n === 0 ? 1 : 8); ++$type) {
                    $arg = [];
                    for ($i = 0; $i < $n; ++$i) {
                        $arg[] = $values[mt_rand(0, count($values) - 1)];
                    }
                    $formula = "=$name(" . implode(',', $arg) . ')';
                    ++$count;
                    try {
                        $sheet->setCellValue('F1', $formula)->getCell('F1')->getCalculatedValue();
                    } catch (PHPExcel_Calculation_Exception $e) {
                        self::assertTrue(!preg_match('/std::|internal|vector|basic_string|variant/', $e->getMessage()), "$formula → " . $e->getMessage());
                    }
                }
            }
        }
        self::assertTrue($count > 5000);
    }

    public function testOpenBasedirAndWritePermissions(): void
    {
        $extension = self::extension();
        $package = dirname(__DIR__);
        $code = 'require ' . var_export("$package/src/autoload.php", true) . ';'
            . 'try { PHPExcel_IOFactory::load("/etc/hostname"); echo "read"; }'
            . ' catch (PHPExcel_Reader_Exception $e) { echo "blocked"; }'
            . 'try { PHPExcel_IOFactory::createWriter(new PHPExcel(), "CSV")->save("/tmp/../var/tmp/sharpexcel-escaped.csv"); echo " written"; }'
            . ' catch (PHPExcel_Writer_Exception $e) { echo " blocked"; }';
        $allowed = $package . PATH_SEPARATOR . $this->directory();
        self::assertSame([0, 'blocked blocked'], self::execute([PHP_BINARY, '-n', '-d', "extension=$extension", '-d', "open_basedir=$allowed", '-r', $code]));
    }

    public function testNoStateLeaksInALongRunningProcess(): void
    {
        // A workbook, exception or setting of one request does not affect the next; memory is given back.
        $before = \SharpExcel\memory_usage();
        for ($i = 0; $i < 20; ++$i) {
            $workbook = new PHPExcel();
            $workbook->getActiveSheet()->setCellValue('A1', str_repeat('x', 10000));
            PHPExcel_IOFactory::loadString($workbook->toString('Excel2007'));
            $workbook->disconnectWorksheets();
            unset($workbook);
        }
        gc_collect_cycles();
        self::assertTrue(\SharpExcel\memory_usage() - $before < 200000, 'memory: ' . (\SharpExcel\memory_usage() - $before));
    }
}
