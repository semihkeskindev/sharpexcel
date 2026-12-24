<?php

namespace SharpExcel\Tests;

/**
 * bin/sharpexcel-install with stand-ins for phpize, autoconf and make, so that nothing is really compiled or installed;
 * "make" delivers the extension that is being tested. The workflow "Installation" does it for real.
 */
final class InstallerTest extends TestCase
{
    private const INSTALLER = __DIR__ . '/../bin/sharpexcel-install';

    /** Creates the stand-ins: tools/, ini/ and ext/ in the directory of the test. */
    private function tools(string $make = '', string $ini = ''): string
    {
        $directory = $this->directory();
        foreach (['tools', 'ini', 'ext'] as $name) {
            mkdir("$directory/$name");
        }
        $ini = $ini === '' ? "$directory/ini" : trim($ini);
        $scripts = [
            'php-config' => "case \"$1\" in\n--version) echo " . PHP_VERSION . ";;\n--php-binary) echo '" . PHP_BINARY . "';;\n--extension-dir) echo '$directory/ext';;\n--ini-dir) echo '$ini';;\nesac",
            'phpize' => "printf '#!/bin/sh\\necho configure \"\$@\" >> \"$directory/calls\"\\n' > configure && chmod +x configure",
            'autoconf' => 'exit 0',
            'make' => "echo make \"\$@\" >> \"$directory/calls\"\n[ \"$1\" = clean ] && exit 0\n" . ($make !== '' ? $make : 'mkdir -p modules && cp ' . escapeshellarg(self::extension()) . ' modules/sharpexcel.so'),
            'nproc' => 'echo 3',
        ];
        foreach ($scripts as $name => $script) {
            file_put_contents("$directory/tools/$name", "#!/bin/sh\n$script\n");
            chmod("$directory/tools/$name", 0755);
        }

        return $directory;
    }

    /** @return array{int, string} */
    private function install(array $options, array $php = []): array
    {
        $path = $this->directory() . '/tools' . PATH_SEPARATOR . '/usr/bin' . PATH_SEPARATOR . '/bin';

        return self::execute(array_merge([PHP_BINARY, '-n'], $php, [self::INSTALLER], $options), ['PATH' => $path, 'TMPDIR' => $this->directory()]);
    }

    public function testHelp(): void
    {
        foreach (['--help', '-h'] as $option) {
            [$code, $output] = $this->install([$option]);
            self::assertSame(0, $code);
            self::assertStringStartsWith('Usage: sharpexcel-install [options]', $output);
        }
    }

    public function testUnknownOptions(): void
    {
        foreach (['--unknown', '--enable=1', '--target', '--target=', 'now', '-x'] as $option) {
            self::assertSame([1, "Error: Unknown option: $option (see --help)\n"], $this->install([$option]));
        }
    }

    public function testProcOpenIsNeeded(): void
    {
        [$code, $output] = $this->install([], ['-d', 'disable_functions=proc_open']);
        self::assertSame(1, $code);
        self::assertStringStartsWith('Error: proc_open is disabled in this PHP;', $output);
    }

    public function testBuildAndInstall(): void
    {
        $directory = $this->tools();
        file_put_contents("$directory/ext/sharpexcel.so", 'old');
        [$code, $output] = $this->install(["--php-config=$directory/tools/php-config"]);
        self::assertSame(0, $code, $output);
        self::assertStringContainsString('Building for PHP ' . PHP_VERSION, $output);
        self::assertStringContainsString("Installed: $directory/ext/sharpexcel.so (sharpexcel " . phpversion('sharpexcel') . ')', $output);
        self::assertStringContainsString("add this to your php.ini (or run with --enable):\n  extension=sharpexcel\n", $output);
        self::assertGreaterThan(100000, filesize("$directory/ext/sharpexcel.so"));
        self::assertSame(0644, fileperms("$directory/ext/sharpexcel.so") & 0777);
        self::assertSame("configure --with-php-config=$directory/tools/php-config --enable-sharpexcel\nmake clean\nmake -j3\n", file_get_contents("$directory/calls"));
        self::assertSame([], glob("$directory/sharpexcel-*"), 'the temporary files are deleted');
        self::assertSame([], glob("$directory/ini/*"));
    }

    public function testEnableInAnotherDirectory(): void
    {
        $directory = $this->tools();
        [$code, $output] = $this->install(["--php-config=$directory/tools/php-config", "--target=$directory/new/deep/", '--enable', '--jobs=7']);
        self::assertSame(0, $code, $output);
        $file = realpath("$directory/new/deep") . '/sharpexcel.so';
        self::assertFileExists($file);
        self::assertSame("extension=$file\n", file_get_contents("$directory/ini/sharpexcel.ini"));
        self::assertStringContainsString("Enabled: $directory/ini/sharpexcel.ini", $output);
        self::assertStringContainsString("make -j7\n", file_get_contents("$directory/calls"));
    }

