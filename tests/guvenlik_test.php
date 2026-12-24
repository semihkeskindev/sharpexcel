<?php

// Güvenilmeyen dosya, yol ve metinlerle davranış.

test('sarmalayıcılı yollar reddedilir', function () {
    $yollar = ['phar://x.phar/a.xlsx', 'PHAR://x', 'http://127.0.0.1/a.xlsx', 'https://ornek.com/a', 'ftp://a/b', 'data:text/plain,1', 'data://text/plain,1', 'php://filter/read=string.rot13/resource=/etc/passwd',
        'php://fd/3', 'zip://a#b', 'glob:///etc/*', 'expect://id', 'compress.zlib:///etc/passwd', 'ssh2.exec://a/ls', "/etc/passwd\0.xlsx"];
    foreach ($yollar as $yol) {
        hata(PHPExcel_Reader_Exception::class, function () use ($yol) { PHPExcel_IOFactory::load($yol); });
        hata(PHPExcel_Reader_Exception::class, function () use ($yol) { PHPExcel_IOFactory::identify($yol); });
        foreach (['Excel2007', 'Excel5', 'OOCalc', 'CSV', 'HTML', 'Excel2003XML'] as $tur) {
            hata(PHPExcel_Reader_Exception::class, function () use ($yol, $tur) { PHPExcel_IOFactory::createReader($tur)->load($yol); });
        }
        hata(PHPExcel_Writer_Exception::class, function () use ($yol) { PHPExcel_IOFactory::createWriter(new PHPExcel(), 'CSV')->save($yol); });
        hata(PHPExcel_Exception::class, function () use ($yol) { (new PHPExcel_Worksheet_Drawing())->setPath($yol); });
    }
});

test('resim olmayan dosya resim diye gömülmez', function () {
    $gizli = gecici('gizli.txt');
    file_put_contents($gizli, 'PAROLA=1234');
    foreach (['Excel2007', 'Excel5', 'HTML'] as $tur) {
        $kitap = new PHPExcel();
        $resim = new PHPExcel_Worksheet_Drawing();
        try {
            $resim->setPath($gizli)->setWorksheet($kitap->getActiveSheet());
            $cikti = $kitap->toString($tur);
        } catch (PHPExcel_Exception $e) {
            $cikti = '';
        }
        dogru(strpos($cikti, 'PAROLA') === false && strpos($cikti, base64_encode('PAROLA')) === false, $tur);
    }
});

test('XXE: belge türü tanımı işlenmez', function () {
    $gizli = gecici('gizli2.txt');
    file_put_contents($gizli, 'SIR-7391');
    $tanim = '<!DOCTYPE x [<!ENTITY e SYSTEM "file://' . $gizli . '"><!ENTITY % p SYSTEM "http://127.0.0.1:9/x.dtd"> %p;]>';
    $xml = '<?xml version="1.0"?>' . $tanim . '<Workbook xmlns="urn:schemas-microsoft-com:office:spreadsheet" xmlns:ss="urn:schemas-microsoft-com:office:spreadsheet"><Worksheet ss:Name="S"><Table><Row><Cell><Data ss:Type="String">&e;</Data></Cell></Row></Table></Worksheet></Workbook>';
    foreach (['UTF-8' => $xml, 'UTF-16LE' => "\xFF\xFE" . mb_convert_encoding(str_replace('1.0"', '1.0" encoding="UTF-16"', $xml), 'UTF-16LE', 'UTF-8'), 'UTF-7' => str_replace(['1.0"', '<!DOCTYPE'], ['1.0" encoding="UTF-7"', '+ADwAIQ-DOCTYPE'], $xml)] as $ad => $veri) {
        $dosya = gecici('xxe.xml');
        file_put_contents($dosya, $veri);
        hata(PHPExcel_Reader_Exception::class, function () use ($dosya) { (new PHPExcel_Reader_Excel2003XML())->load($dosya); });
    }
    $dosya = gecici('xxe.html');
    file_put_contents($dosya, $tanim . '<html><body><table><tr><td>&e;</td></tr></table></body></html>');
    try {
        $sayfa = (new PHPExcel_Reader_HTML())->load($dosya)->getActiveSheet();
        dogru(strpos(implode('|', $sayfa->toArray()[0]), 'SIR') === false);
    } catch (PHPExcel_Reader_Exception $e) {
        dogru(true);
    }
});

