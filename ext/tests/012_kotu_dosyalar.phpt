--TEST--
Zip bombası, DOCTYPE ve bozuk dosyalar
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel yüklü değil'); if (!extension_loaded('zlib')) die('skip zlib yok'); ?>
--INI--
memory_limit=256M
--FILE--
<?php
require __DIR__ . '/yardimci.inc';
/** Sıkıştırılmış verilerden zip üretir (zip eklentisi gerekmesin diye elle). */
function paket(array $dosyalar): string
{
    $govde = $dizin = '';
    foreach ($dosyalar as $ad => $icerik) {
        $sikisik = gzdeflate($icerik, 9);
        $ortak = pack('vvvvvVVVvv', 20, 0, 8, 0, 0, crc32($icerik), strlen($sikisik), strlen($icerik), strlen($ad), 0);
        $dizin .= "PK\x01\x02" . pack('v', 20) . substr($ortak, 0, 28) . pack('vvvVV', 0, 0, 0, 0, strlen($govde)) . $ad;
        $govde .= "PK\x03\x04" . $ortak . $ad . $sikisik;
    }

    return $govde . $dizin . "PK\x05\x06" . pack('vvvvVVv', 0, 0, count($dosyalar), count($dosyalar), strlen($dizin), strlen($govde), 0);
}
function xlsx(string $sayfa, string $on = ''): string
{
    $ad = 'http://schemas.openxmlformats.org/';

    return paket([
        '[Content_Types].xml' => '<Types xmlns="' . $ad . 'package/2006/content-types"/>',
        '_rels/.rels' => '<Relationships xmlns="' . $ad . 'package/2006/relationships"><Relationship Id="rId1" Type="' . $ad . 'officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>',
        'xl/workbook.xml' => $on . '<workbook xmlns="' . $ad . 'spreadsheetml/2006/main" xmlns:r="' . $ad . 'officeDocument/2006/relationships"><sheets><sheet name="S" sheetId="1" r:id="rId1"/></sheets></workbook>',
        'xl/_rels/workbook.xml.rels' => '<Relationships xmlns="' . $ad . 'package/2006/relationships"><Relationship Id="rId1" Type="' . $ad . 'officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/></Relationships>',
        'xl/worksheets/sheet1.xml' => '<worksheet xmlns="' . $ad . 'spreadsheetml/2006/main"><sheetData>' . $sayfa . '</sheetData></worksheet>',
    ]);
}
$hucre = '<row r="1"><c r="A1" t="inlineStr"><is><t>tamam</t></is></c></row>';
echo SharpExcel\Workbook::fromString(xlsx($hucre))->getSheet(0)->getValue('A1'), "\n";
// 50 MB boşluk içeren, sıkışınca birkaç on KB olan sayfa
$bomba = xlsx($hucre . str_repeat(' ', 50 << 20));
echo strlen($bomba) < 100000 ? 'küçük' : 'büyük', "\n";
dene(function () use ($bomba) { SharpExcel\Workbook::fromString($bomba, '', ['maxExpandedSize' => 10 << 20]); });
// Belge türü tanımı hiç işlenmez: tanımladığı varlık açılmaz, gösterdiği dosya okunmaz.
$varlikli = str_replace('tamam', '[&a;&dosya;]', $hucre);
foreach (['', '<!DOCTYPE x [<!ENTITY a "aaaaaaaaaa"><!ENTITY dosya SYSTEM "file:///etc/passwd">]>', '<!DOCTYPE x SYSTEM "file:///etc/passwd">'] as $on) {
    dene(function () use ($varlikli, $on) { echo goster(SharpExcel\Workbook::fromString(xlsx($varlikli, $on))->getSheet(0)->getValue('A1')), ' '; });
}
// Her uzunlukta kesilmiş dosya: ya okunur ya ReaderException; başka bir şey olmaz.
$iyi = xlsx($hucre);
$sonuc = [];
for ($i = 0; $i < strlen($iyi); $i += 7) {
    try {
        SharpExcel\Workbook::fromString(substr($iyi, 0, $i));
        $sonuc['okundu'] = true;
    } catch (SharpExcel\ReaderException $e) {
        $sonuc['reddedildi'] = true;
    }
}
ksort($sonuc);
echo implode(' ', array_keys($sonuc)), "\n";
$s = SharpExcel\Workbook::fromString(xlsx('<row r="1048576"><c r="XFD1048576"><v>1</v></c></row>'))->getSheet(0);
echo goster($s->getDimension()), "\n";
$s = SharpExcel\Workbook::fromString(xlsx('<row r="1"><c r="XFE1"><v>1</v></c><c r="B1"><v>2</v></c></row><row r="99999999999"><c><v>3</v></c></row>'))->getSheet(0);
echo goster($s->getCells()), "\n";
?>
--EXPECT--
tamam
küçük
SharpExcel\ReaderException: The file expands to more than 10 MB; refusing to read it (see Reader::setMaxExpandedSize)
"[&a;&dosya;]" hata yok
"[&a;&dosya;]" hata yok
"[&a;&dosya;]" hata yok
reddedildi
[16384, 1048576, 16384, 1048576]
["A1", "B1", "A2"]