    public function testBuildOnly(): void
    {
        $directory = $this->tools();
        [$code, $output] = $this->install(["--php-config=$directory/tools/php-config", '--build-only', '--jobs=0']);
        self::assertSame(0, $code, $output);
        self::assertSame(1, preg_match('/^Built and tried \(sharpexcel [\d.]+\): (.+)$/m', $output, $m));
        self::assertFileExists($m[1]);
        self::assertSame([], glob("$directory/ext/*"));
        self::assertStringContainsString("make -j1\n", file_get_contents("$directory/calls"));
    }

    public function testAlreadyLoaded(): void
    {
        $directory = $this->tools();
        $php = ['-d', 'extension=' . self::extension()];
        [$code, $output] = $this->install([], $php);
        self::assertSame([0, 'The extension is already loaded (sharpexcel ' . phpversion('sharpexcel') . "). Use --force to build it again.\n"], [$code, $output]);
        [$code, $output] = $this->install(['--force', "--php-config=$directory/tools/php-config"], $php);
        self::assertSame(0, $code, $output);
        self::assertStringContainsString('Installed: ', $output);
    }

    public function testFindsThePhpConfigNextToPhp(): void
    {
        $directory = $this->tools();
        copy(PHP_BINARY, "$directory/tools/php");
        chmod("$directory/tools/php", 0755);
        if (self::execute(["$directory/tools/php", '-n', '-v'])[0] !== 0) {
            self::markTestSkipped('This PHP does not run from another directory.');  // it looks for libraries next to itself
        }
        [$code, $output] = self::execute(["$directory/tools/php", '-n', self::INSTALLER], ['PATH' => "$directory/tools" . PATH_SEPARATOR . '/usr/bin' . PATH_SEPARATOR . '/bin', 'TMPDIR' => $directory]);
        self::assertSame(0, $code, $output);
        self::assertFileExists("$directory/ext/sharpexcel.so");
    }

    public function testMissingTools(): void
    {
        self::assertSame([1, "Error: Could not run php-config: /nowhere/php-config\n"], $this->install(['--php-config=/nowhere/php-config']));
        $directory = $this->tools();
        foreach (['make' => 'make was not found.', 'autoconf' => 'autoconf was not found.', 'phpize' => 'phpize (PHP development package) was not found.'] as $tool => $message) {
            unlink("$directory/tools/$tool");
            [$code, $output] = self::execute([PHP_BINARY, '-n', self::INSTALLER, "--php-config=$directory/tools/php-config"], ['PATH' => "$directory/tools", 'TMPDIR' => $directory]);
            self::assertSame(1, $code);
            self::assertStringStartsWith("Error: $message\n\nUsage:", $output);
        }
    }

    public function testFailedBuild(): void
    {
        $directory = $this->tools("echo compiling\necho 'x.cpp:1: error: no member named y'\nexit 2");
        [$code, $output] = $this->install(["--php-config=$directory/tools/php-config"]);
        self::assertSame(1, $code);
        self::assertStringContainsString("Error: make failed.\nx.cpp:1: error: no member named y\n", $output);
        self::assertStringNotContainsString("compiling\n", $output, 'only the errors are shown');
        self::assertSame(1, preg_match('/Full output: (\S+)$/m', $output, $m));
        self::assertStringContainsString("compiling\n", file_get_contents($m[1]));
    }

    public function testExtensionThatDoesNotWork(): void
    {
        $directory = $this->tools('mkdir -p modules && echo broken > modules/sharpexcel.so');
        [$code, $output] = $this->install(["--php-config=$directory/tools/php-config"]);
        self::assertSame(1, $code);
        self::assertStringContainsString('Error: The extension was built but could not be loaded: ', $output);
        self::assertSame([], glob("$directory/ext/*"));
    }

    public function testPlacesThatCannotBeWritten(): void
    {
        $directory = $this->tools('', ' ');
        $config = "--php-config=$directory/tools/php-config";
        file_put_contents("$directory/file", '');
        [$code, $output] = $this->install([$config, "--target=$directory/file/sub"]);
        self::assertSame(1, $code);
        self::assertStringContainsString("Error: Could not create the directory: $directory/file/sub\nThe extension was built: ", $output);
        [$code, $output] = $this->install([$config, '--enable']);
        self::assertSame(1, $code);
        self::assertStringContainsString("This PHP does not scan a directory for ini files. Add this line to your php.ini:\n  extension=sharpexcel\n", $output);

        file_put_contents("$directory/tools/php-config", str_replace("--ini-dir) echo ''", "--ini-dir) echo '$directory/file/ini'", file_get_contents("$directory/tools/php-config")));
        [$code, $output] = $this->install([$config, '--enable']);
        self::assertSame(1, $code);
        self::assertStringContainsString("Could not write $directory/file/ini/sharpexcel.ini (no permission).", $output);
        mkdir("$directory/ext2/sharpexcel.so", 0700, true);
        [$code, $output] = $this->install([$config, "--target=$directory/ext2"]);
        self::assertSame(1, $code);
        self::assertStringContainsString("Error: Could not write to $directory/ext2 (no permission). The extension is ready; install it with:\n  sudo install -m 644 ", $output);
        self::assertSame(['.', '..', 'sharpexcel.so'], scandir("$directory/ext2"), 'no temporary file is left behind');
    }
}