test('XXE: xlsx parçaları, her kodlamada', function () {
    $gizli = gecici('gizli3.txt');
    file_put_contents($gizli, 'SIR-7391');
    $tanim = '<!DOCTYPE x [<!ENTITY e SYSTEM "file://' . $gizli . '"><!ENTITY % p SYSTEM "http://127.0.0.1:9/x.dtd"> %p;]>';
    $ana = 'http://schemas.openxmlformats.org/spreadsheetml/2006/main';
    $dize = $tanim . '<sst xmlns="' . $ana . '"><si><t>[&e;]</t></si></sst>';
    $bicimler = [
        'düz' => $dize,
        'UTF-8' => '<?xml version="1.0" encoding="UTF-8"?>' . $dize,
        'boşluklu' => "<?xml version='1.0'  encoding = 'UTF-8' ?>" . $dize,  // CVE-2024-45293 türü
        'UTF-16LE' => "\xFF\xFE" . mb_convert_encoding('<?xml version="1.0" encoding="UTF-16"?>' . $dize, 'UTF-16LE', 'UTF-8'),
        'UTF-16BE' => "\xFE\xFF" . mb_convert_encoding('<?xml version="1.0" encoding="UTF-16"?>' . $dize, 'UTF-16BE', 'UTF-8'),
        'UTF-7' => '<?xml version="1.0" encoding="UTF-7"?>' . mb_convert_encoding($dize, 'UTF-7', 'UTF-8'),  // CVE-2019-12331, CVE-2024-47873
        'açıklamalı' => '<?xml version="1.0" encoding="UTF-7"?><!-- encoding="UTF-8" -->' . mb_convert_encoding($dize, 'UTF-7', 'UTF-8'),  // CVE-2024-48917
        'EBCDIC' => '<?xml version="1.0" encoding="IBM037"?>' . $dize,
    ];
    foreach ($bicimler as $ad => $xml) {
        foreach (['xl/sharedStrings.xml', 'xl/workbook.xml', '_rels/.rels', 'docProps/core.xml', 'xl/styles.xml', 'xl/worksheets/sheet1.xml'] as $parca) {
            try {
                $kitap = PHPExcel_IOFactory::loadString(xlsx([$parca => $xml], '<row r="1"><c r="A1" t="s"><v>0</v></c></row>'));
                $hepsi = print_r($kitap->getActiveSheet()->toArray(), true) . $kitap->getProperties()->getTitle() . $kitap->toString('HTML') . $kitap->toString('CSV');
                dogru(strpos($hepsi, 'SIR-7391') === false, "$ad $parca");
            } catch (PHPExcel_Exception $e) {
                dogru(strpos($e->getMessage(), 'SIR-7391') === false, "$ad $parca");
            }
        }
    }
});

test('dosyadaki resim yolu izlenmez', function () {
    // CVE-2024-45290 ve 45291: resim olarak sunucudaki bir dosyayı ya da iç ağdaki bir adresi gösteren xlsx
    $gizli = gecici('gizli4.txt');
    file_put_contents($gizli, 'SIR-7391');
    $sunucu = stream_socket_server('tcp://127.0.0.1:0');
    $http = 'http://' . stream_socket_get_name($sunucu, false) . '/a.png';
    $ad = 'http://schemas.openxmlformats.org/';
    foreach ([[$gizli, true], ["file://$gizli", true], [$http, true], ['../../../../../../../../' . ltrim($gizli, '/'), false], [$gizli, false], ['php://filter/resource=' . $gizli, true]] as [$hedef, $disarida]) {
        foreach (['r:embed', 'r:link'] as $nasil) {
            $cizim = '<xdr:wsDr xmlns:xdr="' . $ad . 'drawingml/2006/spreadsheetDrawing" xmlns:a="' . $ad . 'drawingml/2006/main" xmlns:r="' . $ad . 'officeDocument/2006/relationships"><xdr:oneCellAnchor><xdr:from><xdr:col>1</xdr:col><xdr:colOff>0</xdr:colOff><xdr:row>1</xdr:row><xdr:rowOff>0</xdr:rowOff></xdr:from><xdr:ext cx="9525" cy="9525"/><xdr:pic><xdr:nvPicPr><xdr:cNvPr id="2" name="r"/><xdr:cNvPicPr/></xdr:nvPicPr><xdr:blipFill><a:blip ' . $nasil . '="rId1"/></xdr:blipFill><xdr:spPr/></xdr:pic><xdr:clientData/></xdr:oneCellAnchor></xdr:wsDr>';
            $kitap = PHPExcel_IOFactory::loadString(xlsx([
                'xl/worksheets/_rels/sheet1.xml.rels' => iliski(['rId1' => ['drawing', '../drawings/drawing1.xml']]),
                'xl/drawings/drawing1.xml' => $cizim,
                'xl/drawings/_rels/drawing1.xml.rels' => iliski(['rId1' => ['image', $hedef, $disarida]]),
            ], '', '<drawing r:id="rId1"/>'));
            foreach (['HTML', 'Excel2007', 'Excel5'] as $tur) {
                $cikti = $kitap->toString($tur);
                dogru(strpos($cikti, 'SIR-7391') === false && strpos($cikti, base64_encode('SIR-7391')) === false && strpos($cikti, $http) === false, "$hedef $tur");
            }
        }
    }
    stream_set_blocking($sunucu, false);
    esit(false, @stream_socket_accept($sunucu, 0), 'sunucuya bağlantı geldi');
    fclose($sunucu);
});

