--TEST--
Zip bombs, DOCTYPE and damaged files
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); if (!extension_loaded('zlib')) die('skip zlib is not loaded'); ?>
--INI--
memory_limit=256M
--FILE--
<?php
require __DIR__ . '/helpers.inc';
/** Builds a zip from compressed data (by hand, so that the zip extension is not needed). */
function archive(array $files): string
{
    $body = $directory = '';
    foreach ($files as $name => $content) {
        $compressed = gzdeflate($content, 9);
        $common = pack('vvvvvVVVvv', 20, 0, 8, 0, 0, crc32($content), strlen($compressed), strlen($content), strlen($name), 0);
        $directory .= "PK\x01\x02" . pack('v', 20) . substr($common, 0, 28) . pack('vvvVV', 0, 0, 0, 0, strlen($body)) . $name;
        $body .= "PK\x03\x04" . $common . $name . $compressed;
    }

    return $body . $directory . "PK\x05\x06" . pack('vvvvVVv', 0, 0, count($files), count($files), strlen($directory), strlen($body), 0);
}
function xlsx(string $sheet, string $prolog = ''): string
{
    $name = 'http://schemas.openxmlformats.org/';

    return archive([
        '[Content_Types].xml' => '<Types xmlns="' . $name . 'package/2006/content-types"/>',
        '_rels/.rels' => '<Relationships xmlns="' . $name . 'package/2006/relationships"><Relationship Id="rId1" Type="' . $name . 'officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>',
        'xl/workbook.xml' => $prolog . '<workbook xmlns="' . $name . 'spreadsheetml/2006/main" xmlns:r="' . $name . 'officeDocument/2006/relationships"><sheets><sheet name="S" sheetId="1" r:id="rId1"/></sheets></workbook>',
        'xl/_rels/workbook.xml.rels' => '<Relationships xmlns="' . $name . 'package/2006/relationships"><Relationship Id="rId1" Type="' . $name . 'officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/></Relationships>',
        'xl/worksheets/sheet1.xml' => '<worksheet xmlns="' . $name . 'spreadsheetml/2006/main"><sheetData>' . $sheet . '</sheetData></worksheet>',
    ]);
}
$cell = '<row r="1"><c r="A1" t="inlineStr"><is><t>okay</t></is></c></row>';
echo SharpExcel\Workbook::fromString(xlsx($cell))->getSheet(0)->getValue('A1'), "\n";
// A sheet with 50 MB of spaces that compresses to a few dozen KB
$bomb = xlsx($cell . str_repeat(' ', 50 << 20));
echo strlen($bomb) < 100000 ? 'small' : 'large', "\n";
attempt(function () use ($bomb) { SharpExcel\Workbook::fromString($bomb, '', ['maxExpandedSize' => 10 << 20]); });
// The document type definition is never processed: the entity it defines is not expanded and the file it points
// to is not read.
$withEntities = str_replace('okay', '[&a;&file;]', $cell);
foreach (['', '<!DOCTYPE x [<!ENTITY a "aaaaaaaaaa"><!ENTITY file SYSTEM "file:///etc/passwd">]>', '<!DOCTYPE x SYSTEM "file:///etc/passwd">'] as $prolog) {
    attempt(function () use ($withEntities, $prolog) { echo show(SharpExcel\Workbook::fromString(xlsx($withEntities, $prolog))->getSheet(0)->getValue('A1')), ' '; });
}
// A file truncated at every length: it is read or gives a ReaderException; nothing else happens.
$good = xlsx($cell);
$result = [];
for ($i = 0; $i < strlen($good); $i += 7) {
    try {
        SharpExcel\Workbook::fromString(substr($good, 0, $i));
        $result['read'] = true;
    } catch (SharpExcel\ReaderException $e) {
        $result['rejected'] = true;
    }
}
ksort($result);
echo implode(' ', array_keys($result)), "\n";
$s = SharpExcel\Workbook::fromString(xlsx('<row r="1048576"><c r="XFD1048576"><v>1</v></c></row>'))->getSheet(0);
echo show($s->getDimension()), "\n";
$s = SharpExcel\Workbook::fromString(xlsx('<row r="1"><c r="XFE1"><v>1</v></c><c r="B1"><v>2</v></c></row><row r="99999999999"><c><v>3</v></c></row>'))->getSheet(0);
echo show($s->getCells()), "\n";
?>
--EXPECT--
okay
small
SharpExcel\ReaderException: The file expands to more than 10 MB; refusing to read it (see Reader::setMaxExpandedSize)
"[&a;&file;]" no error
"[&a;&file;]" no error
"[&a;&file;]" no error
rejected
[16384, 1048576, 16384, 1048576]
["A1", "B1", "A2"]
