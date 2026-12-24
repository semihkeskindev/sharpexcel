--TEST--
Settings of the workbook, sheets, rows and columns: limits, partial changes and errors
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$workbook->createSheet('Other');
// Sets values and prints what became of them.
$change = function ($object, string $group, array $values) {
    $object->set($group, $values);
    echo $group, ': ', show(array_intersect_key($object->get($group), $values)), "\n";
};
echo "sheet\n";
$change($s, 'sheet', ['tabColor' => 'FF00FF00', 'showGridlines' => false, 'showHeadings' => false, 'showZeros' => false, 'rightToLeft' => true, 'zoomScale' => 1000, 'viewMode' => 'pageLayout', 'summaryBelow' => false,
    'summaryRight' => false, 'defaultColumnWidth' => 20.5, 'defaultRowHeight' => 1000, 'freezePane' => 'C3', 'selection' => 'D4:E5 F6', 'state' => 'hidden']);
$change($s, 'sheet', ['tabColor' => null, 'freezePane' => '', 'selection' => '', 'state' => 'visible', 'unknown' => 1]);
$change($s, 'page', ['orientation' => 'landscape', 'paperSize' => 9, 'scale' => 5, 'fitToPage' => true, 'fitToWidth' => -1, 'fitToHeight' => 99999, 'horizontalCentered' => true, 'verticalCentered' => true, 'printGridlines' => true,
    'printHeadings' => true, 'firstPageNumber' => 3, 'printArea' => ['A1:B2', 'D4'], 'repeatRows' => [3, 1], 'repeatColumns' => [2, 2]]);
$change($s, 'page', ['printArea' => [], 'repeatRows' => null, 'repeatColumns' => [0, 5]]);
$change($s, 'margins', ['left' => 0.5, 'right' => 100, 'top' => -1, 'bottom' => NAN, 'header' => '0.25']);
$change($s, 'headerFooter', ['oddHeader' => '&Lleft', 'oddFooter' => '&P', 'evenHeader' => 'e', 'evenFooter' => 'f', 'firstHeader' => 'g', 'firstFooter' => 'h', 'differentOddEven' => true, 'differentFirst' => true]);
$change($s, 'breaks', ['rows' => [9, 3], 'columns' => [2]]);
$change($s, 'breaks', ['rows' => [], 'columns' => 'nothing']);
$s->set('protectedRanges', [['name' => 'Input', 'ranges' => 'A1:B2,D4', 'password' => 'DAA7']]);
echo show($s->get('protectedRanges')), "\n";
$s->set('protection', ['sheet' => true, 'objects' => true, 'scenarios' => true, 'password' => 'daa7', 'sort' => true, 'formatCells' => false]);
$protection = $s->get('protection');
echo show([$protection['sheet'], $protection['objects'], $protection['scenarios'], $protection['password'], $protection['sort'], $protection['formatCells'], $protection['autoFilter']]), "\n";
echo "workbook\n";
$change($workbook, 'properties', ['creator' => 'Ann', 'lastModifiedBy' => 'Bob', 'title' => 'T', 'subject' => 'S', 'description' => 'D', 'keywords' => 'K', 'category' => 'C', 'company' => 'I', 'manager' => 'M', 'created' => 1, 'modified' => PHP_INT_MAX,
    'custom' => [['name' => 's', 'value' => 'x'], ['name' => 'b', 'type' => 'b', 'value' => 1], ['name' => 'i', 'type' => 'i', 'value' => '5'], ['name' => 'f', 'type' => 'f', 'value' => 0.5], ['name' => 'd', 'type' => 'd', 'value' => 86400], ['name' => 'none']]]);