test('XSS: köprü protokolleri', function () {
    // CVE-2024-45292, 56412 ve 2025-23210: tarayıcı protokol adındaki denetim karakterlerini yok sayar.
    $adresler = ['javascript:alert(1)', 'JaVaScRiPt:alert(1)', " javascript:alert(1)", "java\tscript:alert(1)", "java\nscript:alert(1)", "\x01javascript:alert(1)", "javascript\x0D:alert(1)", 'vbscript:msgbox(1)', 'data:text/html,<script>alert(1)</script>',
        'jav&#x09;ascript:alert(1)', "\u{A0}javascript:alert(1)", "\u{FEFF}javascript:alert(1)", 'file:///etc/passwd', 'sheet://javascript:alert(1)', '//ornek.com/x', 'https://ornek.com/"onmouseover="alert(1)'];
    foreach ($adresler as $adres) {
        $kitap = new PHPExcel();
        $kitap->getActiveSheet()->setCellValue('A1', 'x')->getCell('A1')->getHyperlink()->setUrl($adres);
        $belge = new DOMDocument();
        @$belge->loadHTML($kitap->toString('HTML'), LIBXML_NONET);
        foreach ((new DOMXPath($belge))->query('//a') as $a) {
            // Tarayıcının gördüğü hali: baştaki boşluk ve denetim karakterleri ile içteki sekme ve satır sonları atılır.
            $gorunen = strtolower(preg_replace('/[\t\r\n]/', '', ltrim($a->getAttribute('href'), "\0..\x20")));
            dogru($gorunen === '' || preg_match('~^(?:https?://|mailto:|ftp://|tel:|#|//)~', $gorunen), json_encode($adres) . ' → ' . $gorunen);
            dogru(!$a->hasAttribute('onmouseover'));
        }
    }
});

test('XSS: çok sayfalı HTML ve belge özellikleri', function () {
    // CVE-2025-22131 (sayfa adları), CVE-2024-56410 (özel özellikler), CVE-2024-45046 (stil bilgisi)
    $kitap = new PHPExcel();
    $kitap->getActiveSheet()->setTitle('<img src=x onerror=a()>');
    $kitap->createSheet()->setTitle('"><svg onload=a()>')->setCellValue('A1', 1);
    $kitap->getProperties()->setCustomProperty('<script>a()</script>', '<script>a()</script>')->setManager('"><script>a()</script>')->setLastModifiedBy('"><script>a()</script>');
    $kitap->getDefaultStyle()->getFont()->setName('x;}</style><script>a()</script>');
    $kitap->getSheet(0)->getStyle('A1')->getFont()->setName('x" onclick="a()');
    $kitap->getSheet(0)->setCellValue('A1', 1)->getComment('A1')->getText()->createTextRun('<script>a()</script>');
    foreach ([true, false] as $tumu) {
        $yazici = new PHPExcel_Writer_HTML($kitap);
        $tumu ? $yazici->writeAllSheets() : $yazici->setSheetIndex(1);
        $dosya = gecici('cok.html');
        $yazici->save($dosya);
        $belge = new DOMDocument();
        @$belge->loadHTML(file_get_contents($dosya), LIBXML_NONET);
        $yol = new DOMXPath($belge);
        esit(0, $yol->query('//script | //svg | //img | //@*[starts-with(name(), "on")]')->length);
        esit(false, strpos(file_get_contents($dosya), '<script'));
    }
});

