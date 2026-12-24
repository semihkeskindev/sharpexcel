<?php

namespace SharpExcel\Tests;

/** Things in different files of the repository that have to agree. */
final class ProjectTest extends TestCase
{
    private const VERSIONS = [
        'ext/lib/CMakeLists.txt' => '/^project\(sharpexcel VERSION ([\d.]+)/m',
        'ext/php_sharpexcel.h' => '/^#define SHARPEXCEL_EXT_VERSION "([^"]+)"/m',
        'ext/composer.json' => '/"version": "([^"]+)"/',
    ];

    public function testVersionNumbersAreTheSame(): void
    {
        foreach (self::VERSIONS as $file => $pattern) {
            self::assertSame(1, preg_match($pattern, self::contents($file), $match), "No version number in $file");
            self::assertSame(\SharpExcel\VERSION, $match[1], $file);
        }
    }

    public function testGeneratedFilesAreCurrent(): void
    {
        $hash = sha1(str_replace("\r\n", "\n", self::contents('ext/sharpexcel.stub.php')));
        foreach (['ext/sharpexcel_arginfo.h', 'ext/sharpexcel_legacy_arginfo.h'] as $file) {
            self::assertStringContainsString("Stub hash: $hash ", self::contents($file), "Run \"make arginfo\": $file is not up to date");
        }
    }

    private static function contents(string $file): string
    {
        return file_get_contents(dirname(__DIR__) . '/' . $file);
    }
}
