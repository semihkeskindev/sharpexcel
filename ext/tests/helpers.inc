<?php

/** Shows a value on one line in a way that reveals its type. */
function show($value): string
{
    if (is_array($value)) {
        $isList = array_keys($value) === range(0, count($value) - 1);
        $items = [];
        foreach ($value as $key => $item) {
            $items[] = ($isList ? '' : $key . ': ') . show($item);
        }

        return '[' . implode(', ', $items) . ']';
    }
    if (is_string($value)) {
        return '"' . addcslashes($value, "\0..\37\"\\") . '"';
    }
    if ($value === null || is_bool($value)) {
        return $value === null ? 'null' : ($value ? 'true' : 'false');
    }

    return is_object($value) ? get_class($value) : (is_float($value) ? 'f' : '') . $value;
}

/** Tries the call and prints the exception with its class. */
function attempt(callable $f): void
{
    try {
        $f();
        echo "no error\n";
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