test('XSS: HTML çıktısında hiçbir metin etikete dönüşmez', function () {
    $kotu = ['<script>alert(1)</script>', '"><img src=x onerror=alert(1)>', "' onmouseover='alert(1)", 'javascript:alert(1)', '</style><script>alert(1)</script>', '</title><script>alert(1)</script>', '&lt;script&gt;', "\u{2028}<svg/onload=alert(1)>"];
    foreach ($kotu as $metin) {
        $kitap = new PHPExcel();
        $sayfa = $kitap->getActiveSheet();
        $kitap->getProperties()->setTitle($metin)->setCreator($metin)->setKeywords($metin)->setDescription($metin)->setCompany($metin)->setCategory($metin);
        $sayfa->setTitle(trim(substr(str_replace(['/', '\\', '*', '?', ':', '[', ']'], '', $metin), 0, 28), "'"));
        $sayfa->setCellValueExplicit('A1', $metin, 's');
        $sayfa->getCell('A2')->setValueExplicit('köprü', 's');
        $sayfa->getCell('A2')->getHyperlink()->setUrl($metin)->setTooltip($metin);
        $sayfa->getComment('A3')->setAuthor($metin)->getText()->createTextRun($metin);
        $sayfa->setCellValue('A3', 1)->getStyle('A3')->getNumberFormat()->setFormatCode('0"' . str_replace('"', '', $metin) . '"');
        $sayfa->getStyle('A1')->getFont()->setName($metin);
        $zengin = new PHPExcel_RichText();
        $zengin->createTextRun($metin)->getFont()->setName($metin);
        $sayfa->setCellValue('A4', $zengin);
        $sayfa->getHeaderFooter()->setOddHeader('&C' . $metin)->setOddFooter($metin);
        $resim = new PHPExcel_Worksheet_MemoryDrawing();
        $resim->setName($metin)->setDescription($metin);
        if (function_exists('imagecreatetruecolor')) {
            $resim->setImageResource(imagecreatetruecolor(1, 1))->setRenderingFunction(PHPExcel_Worksheet_MemoryDrawing::RENDERING_PNG)->setMimeType('image/png')->setCoordinates('B1')->setWorksheet($sayfa);
        }
        // Hem kurulan hem dosyadan geri okunan kitap
        foreach ([$kitap, PHPExcel_IOFactory::loadString($kitap->toString('Excel2007'))] as $k) {
            $html = $k->toString('HTML');
            $belge = new DOMDocument();
            @$belge->loadHTML($html, LIBXML_NONET);
            $yol = new DOMXPath($belge);
            esit(0, $yol->query('//script | //svg | //iframe | //object')->length, $metin);
            esit(0, $yol->query('//@*[starts-with(name(), "on")]')->length, $metin);
            foreach ($yol->query('//@href | //@src') as $adres) {
                dogru(preg_match('~^(?:https?:|mailto:|ftp:|tel:|#|data:image/(?:png|jpeg|gif|bmp|webp|svg\+xml|x-emf|x-wmf|tiff);|[^:]*$)~i', trim($adres->nodeValue)), $metin . ' → ' . $adres->nodeValue);
            }
        }
    }
});

test('CSV: formül enjeksiyonu', function () {
    $kitap = new PHPExcel();
    $sayfa = $kitap->getActiveSheet();
    foreach (["=cmd|' /C calc'!A0", '+1+cmd', '-2+3', '@SUM(1)', "\t=1", "\r=1", ' =1', '-5', '＝1+1'] as $i => $metin) {
        $sayfa->setCellValueExplicit('A' . ($i + 1), $metin, 's');
    }
    $sayfa->setCellValue('B1', -5);
    $yazici = new PHPExcel_Writer_CSV($kitap);
    dogru(strpos($yazici->toString(), "\"=cmd|") !== false, 'varsayılan çıktı değişmemeli');
    $satirlar = explode("\n", $yazici->setEscapeFormulas(true)->toString());
    foreach (["=cmd|' /C calc'!A0", '+1+cmd', '-2+3', '@SUM(1)', "\t=1"] as $i => $metin) {
        esit("\"'" . $metin . '"', explode(',"', $satirlar[$i])[0], $metin);
    }
    esit('"-5"', '"' . explode(',"', $satirlar[0])[1], 'negatif sayıya dokunulmaz');
    // Okurken de "=" metin kalır; dosyayı yükleyen kişi formül çalıştıramaz.
    $okunan = (new PHPExcel_Reader_CSV())->loadString("=HYPERLINK(\"http://kotu\"),=1+1\n")->getActiveSheet();
    esit(['s', 's'], [$okunan->getCell('A1')->getDataType(), $okunan->getCell('B1')->getDataType()]);
});

