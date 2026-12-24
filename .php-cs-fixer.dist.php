<?php

$files = PhpCsFixer\Finder::create()
    ->in([__DIR__ . '/src', __DIR__ . '/tests'])
    ->append([__DIR__ . '/bin/sharpexcel-install', __FILE__]);

return (new PhpCsFixer\Config())
    ->setFinder($files)
    ->setRules([
        '@PSR12' => true,
        'array_syntax' => ['syntax' => 'short'],
        'blank_line_before_statement' => ['statements' => ['return']],
        'concat_space' => ['spacing' => 'one'],
        'no_extra_blank_lines' => true,
        'no_unused_imports' => true,
        'ordered_imports' => true,
        'phpdoc_trim' => true,
        'single_quote' => true,
        'trailing_comma_in_multiline' => true,
        // PHPExcel's interface has no type declarations or visibility for constants, and PHP 7.4 has to run it.
        'visibility_required' => ['elements' => ['method', 'property']],
    ])
    ->setCacheFile(__DIR__ . '/build/php-cs-fixer.cache');
