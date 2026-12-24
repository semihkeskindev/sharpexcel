<?php

namespace SharpExcel\Tests;

use ErrorException;
use Throwable;

abstract class TestCase extends \PHPUnit\Framework\TestCase
{
    /** @var string|null */
    private $directory;

    /** @var int what fails a test */
    public static $errorLevel = E_ALL;

    /** @var int */
    private $previousLevel;

    /**
     * Warnings, notices and deprecations fail the test in every version of PHPUnit. Newer versions turn them off
     * with error_reporting(), which would look to the handler as if "@" had been used.
     */
    protected function setUp(): void
    {
        $this->previousLevel = error_reporting(self::$errorLevel);
        set_error_handler(static function (int $level, string $message, string $file, int $line): bool {
            if (error_reporting() & $level) {
                throw new ErrorException($message, 0, $level, $file, $line);
            }

            return true;
        });
    }

    protected function tearDown(): void
    {
        restore_error_handler();
        error_reporting($this->previousLevel);
        if ($this->directory !== null) {
            self::delete($this->directory);
            $this->directory = null;
        }
    }

    private static function delete(string $path): void
    {
        if (!is_dir($path) || is_link($path)) {
            unlink($path);

            return;
        }
        chmod($path, 0700);
        foreach (array_diff(scandir($path), ['.', '..']) as $name) {
            self::delete("$path/$name");
        }
        rmdir($path);
    }

    /** A directory of the test's own that is deleted when the test ends. */
    protected function directory(): string
    {
        if ($this->directory === null) {
            $this->directory = sys_get_temp_dir() . '/sharpexcel-test-' . bin2hex(random_bytes(6));
            mkdir($this->directory, 0700);
        }

        return $this->directory;
    }

    /** Path of a temporary file. */
    protected function temporary(string $name): string
    {
        return $this->directory() . '/' . $name;
    }

    /** Path of the extension that is being tested, for starting another PHP process with it. */
    protected static function extension(): string
    {
        $file = getenv('SHARPEXCEL_SO') ?: ini_get('extension_dir') . '/sharpexcel.so';
        if (!is_file($file)) {
            self::markTestSkipped('Set SHARPEXCEL_SO to the path of sharpexcel.so to run this test.');
        }

        return $file;
    }

    /**
     * Runs a program.
     *
     * @param string[] $command
     * @param array<string, string>|null $environment
     * @return array{int, string} exit code, standard output and errors
     */
    protected static function execute(array $command, ?array $environment = null): array
    {
        $process = proc_open($command, [0 => ['file', '/dev/null', 'r'], 1 => ['pipe', 'w'], 2 => ['redirect', 1]], $pipes, null, $environment);
        $output = stream_get_contents($pipes[1]);
        fclose($pipes[1]);

        return [proc_close($process), $output];
    }

    /** The same value and type, except that 3 is accepted for 3.0 and floats may differ by a rounding error. */
    protected static function assertValue($expected, $actual, string $message = ''): void
    {
        if (is_float($expected) && is_numeric($actual)) {
            self::assertEqualsWithDelta($expected, (float) $actual, 1e-9 * max(1, abs($expected)), $message);
        } else {
            self::assertSame($expected, $actual, $message);
        }
    }

    /**
     * The same value, whatever the type of a number is: PHPExcel returns 6, 6.0 or "6" depending on where the number
     * comes from. Text such as "007" and booleans still have to be exactly the same.
     */
    protected static function assertLike($expected, $actual, string $message = ''): void
    {
        self::assertSame(self::plainNumbers($expected), self::plainNumbers($actual), $message);
    }

    private static function plainNumbers($value)
    {
        if (is_array($value)) {
            return array_map([self::class, 'plainNumbers'], $value);
        }
        if (is_int($value) || is_float($value) || (is_string($value) && preg_match('/^-?(0|[1-9]\d*)(\.\d+)?$/D', $value))) {
            return sprintf('%.12G', $value);
        }

        return $value;
    }

    /** The call throws an exception of the given class whose message contains $part. */
    protected static function assertThrows(string $class, callable $call, string $part = ''): void
    {
        try {
            $call();
        } catch (Throwable $e) {
            self::assertInstanceOf($class, $e, $e->getMessage());
            if ($part !== '') {
                self::assertStringContainsStringIgnoringCase($part, $e->getMessage());
            }

            return;
        }
        self::fail("Expected $class, but nothing was thrown.");
    }
}