test('serileştirme kapalı', function () {
    $kitap = new PHPExcel();
    $sayfa = $kitap->getActiveSheet();
    foreach ([$kitap, $sayfa, $sayfa->getCell('A1'), $kitap->getNativeWorkbook()] as $nesne) {
        hata(Exception::class, function () use ($nesne) { serialize($nesne); });
    }
    foreach (['PHPExcel', 'PHPExcel_Worksheet', 'PHPExcel_Cell'] as $sinif) {
        hata(Exception::class, function () use ($sinif) { unserialize('O:' . strlen($sinif) . ':"' . $sinif . '":0:{}'); });
    }
    // Yıkıcısı olan sınıf yok: unserialize() bu paketle dosya silme ya da yazma zinciri kuramaz.
    foreach (get_declared_classes() as $sinif) {
        $r = new ReflectionClass($sinif);
        if (strncmp($sinif, 'PHPExcel', 8) === 0 || strncmp($sinif, 'SharpExcel\\', 11) === 0) {
            foreach (['__destruct', '__invoke', '__call', '__get'] as $yontem) {
                dogru(!$r->hasMethod($yontem) || $r->isSubclassOf(Throwable::class), "$sinif::$yontem");
            }
        }
    }
});

test('sınıf ve işlev adı enjeksiyonu', function () {
    foreach (['../../etc', 'Excel2007;phpinfo()', "CSV\0", 'IReadFilter', 'Abstract', 'stdClass', ''] as $tur) {
        hata(PHPExcel_Reader_Exception::class, function () use ($tur) { PHPExcel_IOFactory::createReader($tur); });
        hata(PHPExcel_Reader_Exception::class, function () use ($tur) { PHPExcel_IOFactory::createWriter(new PHPExcel(), $tur); });
    }
    $resim = new PHPExcel_Worksheet_MemoryDrawing();
    foreach (['system', 'phpinfo', 'unlink', 'assert'] as $islev) {
        hata(PHPExcel_Exception::class, function () use ($resim, $islev) { $resim->setRenderingFunction($islev); });
    }
    foreach (['system', '__construct', 'WEBSERVICE', 'CALL', 'EXEC'] as $islev) {
        hata(Throwable::class, function () use ($islev) { PHPExcel_Calculation_MathTrig::$islev('id'); });
        $sonuc = null;
        try {
            $sonuc = PHPExcel_Calculation::getInstance()->calculateFormula("=$islev(\"id\")");
        } catch (PHPExcel_Calculation_Exception $e) {
        }
        dogru($sonuc === null || $sonuc === '#NAME?', $islev);
    }
});

test('dosyadaki bağlantılar izlenmez', function () {
    // Bağlı resim, dış çalışma kitabı, WEBSERVICE: okurken ve hesaplarken hiçbir yere istek gitmez.
    $sunucu = stream_socket_server('tcp://127.0.0.1:0', $no, $hata);
    $adres = 'http://' . stream_socket_get_name($sunucu, false) . '/x.png';
    $html = gecici('bagli.html');
    file_put_contents($html, "<html><head><link rel=\"stylesheet\" href=\"$adres\"></head><body><img src=\"$adres\"><table background=\"$adres\"><tr><td><img src=\"$adres\">a</td></tr></table></body></html>");
    PHPExcel_IOFactory::load($html);
    $kitap = new PHPExcel();
    $kitap->getActiveSheet()->setCellValue('A1', "=WEBSERVICE(\"$adres\")")->setCellValue('A2', "=IMAGE(\"$adres\")")->setCellValue('A3', "='[$adres]S'!A1");
    foreach (['A1', 'A2', 'A3'] as $h) {
        try {
            $kitap->getActiveSheet()->getCell($h)->getCalculatedValue();
        } catch (PHPExcel_Exception $e) {
        }
    }
    stream_set_blocking($sunucu, false);
    esit(false, @stream_socket_accept($sunucu, 0), 'sunucuya bağlantı geldi');
    fclose($sunucu);
});

