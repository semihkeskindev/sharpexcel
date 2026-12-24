--TEST--
Rules, filters, comments, links, pictures and charts come back as they were set
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
require __DIR__ . '/helpers.inc';
$workbook = new SharpExcel\Workbook();
$s = $workbook->getSheet(0);
$s->fromArray([['Name', 'Amount'], ['a', 5], ['b', 50], ['c', 500], ['d', 7]]);
/** What $actual has in the places that $given names. */
$pick = function ($given, $actual) use (&$pick) {
    if (!is_array($given)) {
        return $actual;
    }
    $found = [];
    foreach ($given as $key => $value) {
        $found[$key] = array_key_exists($key, (array) $actual) ? $pick($value, $actual[$key]) : '(missing)';
    }

    return $found;
};
$check = function (string $what, array $given, array $actual) use ($pick) {
    $found = $pick($given, $actual);
    echo $what, ': ', $found === $given ? 'same' : show($found), "\n";
};
$rules = [
    ['type' => 'cellIs', 'operator' => 'between', 'formulas' => ['1', '9'], 'stopIfTrue' => true, 'priority' => 1, 'style' => ['font' => ['bold' => true]]],
    ['type' => 'top10', 'rank' => 3, 'percent' => true, 'bottom' => true, 'priority' => 2],
    ['type' => 'aboveAverage', 'aboveAverage' => false, 'equalAverage' => true, 'priority' => 3],
    ['type' => 'containsText', 'text' => 'a', 'formulas' => ['NOT(ISERROR(SEARCH("a",B2)))'], 'priority' => 4],
    ['type' => 'colorScale', 'thresholds' => [['type' => 'min', 'value' => ''], ['type' => 'percentile', 'value' => '50'], ['type' => 'max', 'value' => '']], 'colors' => ['FFF8696B', 'FFFFEB84', 'FF63BE7B'], 'priority' => 5],
    ['type' => 'dataBar', 'thresholds' => [['type' => 'num', 'value' => '0'], ['type' => 'num', 'value' => '100']], 'colors' => ['FF638EC6'], 'showValue' => false, 'priority' => 6],
    ['type' => 'iconSet', 'iconSet' => '3Arrows', 'reverseIcons' => true, 'thresholds' => [['type' => 'percent', 'value' => '0'], ['type' => 'percent', 'value' => '33'], ['type' => 'percent', 'value' => '67']], 'priority' => 7],
];
$s->setConditionals([['ranges' => 'B2:B5 D2', 'rules' => $rules], ['ranges' => 'A1']]);
$check('conditional formats', [['ranges' => 'B2:B5 D2', 'rules' => $rules]], $s->getConditionals());
$validations = [
    ['ranges' => 'A2:A5 C1', 'type' => 'list', 'formula1' => '"a,b"', 'allowBlank' => true, 'showDropDown' => true, 'showInputMessage' => true, 'showErrorMessage' => true, 'errorStyle' => 'information', 'errorTitle' => 'E', 'error' => 'e', 'promptTitle' => 'P', 'prompt' => 'p'],
    ['ranges' => 'B2', 'type' => 'decimal', 'operator' => 'notBetween', 'formula1' => '1', 'formula2' => '2'],
];
$s->setValidations($validations);
$check('validations', $validations, $s->getValidations());
$column = ['values' => ['a'], 'dateGroups' => [['year' => 2025, 'month' => 12, 'day' => 24, 'hour' => 1, 'minute' => 2, 'second' => 3]], 'blank' => true, 'conditions' => [], 'and' => false, 'dynamic' => '', 'top' => null];
$filter = ['range' => 'A1:B5', 'columns' => [1 => $column, 2 => ['values' => [], 'dateGroups' => [], 'blank' => false, 'conditions' => [['operator' => 'greaterThan', 'value' => '6'], ['operator' => 'lessThan', 'value' => '100']], 'and' => true, 'dynamic' => '', 'top' => null]]];
$s->setAutoFilter($filter);
$check('filter', $filter, $s->getAutoFilter());
$filter = ['range' => 'A1:B5', 'columns' => [2 => ['top' => ['count' => 2.0, 'percent' => false, 'bottom' => false]]]];
$s->setAutoFilter($filter);
$check('top filter', $filter, $s->getAutoFilter());
$s->applyAutoFilter();
echo 'hidden rows: ', implode(' ', array_keys(array_filter($s->getRows(), function ($row) { return !$row['visible']; }))), "\n";
$s->setAutoFilter(['range' => 'A1:B5', 'columns' => [1 => ['top' => ['count' => INF]], 2 => ['dynamic' => 'aboveAverage']]]);
echo show($s->getAutoFilter()['columns'][1]['top']), ' ', $s->getAutoFilter()['columns'][2]['dynamic'], "\n";
$s->setAutoFilter(null);
var_dump($s->getAutoFilter());
$comment = ['author' => 'Ann', 'width' => 200, 'height' => 100, 'visible' => true, 'fillColor' => 'FFFFEEDD'];
$s->setComment('B2', ['text' => 'plain'] + $comment);
$s->setComment('B3', ['text' => ['a', ['text' => 'b', 'font' => ['bold' => true]]], 'width' => 1, 'height' => 99999]);
$check('comment', $comment, $s->getComments()['B2']);
echo show([$s->getComments()['B3']['text'][1]['font']['bold'], $s->getComments()['B3']['width'], $s->getComments()['B3']['height'], $s->getComments()['B2']['text'][0]['text']]), "\n";
$s->setComment('B2', null);
echo show(array_keys($s->getComments())), "\n";
$s->setHyperlink('A2', 'https://example.com/', 'tip');
$s->setHyperlink('A3', 'https://example.com/a');
$s->setHyperlink('A3', '');
echo show($s->getHyperlinks()), "\n";
$png = base64_decode('iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAIAAAB7QOjdAAAAD0lEQVR4nGP4z8AARAwABv0B/6qHV6kAAAAASUVORK5CYII=');
$drawing = ['name' => 'Logo', 'description' => 'text', 'data' => $png, 'extension' => 'png', 'cell' => 'C2', 'offsetX' => 5, 'offsetY' => 6, 'width' => 30, 'height' => 10, 'rotation' => 90];
$s->setDrawings([$drawing, ['data' => $png], ['data' => $png, 'width' => 40], ['data' => $png, 'height' => 40], ['data' => $png, 'width' => 99999, 'height' => 5, 'offsetX' => -1, 'rotation' => 1000]]);
$check('drawing', $drawing, $s->getDrawings()[0]);
foreach (array_slice($s->getDrawings(), 1) as $d) {
    echo $d['cell'], ' ', $d['width'], 'x', $d['height'], ' ', $d['offsetX'], ' ', $d['rotation'], "\n";
}
$chart = ['name' => 'c', 'type' => 'column', 'title' => 'T', 'xAxisTitle' => 'X', 'yAxisTitle' => 'Y', 'yAxisFormat' => '0.0', 'legend' => 'tr', 'showValues' => true, 'showPercent' => true, 'topLeft' => 'D2', 'bottomRight' => 'K17', 'series' => [
    ['name' => 'Worksheet!$B$1', 'categories' => 'Worksheet!$A$2:$A$5', 'values' => 'Worksheet!$B$2:$B$5', 'color' => 'FFFF0000', 'type' => 'column'], ['name' => '', 'categories' => '', 'values' => 'Worksheet!$B$2:$B$5', 'color' => null, 'type' => 'line'],
]];
$s->setCharts([$chart]);
$check('chart', $chart, $s->getCharts()[0]);
echo "errors\n";
foreach ([
    function () use ($s) { $s->setConditionals([['rules' => []]]); }, function () use ($s) { $s->setConditionals([['ranges' => 'A1', 'rules' => 'x']]); }, function () use ($s) { $s->setConditionals([['ranges' => 'A1', 'rules' => [['type' => 'guess']]]]); },
    function () use ($s) { $s->setValidations([['ranges' => 'A1', 'type' => 'guess']]); }, function () use ($s) { $s->setValidations(['x']); }, function () use ($s) { $s->setAutoFilter(['range' => 'x']); },
    function () use ($s) { $s->setAutoFilter(['range' => 'A1:B2', 'columns' => [0 => []]]); }, function () use ($s) { $s->setAutoFilter(['range' => 'A1:B2', 'columns' => [1 => ['conditions' => [['operator' => 'like']]]]]); },
    function () use ($s) { $s->setComment('A1', ['fillColor' => 'red']); }, function () use ($s) { $s->setDrawings([['data' => 'not a picture']]); }, function () use ($s, $png) { $s->setDrawings([['data' => $png, 'cell' => '?']]); },
    function () use ($s) { $s->setCharts([[]]); }, function () use ($s) { $s->setCharts([['type' => 'cake', 'series' => [[]]]]); }, function () use ($s) { $s->setCharts([['legend' => 'x']]); }, function () use ($s) { $s->setCharts([['series' => ['x']]]); },
] as $call) {
    attempt($call);
}
?>
--EXPECT--
conditional formats: same
validations: same
filter: same
top filter: same
hidden rows: 2 5
[count: f10, percent: false, bottom: false] aboveAverage
NULL
comment: same
[true, 10, 5000, "plain"]
["B3"]
[A2: [url: "https://example.com/", tooltip: "tip"]]
drawing: same
A1 2x1 0 0
A1 40x20 0 0
A1 80x40 0 0
A1 30000x5 0 360
chart: same
errors
SharpExcel\Exception: Empty cell range
SharpExcel\Exception: Expected an array for rules, got string
SharpExcel\Exception: Invalid value for 'type': 'guess'
SharpExcel\Exception: Invalid value for 'type': 'guess'
SharpExcel\Exception: Expected an array for validation, got string
SharpExcel\Exception: Invalid cell range: 'x'
SharpExcel\Exception: Filter column out of range
SharpExcel\Exception: Invalid value for 'operator': 'like'
SharpExcel\Exception: Invalid color: 'red' (expected RRGGBB or AARRGGBB)
SharpExcel\Exception: Unsupported or corrupt image (expected PNG, JPEG, GIF or BMP)
SharpExcel\Exception: Invalid cell coordinate: '?'
SharpExcel\Exception: Chart has no series
SharpExcel\Exception: Invalid value for 'type': 'cake'
SharpExcel\Exception: Invalid value for 'legend': 'x'
SharpExcel\Exception: Expected an array for series, got string
