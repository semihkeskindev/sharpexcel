<?php

/**
 * php tests/coverage.php clover.xml minimum
 *
 * Lists the lines of the PHP classes that no test reaches and fails if less than the minimum percentage is reached.
 * "make coverage" uses it.
 */

[, $report, $minimum] = $argv;
$total = $reached = 0;
foreach (simplexml_load_file($report)->xpath('//file') as $file) {
    $missing = [];
    foreach ($file->line as $line) {
        if ((string) $line['type'] !== 'stmt') {
            continue;
        }
        ++$total;
        if ((int) $line['count'] > 0) {
            ++$reached;
        } else {
            $missing[] = (int) $line['num'];
        }
    }
    if ($missing) {
        echo str_replace(dirname(__DIR__) . '/', '', (string) $file['name']), ': ', implode(',', $missing), "\n";
    }
}
$percentage = $total > 0 ? 100 * $reached / $total : 0;
printf("%d of %d lines: %.1f%%\n", $reached, $total, $percentage);
if ($percentage < (float) $minimum) {
    fwrite(STDERR, "Expected at least $minimum%\n");
    exit(1);
}