test('sıkıştırma bombası ve bozuk dosyalar', function () {
    $kitap = new PHPExcel();
    $sayfa = $kitap->getActiveSheet();
    for ($i = 1; $i <= 2000; ++$i) {
        $sayfa->setCellValue('A' . $i, str_repeat('0', 5000) . $i);
    }
    foreach (['Excel2007', 'OOCalc'] as $tur) {
        $veri = $kitap->toString($tur === 'OOCalc' ? 'OpenDocument' : $tur);
        dogru(strlen($veri) < 300000);
        $okuyucu = PHPExcel_IOFactory::createReader($tur)->setMaxExpandedSize(1000000);
        hata(PHPExcel_Reader_Exception::class, function () use ($okuyucu, $veri) { $okuyucu->loadString($veri); }, 'expands');
    }
    mt_srand(7);
    foreach (['Excel2007', 'Excel5', 'OpenDocument'] as $tur) {
        $iyi = (new PHPExcel())->toString($tur);
        for ($i = 0; $i < 300; ++$i) {
            $kotu = $iyi;
            for ($k = mt_rand(1, 8); $k > 0; --$k) {
                $kotu[mt_rand(0, strlen($kotu) - 1)] = chr(mt_rand(0, 255));
            }
            try {
                PHPExcel_IOFactory::loadString($kotu)->getActiveSheet()->toArray();
            } catch (PHPExcel_Exception $e) {
            }
        }
    }
    dogru(true);
});

test('tek hücrelik formülle takılma ya da taşma olmaz', function () {
    // Her biri bir zamanlar dizinin dışını okuyan ya da hiç bitmeyen bir hesaptı.
    $formuller = [
        '=AGGREGATE(14,1,{3,1,2})' => '#VALUE!', '=AGGREGATE(19,1,{3,1,2})' => '#VALUE!',
        '=ACCRINTM(1,1E+300,0.1,1000,1)' => '#NUM!', '=PRICEMAT(1,1E+300,1,0.1,0.1,1)' => '#NUM!', '=YIELDMAT(1,1E+300,1,0.1,100,1)' => '#NUM!',
        '=CUMIPMT(1,1E+300,1,1E+300,1E+300,0)' => '#NUM!', '=CUMPRINC(1,1E+300,1,1E+300,1E+300,0)' => '#NUM!', '=BINOM.INV(1E+300,0.5,0.5)' => '#NUM!',
        '=LCM(1E+300,7)' => '#NUM!', '=REPT("",2147483647)' => '', '=SMALL(MMULT({1E+300,1E+300;1E+300,1E+300},{1E+300,1;-1E+300,1}),1)' => '#NUM!',
    ];
    $satirlar = '';
    foreach (array_keys($formuller) as $i => $formul) {
        $satirlar .= '<row r="' . ($i + 1) . '"><c r="A' . ($i + 1) . '"><f>' . htmlspecialchars(substr($formul, 1), ENT_XML1) . '</f></c></row>';
    }
    $basla = microtime(true);
    $sayfa = PHPExcel_IOFactory::loadString(xlsx([], $satirlar))->getActiveSheet();
    foreach (array_values($formuller) as $i => $sonuc) {
        esit($sonuc, $sayfa->getCell('A' . ($i + 1))->getCalculatedValue(), array_keys($formuller)[$i]);
    }
    dogru(microtime(true) - $basla < 30, 'süre');
});

test('bozuk bir hücreye bağlı uzun sütunlar', function () {
    // Hata saklanmazsa her satır zinciri baştan yürür ve süre satır sayısının karesiyle büyür.
    foreach (['=A1', '=1+', '=A20000'] as $ilk) {
        $kitap = new PHPExcel();
        $sayfa = $kitap->getActiveSheet();
        $veri = [[$ilk]];
        for ($i = 1; $i < 20000; ++$i) {
            $veri[] = ["=A$i+1"];
        }
        $sayfa->fromArray($veri);
        $basla = microtime(true);
        $kitap->toString('Excel2007');
        dogru(microtime(true) - $basla < 30, "$ilk: süre");  // karesel olsaydı iki dakikayı aşardı
        hata(PHPExcel_Calculation_Exception::class, function () use ($sayfa) {
            $sayfa->getCell('A20000')->getCalculatedValue();
        });
        $sayfa->setCellValue('A1', 1);
        esit(20000.0, $sayfa->getCell('A20000')->getCalculatedValue());
    }
});