$change($workbook, 'security', ['lockStructure' => true, 'lockWindows' => true, 'password' => 'DAA7']);
$change($workbook, 'format', ['language' => 'de', 'date1904' => true, 'phpStyle' => true, 'decimalSeparator' => '', 'thousandsSeparator' => '']);
$change($workbook, 'format', ['decimalSeparator' => 'much too long', 'thousandsSeparator' => ' ', 'date1904' => false]);
echo "rows and columns\n";
$s->setRow(2, ['height' => 1000, 'visible' => false, 'outlineLevel' => 7, 'collapsed' => true]);
$s->setColumn(3, ['width' => NAN, 'autoSize' => true, 'visible' => false, 'outlineLevel' => 0, 'style' => 0]);
echo show($s->getRow(2)), "\n", show($s->getColumn(3)), "\n", show(array_keys($s->getRows())), show(array_keys($s->getColumns())), "\n";
echo show($s->getRow(99)), "\n";
echo "errors\n";
foreach ([
    function () use ($s) { $s->get('nothing'); }, function () use ($s) { $s->set('nothing', []); }, function () use ($workbook) { $workbook->get('nothing'); }, function () use ($workbook) { $workbook->set('nothing', []); },
    function () use ($s) { $s->setRow(2, ['outlineLevel' => 8]); }, function () use ($s) { $s->setColumn(2, ['outlineLevel' => -1]); }, function () use ($s) { $s->setRow(1, ['style' => 99]); }, function () use ($s) { $s->setColumn(1, ['style' => -1]); }, function () use ($s) { $s->setStyleIndex('A1', 99); }, function () use ($workbook) { $workbook->getStyleByIndex(99); },
    function () use ($s) { $s->setRow(0, []); }, function () use ($s) { $s->setColumn(16385, []); }, function () use ($s) { $s->set('page', ['repeatRows' => [1, 1048577]]); }, function () use ($s) { $s->set('breaks', ['rows' => [0]]); },
    function () use ($s) { $s->set('page', ['printArea' => 'A1']); }, function () use ($s) { $s->set('sheet', ['viewMode' => 'sideways']); }, function () use ($s) { $s->set('protection', ['password' => '123456789']); },
    function () use ($s) { $s->set('protectedRanges', [['name' => 'x']]); }, function () use ($s) { $s->set('protectedRanges', ['x']); }, function () use ($workbook) { $workbook->set('properties', ['custom' => [['value' => 1]]]); },
    function () use ($workbook) { $workbook->set('properties', ['custom' => 'x']); }, function () use ($s) { $s->set('sheet', ['freezePane' => 'nowhere']); }, function () use ($s) { $s->set('sheet', ['tabColor' => 'red']); },
    function () use ($workbook) { $workbook->set('format', ['language' => 'xx']); },
] as $call) {
    attempt($call);
}
?>
--EXPECT--
sheet
sheet: [state: "hidden", tabColor: "FF00FF00", showGridlines: false, showHeadings: false, showZeros: false, rightToLeft: true, zoomScale: 400, viewMode: "pageLayout", summaryBelow: false, summaryRight: false, defaultColumnWidth: f20.5, defaultRowHeight: f409.5, freezePane: "C3", selection: "D4:E5"]
sheet: [state: "visible", tabColor: null, freezePane: "", selection: "D4:E5"]
page: [orientation: "landscape", paperSize: 9, scale: 10, fitToPage: true, fitToWidth: 0, fitToHeight: 32767, horizontalCentered: true, verticalCentered: true, printGridlines: true, printHeadings: true, firstPageNumber: 3, printArea: ["A1:B2", "D4"], repeatRows: [1, 3], repeatColumns: [2, 2]]
page: [printArea: [], repeatRows: null, repeatColumns: null]
margins: [left: f0.5, right: f49, top: f0, bottom: f0, header: f0.25]
headerFooter: [oddHeader: "&Lleft", oddFooter: "&P", evenHeader: "e", evenFooter: "f", firstHeader: "g", firstFooter: "h", differentOddEven: true, differentFirst: true]
breaks: [rows: [3, 9], columns: [2]]
breaks: [rows: [], columns: [2]]
[[name: "Input", ranges: "A1:B2 D4", password: "DAA7"]]
[true, true, true, "DAA7", true, false, true]
workbook
properties: [creator: "Ann", lastModifiedBy: "Bob", title: "T", subject: "S", description: "D", keywords: "K", category: "C", company: "I", manager: "M", created: 1, modified: 253402300799, custom: [[name: "s", value: "x", type: "s"], [name: "b", value: true, type: "b"], [name: "i", value: f5, type: "i"], [name: "f", value: f0.5, type: "f"], [name: "d", value: 86400, type: "d"], [name: "none", value: "", type: "s"]]]
security: [lockStructure: true, lockWindows: true, password: "DAA7"]
format: [decimalSeparator: ",", thousandsSeparator: "", language: "de", date1904: true, phpStyle: true]
format: [decimalSeparator: "much too", thousandsSeparator: " ", date1904: false]
rows and columns
[height: f409.5, visible: false, outlineLevel: 7, collapsed: true, style: 0]
[width: f-1, autoSize: true, visible: false, outlineLevel: 0, collapsed: false, style: 0]
[2][3]
[height: f-1, visible: true, outlineLevel: 0, collapsed: false, style: 0]
errors
SharpExcel\Exception: Unknown settings group: 'nothing'
SharpExcel\Exception: Unknown settings group: 'nothing'
SharpExcel\Exception: Unknown settings group: 'nothing'
SharpExcel\Exception: Unknown settings group: 'nothing'
SharpExcel\Exception: Outline level must be between 0 and 7
SharpExcel\Exception: Outline level must be between 0 and 7
SharpExcel\Exception: Style index out of range
SharpExcel\Exception: Style index out of range
SharpExcel\Exception: Style index out of range: 99
SharpExcel\Exception: Style index out of range: 99
SharpExcel\Exception: Row out of range: 0
SharpExcel\Exception: Column out of range: 16385
SharpExcel\Exception: Out of range: repeatRows
SharpExcel\Exception: Page break position out of range
SharpExcel\Exception: Expected an array for printArea, got string
SharpExcel\Exception: Invalid value for 'viewMode': 'sideways'
SharpExcel\Exception: Password hash must be at most 8 hexadecimal digits
SharpExcel\Exception: Empty cell range
SharpExcel\Exception: Expected an array for protected range, got string
SharpExcel\Exception: Custom property has no name
SharpExcel\Exception: Expected an array for custom, got string
SharpExcel\Exception: Invalid cell coordinate: 'nowhere'
SharpExcel\Exception: Invalid color: 'red' (expected RRGGBB or AARRGGBB)
no error
