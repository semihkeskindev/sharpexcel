<?php

namespace SharpExcel\Tests;

/** The package without Composer, and without the extension. */
final class AutoloadTest extends TestCase
{
    private const PACKAGE = __DIR__ . '/..';

    public function testWithoutComposer(): void
    {
        $code = 'require ' . var_export(self::PACKAGE . '/src/autoload.php', true) . ';
            $excel = new PHPExcel();
            $excel->getActiveSheet()->setCellValue("A1", "=1+1")->getStyle("A1")->getFont()->setBold(true);
            echo $excel->getActiveSheet()->getCell("A1")->getCalculatedValue(), " ", count(PHPExcel_IOFactory::getSearchLocations()), " ";
            var_dump(class_exists("PHPExcel_Missing"), class_exists("SharpExcel\\\\Compat\\\\Missing"), class_exists("Other\\\\PHPExcel"), class_exists("PHPExcelFoo"));';
        self::assertSame([0, "2 2 bool(false)\nbool(false)\nbool(false)\nbool(false)\n"], self::execute([PHP_BINARY, '-n', '-d', 'extension=' . self::extension(), '-r', $code]));
    }

    /** Composer asks for dom and mbstring, but the package can also be used without Composer. */
    public function testWithoutOptionalExtensions(): void
    {
        $code = 'require ' . var_export(self::PACKAGE . '/src/autoload.php', true) . ';
            echo PHPExcel_Shared_String::Substring("äöü", 1, 2), PHPExcel_Shared_String::CountCharacters("äöü"), PHP_EOL;
            try { echo PHPExcel_Shared_String::ConvertEncoding("\xE4", "UTF-8", "ISO-8859-1"), PHP_EOL; } catch (PHPExcel_Exception $e) { echo $e->getMessage(), PHP_EOL; }
            foreach (["HTML" => "<p>x</p>", "Excel2003XML" => "<Workbook xmlns=\"urn:schemas-microsoft-com:office:spreadsheet\"/>"] as $type => $data) {
                try { PHPExcel_IOFactory::createReader($type)->loadString($data); echo "read", PHP_EOL; } catch (PHPExcel_Reader_Exception $e) { echo $e->getMessage(), PHP_EOL; }
            }
            var_dump(extension_loaded("iconv") || extension_loaded("mbstring"), extension_loaded("dom"));';
        [$status, $output] = self::execute([PHP_BINARY, '-n', '-d', 'extension=' . self::extension(), '-r', $code]);
        [$text, $converted, $html, $xml, $encodings, $dom] = explode("\n", $output);
        self::assertSame([0, 'öü3'], [$status, $text], $output);
        self::assertSame($encodings === 'bool(true)' ? 'ä' : 'Converting text to another encoding needs the PHP mbstring extension.', $converted);
        self::assertSame($dom === 'bool(true)' ? ['read', 'read'] : ['Reading HTML files needs the PHP dom extension.', 'Reading Excel 2003 XML files needs the PHP dom extension.'], [$html, $xml]);
    }

    public function testMessageIfTheExtensionIsMissing(): void
    {
        foreach (['src/autoload.php', 'vendor/autoload.php'] as $file) {
            $code = 'require ' . var_export(self::PACKAGE . "/$file", true) . ';
                try { new PHPExcel(); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(); }';
            [$status, $output] = self::execute([PHP_BINARY, '-n', '-r', $code]);
            self::assertSame(0, $status, $output);
            self::assertStringContainsString('RuntimeException: The "sharpexcel" PHP extension is not loaded for PHP ' . PHP_VERSION . ' (cli). Build it with "vendor/bin/sharpexcel-install"', $output, $file);
        }
    }

    public function testEveryClassCanBeLoaded(): void
    {
        $count = 0;
        $files = new \RecursiveIteratorIterator(new \RecursiveDirectoryIterator(self::PACKAGE . '/src/PHPExcel', \FilesystemIterator::SKIP_DOTS));
        foreach ($files as $file) {
            $class = 'PHPExcel_' . strtr(substr($file->getPathname(), strlen(self::PACKAGE . '/src/PHPExcel/'), -4), '/\\', '__');
            self::assertTrue(class_exists($class) || interface_exists($class), $class);
            ++$count;
        }
        self::assertGreaterThan(90, $count);
    }
}