test('her işlev, her tür değerle', function () {
    mt_srand(2026);
    $kitap = new PHPExcel();
    $sayfa = $kitap->getActiveSheet();
    $sayfa->fromArray([[1, 'bir', true], [2, 'iki', null], [3, '=1/0', '=A1+1'], ['=NA()', '5', -4.5]]);
    $degerler = ['1', '0', '-1', '2.5', '14', '19', '1E+300', '-1E+300', '1E-300', '2147483647', '""', '"a"', '"5"', '"*"', '"2026-12-24"', 'TRUE', 'NA()', '1/0', '', 'A1', 'F1',
        'A1:C4', 'A:A', '1:1', '{1,2;3,4}', '(A1:B2,C3)', 'Yok!A1', 'YOKFN(1)', 'INDIRECT("A1:B2")', 'A1:A3*2', '46015', '-A1:A3'];
    $sayi = 0;
    foreach (SharpExcel\Workbook::getFunctionNames() as $ad) {
        [$enAz, $enCok] = SharpExcel\Workbook::getFunctionArguments($ad);
        $enCok = $enCok < 0 ? $enAz + 3 : min($enCok, $enAz + 3);
        for ($n = $enAz; $n <= $enCok; ++$n) {
            for ($tur = 0; $tur < ($n === 0 ? 1 : 8); ++$tur) {
                $arg = [];
                for ($i = 0; $i < $n; ++$i) {
                    $arg[] = $degerler[mt_rand(0, count($degerler) - 1)];
                }
                $formul = "=$ad(" . implode(',', $arg) . ')';
                ++$sayi;
                try {
                    $sayfa->setCellValue('F1', $formul)->getCell('F1')->getCalculatedValue();
                } catch (PHPExcel_Calculation_Exception $e) {
                    dogru(!preg_match('/std::|internal|vector|basic_string|variant/', $e->getMessage()), "$formul → " . $e->getMessage());
                }
            }
        }
    }
    dogru($sayi > 5000);
});

test('open_basedir ve yazma izinleri', function () {
    $kod = 'require ' . var_export(dirname(__DIR__) . '/src/autoload.php', true) . ';'
        . 'try { PHPExcel_IOFactory::load("/etc/hostname"); echo "okundu"; } catch (PHPExcel_Reader_Exception $e) { echo "engellendi"; }'
        . 'try { PHPExcel_IOFactory::createWriter(new PHPExcel(), "CSV")->save("/tmp/../var/tmp/sharpexcel-kacak.csv"); echo " yazıldı"; } catch (PHPExcel_Writer_Exception $e) { echo " engellendi"; }';
    $uzantilar = [];
    foreach (['sharpexcel'] as $ad) {
        $uzantilar[] = '-d';
        $uzantilar[] = 'extension=' . (getenv('SHARPEXCEL_SO') ?: ini_get('extension_dir') . "/$ad.so");
    }
    if (!is_file(substr($uzantilar[1], 10))) {
        return;  // eklenti başka bir yoldan yüklendi: SHARPEXCEL_SO=... ile verin
    }
    $surec = proc_open(array_merge([PHP_BINARY, '-n'], $uzantilar, ['-d', 'open_basedir=' . dirname(__DIR__) . PATH_SEPARATOR . Test::$klasor, '-r', $kod]), [1 => ['pipe', 'w'], 2 => ['pipe', 'w']], $borular);
    $cikti = stream_get_contents($borular[1]) . stream_get_contents($borular[2]);
    proc_close($surec);
    esit('engellendi engellendi', trim($cikti));
});

test('sürekli çalışan süreçte durum sızmaz', function () {
    // Bir isteğin kitabı, istisnası ya da ayarı sonrakini etkilemez; bellek geri verilir.
    $once = SharpExcel\memory_usage();
    for ($i = 0; $i < 20; ++$i) {
        $kitap = new PHPExcel();
        $kitap->getActiveSheet()->setCellValue('A1', str_repeat('x', 10000));
        PHPExcel_IOFactory::loadString($kitap->toString('Excel2007'));
        $kitap->disconnectWorksheets();
        unset($kitap);
    }
    gc_collect_cycles();
    dogru(SharpExcel\memory_usage() - $once < 200000, 'bellek: ' . (SharpExcel\memory_usage() - $once));
});
