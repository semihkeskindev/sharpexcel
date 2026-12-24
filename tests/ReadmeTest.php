<?php

namespace SharpExcel\Tests;

use PHPExcel_IOFactory;
use PHPExcel_Reader_Excel2007;
use PHPExcel_Reader_Exception;
use PHPExcel_Writer_CSV;

/** The PHP code in README.md works as it is. */
final class ReadmeTest extends TestCase
{
    /** @return string[] */
    private static function examples(): array
    {
        preg_match_all('/^```php\n(.*?)^```$/ms', file_get_contents(dirname(__DIR__) . '/README.md'), $matches);

        return $matches[1];
    }

    /** Runs the code with the given variables and returns all variables it leaves behind. */
    private static function runExample(string $code, array $variables = []): array
    {
        return (static function (): array {
            extract(func_get_arg(1));
            eval(func_get_arg(0));

            return get_defined_vars();
        })($code, $variables);
    }

    public function testExamples(): void
    {
        self::assertCount(2, self::examples());
        [$start, $additions] = self::examples();
        $before = getcwd();
        chdir($this->directory());
        try {
            $workbook = self::runExample($start)['workbook'];
        } finally {
            chdir($before);
        }
        $sheet = PHPExcel_IOFactory::load($this->directory() . '/sales.xlsx')->getActiveSheet();
        self::assertSame([['Product', 'Quantity', 'Price', 'Amount'], ['Tea', 120, 45.5, 5460]], $sheet->toArray(null, true, false));
        self::assertTrue($sheet->getStyle('D1')->getFont()->getBold());

        $reader = new PHPExcel_Reader_Excel2007();
        $csv = new PHPExcel_Writer_CSV($workbook);
        $result = self::runExample($additions, ['workbook' => $workbook, 'reader' => $reader, 'csv' => $csv]);
        self::assertSame(5460.0, (float) $result['workbook']->getActiveSheet()->getCell('D2')->getCalculatedValue());
        self::assertSame(24.0, (float) $result['workbook']->getActiveSheet()->setCellValue('A3', '=VAT(B2)')->getCell('A3')->getCalculatedValue());
        self::assertSame(1, $result['native']->getSheetCount());
        self::assertSame('Product', $reader->loadString($result['bytes'])->getActiveSheet()->getCell('A1')->getValue());
        self::assertThrows(PHPExcel_Reader_Exception::class, static function () use ($reader, $result) {
            $reader->setMaxExpandedSize(100)->loadString($result['bytes']);
        });
    }
}
