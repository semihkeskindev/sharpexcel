<?php

namespace SharpExcel\Tests;

/** Builds small xlsx files by hand, for content that no spreadsheet program would write. */
final class XlsxFile
{
    private const CELL = '<row r="1"><c r="A1" t="inlineStr"><is><t>okay</t></is></c></row>';

    /**
     * The smallest xlsx there can be.
     *
     * @param array<string, string> $extra     parts to add or replace
     * @param string                $sheetData content of <sheetData>
     * @param string                $afterData what follows <sheetData> in the sheet
     */
    public static function create(array $extra = [], string $sheetData = self::CELL, string $afterData = ''): string
    {
        $base = 'http://schemas.openxmlformats.org/';
        $names = 'xmlns="' . $base . 'spreadsheetml/2006/main" xmlns:r="' . $base . 'officeDocument/2006/relationships"';

        return self::zip($extra + [
            '[Content_Types].xml' => '<Types xmlns="' . $base . 'package/2006/content-types"/>',
            '_rels/.rels' => self::relationships(['rId1' => ['officeDocument', 'xl/workbook.xml']]),
            'xl/workbook.xml' => "<workbook $names><sheets><sheet name=\"S\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>",
            'xl/_rels/workbook.xml.rels' => self::relationships([
                'rId1' => ['worksheet', 'worksheets/sheet1.xml'],
                'rId2' => ['sharedStrings', 'sharedStrings.xml'],
            ]),
            'xl/sharedStrings.xml' => "<sst $names><si><t>shared</t></si></sst>",
            'xl/worksheets/sheet1.xml' => "<worksheet $names><sheetData>$sheetData</sheetData>$afterData</worksheet>",
        ]);
    }

    /** @param array<string, array> $relations id => [type, target, external?] */
    public static function relationships(array $relations): string
    {
        $xml = '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">';
        foreach ($relations as $id => $relation) {
            $xml .= '<Relationship Id="' . $id . '" Target="' . htmlspecialchars($relation[1]) . '"'
                . ' Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/' . $relation[0] . '"'
                . (empty($relation[2]) ? '' : ' TargetMode="External"') . '/>';
        }

        return $xml . '</Relationships>';
    }

    /**
     * Stores the files without compression, so that neither the zlib nor the zip extension is needed.
     *
     * @param array<string, string> $files
     */
    private static function zip(array $files): string
    {
        $body = $directory = '';
        foreach ($files as $name => $content) {
            $size = strlen($content);
            $header = pack('vvvvvVVVvv', 20, 0, 0, 0, 0, crc32($content), $size, $size, strlen($name), 0);
            $directory .= "PK\x01\x02" . pack('v', 20) . $header . pack('vvvVV', 0, 0, 0, 0, strlen($body)) . $name;
            $body .= "PK\x03\x04" . $header . $name . $content;
        }
        $count = count($files);

        return $body . $directory . "PK\x05\x06" . pack('vvvvVVv', 0, 0, $count, $count, strlen($directory), strlen($body), 0);
    }
}
