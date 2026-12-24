<?php

// Feeds random documents to the readers that are written in PHP (HTML and Excel 2003 XML; "make fuzz" does the same
// with the engine) and calls the public methods of all classes with random values. Nothing but a PHPExcel_Exception may
// come out: no crash, no endless loop, no warning. "make fuzz-package" runs it.
//
//   php -d extension=... tests/fuzz.php [seconds for each part] [seed]

require __DIR__ . '/../src/autoload.php';

error_reporting(E_ALL);
set_error_handler(static function (int $level, string $message, string $file, int $line): bool {
    if (error_reporting() & $level) {
        throw new ErrorException($message, 0, $level, $file, $line);
    }

    return true;
});

$fuzzer = new class () {
    private const TIME_LIMIT = 20;  // seconds for one document or method

    /** These are the fault of the caller: PHPExcel has no parameter types, so PHP complains when the value is used. */
    private const WRONG_TYPE = '/must (?:be (?:of|an?|between|callable|iterable)|implement)\b|expects parameter|Unsupported operand|non-numeric|not well formed|non well formed|Implicit conversion|could not be converted|Array to string|on (?:string|int|float|bool|true|false|null)$|offset|foreach\(\)|scalar value as an array|undefined function|not callable|not representable as an int|NAN value was coerced|encoding/i';

    private const NUMBERS = ['0', '1', '2', '3', '7', '-1', '0.5', '1e5', '1e999', 'nan', '', ' 7', 'x', '16384', '16385', '1048576', '1048577', '2147483647', '4294967296', '9223372036854775807', '-9223372036854775808', '99999999999999999999'];

    private const TEXTS = ['', ' ', "\n", 'text', 'größe', "\xE4", "\xFF\xFE", "\0", '😀', '&nbsp;', '&amp;', '&#0;', '&#x110000;', '<', '>', '"', "'", '&', ']]>', '<!--', '-->', '<![CDATA[', '=1+1', '12', '1.5', '10%', 'TRUE', '#N/A', '#nothing', '2026-12-24', '2026-12-24T00:00:00.000', '0000-00-00T00:00:00', '99999-01-01T00:00:00', '+1000000 years', 'red', '#FF0000', '#f00', 'center', 'utf-16', 'javascript:alert(1)', 'https://example.com/', 'file:///etc/passwd', 'color:#f00;background:red;width:5e9px;text-align:center'];

    private const FORMULAS = ['=RC', '=R[-1]C', '=R1C1+R2C2', '=SUM(R[-3]C:R[-1]C)', '=R[-1]C[-99]', '=R1C16385', '=R1048577C1', '=R[9223372036854775807]C[9223372036854775807]', '="R1C1"&RC[1]', '=RC(1)', '=R[1', '=1+', '=', 'of:=1', "='a b'!RC", '={1,2}'];

    private const VALUES = [null, true, false, 0, 1, -1, 2, 3, 7, 16384, 16385, 1048576, 1048577, PHP_INT_MAX, PHP_INT_MIN, 0.5, 46380.25, 1e300, INF, NAN, '', ' ', '0', '1', '1.5', '12abc', 'a', 'A', 'C', 'XFD', 'XFE', 'AAAA', 'A1', 'a1', 'A0', 'A01', 'B2', '$A$1', 'XFD1048576', 'XFE1', 'A1048577', 'A99999999', 'B2:C3', 'C3:B2', 'A1:A3,C2', 'A:C', '1:3', '9223372036854775807', '9223372036854775807:9223372036854775807', 'A1:XFD1048576', 'Data!A1', "'a''b'!B2", 'Prices', 'Data', '=1+1', '=C2', '#N/A', '2026-12-24', '14:30', '10%', '1/2', 'größe', "\xFF", "a\0b", 'yyyy-mm-dd', '0.00', '[Red]0;-0', 'FFFF0000', 'FF0000', 'red', 'solid', 'thin', 'center', 'landscape', 'n', 's', 'f', 'b', 'whole', 'list', 'UTF-8', 'http://localhost/', '/etc/passwd'];

    /** They read or write files, change settings of all later calls, or only take arrays. */
    private const SKIPPED = '/^(?:__.*|save|saveToFile|send.*|load|register|realpath|imagecreatefrombmp|set(?:Path|TempDir|ValueBinder|Locale|ExcelCalendar|ReturnDateType|CompatibilityMode|SearchLocations|MergeCells|Comments|ConditionalStyles|PlotSeries|CurrencyCode|(?:Decimal|Thousands)Separator|(?:Zip|CacheStorage|ChartRenderer|PdfRenderer|LibXmlLoader|AutoSize|TrueTypeFont).*)|addSearchLocation|allowStreamWrapper|duplicateConditionalStyle|disconnectWorksheets|temporaryFilename|sys_get_temp_dir|unregister.*|initialize|finalize)$/i';

    /** @var string what is being tried, for the message if PHP stops */
    public $current = '';

    /** @var array<string, string> problem → how it was found */
    private $problems = [];

    /** @var string[] the last calls */
    private $calls = [];

    private static function pick(array $values)
    {
        return $values[mt_rand(0, count($values) - 1)];
    }

    /** Some of the attributes: ' ss:Index="7" ss:Width="nan"' */
    private static function attributes(array $values, string $prefix = 'ss:'): string
    {
        $text = '';
        foreach ($values as $name => $value) {
            if (mt_rand(0, 3) === 0) {
                $text .= ' ' . $prefix . $name . '="' . htmlspecialchars(is_array($value) ? self::pick($value) : $value, ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8') . '"';
            }
        }

        return $text;
    }

    private static function repeat(int $most, callable $make): string
    {
        $text = '';
        for ($n = mt_rand(0, $most); $n > 0; --$n) {
            $text .= $make();
        }

        return $text;
    }

    private static function html(): string
    {
        $tags = ['table', 'tr', 'td', 'th', 'tbody', 'caption', 'col', 'p', 'div', 'b', 'i', 'span', 'font', 'a', 'h1', 'h6', 'ul', 'li', 'br', 'hr', 'img', 'style', 'script', 'title', 'head', 'body', 'html', 'meta', 'blockquote', 'svg', 'x:y'];

        return self::pick(['', '<html><body>', '<table>', '<table><tr>']) . self::repeat(60, static function () use ($tags): string {
            switch (mt_rand(0, 3)) {
                case 0:
                    return self::pick(self::TEXTS);
                case 1:
                    return '</' . self::pick($tags) . '>';
                default:
                    return '<' . self::pick($tags) . self::attributes(['colspan' => self::NUMBERS, 'rowspan' => self::NUMBERS, 'width' => self::NUMBERS, 'href' => self::TEXTS, 'style' => self::TEXTS, 'charset' => self::TEXTS, 'color' => self::TEXTS], '') . '>';
            }
        });
    }

    private static function xml(): string
    {
        $element = static function (string $name, array $attributes, string $content = ''): string {
            return '<' . $name . self::attributes($attributes) . '>' . $content . '</' . $name . '>';
        };
        $text = static function (): string {
            return htmlspecialchars(self::pick(self::TEXTS), ENT_QUOTES | ENT_SUBSTITUTE, 'UTF-8');
        };
        $style = static function () use ($element): string {
            $color = ['Color' => ['#FF0000', 'red', '#12', '', 'Automatic']];

            return $element('Style', ['ID' => ['a', 'b', 'c'], 'Parent' => ['a', 'b', 'c', 'x']], self::pick(['', $element('Font', $color + ['FontName' => self::TEXTS, 'Size' => self::NUMBERS, 'Bold' => '1', 'Underline' => ['Single', 'Nothing']])])
                . $element('Interior', $color + ['Pattern' => ['Solid', 'None']]) . $element('Alignment', ['Horizontal' => ['Left', 'Top'], 'Vertical' => ['Top', 'Left'], 'Indent' => self::NUMBERS])
                . $element('NumberFormat', ['Format' => ['Short Date', '0.00', '[Red]', '"', '???/???']]) . '<Borders>' . $element('Border', $color + ['Position' => ['Left', 'Nowhere'], 'LineStyle' => ['Dash', 'Nothing'], 'Weight' => self::NUMBERS]) . '</Borders>');
        };
        $cell = static function () use ($element, $text): string {
            $data = $element('Data', ['Type' => ['String', 'Number', 'Boolean', 'Error', 'DateTime', 'Nothing']], $text()) . self::pick(['', $element('Comment', ['Author' => self::TEXTS], $element('Data', [], $text()))]);

            return $element('Cell', ['Index' => self::NUMBERS, 'MergeAcross' => self::NUMBERS, 'MergeDown' => self::NUMBERS, 'StyleID' => ['a', 'b', 'x'], 'Formula' => self::FORMULAS, 'HRef' => self::TEXTS], $data);
        };
        $sheet = static function () use ($element, $cell): string {
            $columns = self::repeat(3, static function () use ($element): string {
                return $element('Column', ['Index' => self::NUMBERS, 'Span' => self::NUMBERS, 'Width' => self::NUMBERS, 'Hidden' => '1']);
            });

            return $element('Worksheet', ['Name' => ['One', 'One', '', 'a/b', "it's", str_repeat('n', 40)]], '<Table>' . $columns . self::repeat(4, static function () use ($element, $cell): string {
                return $element('Row', ['Index' => self::NUMBERS, 'Span' => self::NUMBERS, 'Height' => self::NUMBERS, 'StyleID' => ['a', 'x']], self::repeat(4, $cell));
            }) . '</Table>');
        };
        $namespace = 'urn:schemas-microsoft-com:office:spreadsheet';

        return "<?xml version=\"1.0\"?><Workbook xmlns=\"$namespace\" xmlns:ss=\"$namespace\"><Styles>" . self::repeat(4, $style) . '</Styles>' . self::repeat(3, $sheet) . '</Workbook>';
    }

    /** @param string|Reflector $what */
    private function attempt($what, callable $try): void
    {
        set_time_limit(self::TIME_LIMIT);
        ob_start();
        try {
            $try();
            $problem = ob_get_length() ? 'printed something' : null;
        } catch (PHPExcel_Exception $e) {
            $problem = null;
        } catch (Throwable $e) {
            $problem = $this->calls && preg_match(self::WRONG_TYPE, $e->getMessage()) ? null : get_class($e) . ': ' . $e->getMessage() . ' in ' . basename($e->getFile()) . ':' . $e->getLine();
        }
        ob_end_clean();
        if ($problem !== null) {
            $name = $what instanceof ReflectionMethod ? $what->class . '::' . $what->name : $what;
            $this->problems[$name . ' ' . preg_replace('/\d{3,}/', 'N', $problem)] = $what instanceof ReflectionMethod ? implode("\n    ", $this->calls) : $this->current;
        }
    }

    public function documents(string $type, float $end): int
    {
        for ($count = 0; microtime(true) < $end; ++$count) {
            $this->current = $data = $type === 'HTML' ? self::html() : self::xml();
            foreach ([false, true] as $dataOnly) {
                $this->attempt($type, static function () use ($type, $data, $dataOnly) {
                    $workbook = PHPExcel_IOFactory::createReader($type)->setReadDataOnly($dataOnly)->loadString($data);
                    if (mt_rand(0, 9) === 0) {
                        ob_start();
                        PHPExcel_IOFactory::createWriter($workbook, 'HTML')->save('php://output');
                        if (preg_match('/<script|href="(?:javascript|file)/i', ob_get_clean())) {
                            throw new LogicException('The HTML output contains a script or a dangerous link.');
                        }
                    }
                });
            }
        }

        return $count;
    }

    private static function workbook(): PHPExcel
    {
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet()->setTitle('Data')->fromArray([['Name', 'Price', 'Sum'], ['Tea', 2.5, '=B2*2'], ['Milk', 3, '=SUM(B2:B3)']])->mergeCells('E1:F2')->setAutoFilter('A1:C3');
        $sheet->getStyle('A1:C1')->applyFromArray(['font' => ['bold' => true], 'fill' => ['type' => 'solid', 'startcolor' => ['rgb' => 'FFFF00']]]);
        $sheet->getComment('B2')->getText()->createTextRun('note');
        $sheet->getCell('A2')->getHyperlink()->setUrl('https://example.com/');
        $sheet->getCell('B3')->getDataValidation()->setType('whole')->setFormula1('1');
        $sheet->getCell('D1')->setValue((new PHPExcel_RichText())->addText(new PHPExcel_RichText_TextElement('a')));
        $sheet->getStyle('B2')->setConditionalStyles([(new PHPExcel_Style_Conditional())->setConditionType('cellIs')->setOperatorType('greaterThan')->addCondition('2')]);
        $workbook->addNamedRange(new PHPExcel_NamedRange('Prices', $sheet, '$B$2:$B$3'));
        $workbook->createSheet()->setTitle("a'b")->setCellValue('A1', '=Data!B2');
        $series = new PHPExcel_Chart_DataSeries('barChart', 'clustered', [0], [], [], [new PHPExcel_Chart_DataSeriesValues('Number', 'Data!$B$2:$B$3', null, 2)]);
        $chart = new PHPExcel_Chart('c', new PHPExcel_Chart_Title('t'), new PHPExcel_Chart_Legend(), new PHPExcel_Chart_PlotArea(null, [$series]));
        $sheet->addChart($chart->setTopLeftPosition('H1')->setBottomRightPosition('K9'));

        return $workbook;
    }

    /** @return object[] the workbook and what belongs to it */
    private static function objects(): array
    {
        $workbook = self::workbook();
        $sheet = $workbook->getActiveSheet();
        $objects = [$workbook, $sheet, $workbook->getSheet(1), $workbook->getProperties(), $workbook->getSecurity(), $workbook->getNamedRange('Prices'), $sheet->getChartByIndex(0), $sheet->getCell('D1')->getValue()];
        foreach (['getCell' => 'B2', 'getStyle' => 'A1:C1', 'getComment' => 'B2', 'getColumnDimension' => 'B', 'getRowDimension' => 2, 'getHyperlink' => 'A2', 'getDataValidation' => 'B3'] as $method => $argument) {
            $objects[] = $sheet->$method($argument);
        }
        foreach (['getPageSetup', 'getPageMargins', 'getHeaderFooter', 'getSheetView', 'getProtection', 'getAutoFilter', 'getDefaultRowDimension', 'getDefaultColumnDimension', 'getTabColor'] as $method) {
            $objects[] = $sheet->$method();
        }

        return array_merge($objects, $sheet->getConditionalStyles('B2'), $sheet->getChartByIndex(0)->getPlotArea()->getPlotGroup());
    }

    /** @return ReflectionMethod[] */
    private static function methods(string $class): array
    {
        static $methods = [];

        return $methods[$class] ?? $methods[$class] = array_values(array_filter((new ReflectionClass($class))->getMethods(ReflectionMethod::IS_PUBLIC), static function (ReflectionMethod $method): bool {
            foreach ($method->getParameters() as $parameter) {
                if ($parameter->isPassedByReference()) {
                    return false;
                }
            }

            return !preg_match(self::SKIPPED, $method->name) && !$method->isAbstract() && strpos((string) $method->getDocComment(), '@internal') === false;
        }));
    }

    /** @return ReflectionMethod[] static methods of all classes */
    private static function functions(): array
    {
        $found = [];
        $root = dirname(__DIR__) . '/src/';
        foreach (new RecursiveIteratorIterator(new RecursiveDirectoryIterator($root . 'PHPExcel', FilesystemIterator::SKIP_DOTS)) as $file) {
            $class = str_replace(['/', '\\'], '_', substr($file->getPathname(), strlen($root), -4));
            foreach (class_exists($class) ? self::methods($class) : [] as $method) {
                if ($method->isStatic() && $method->class === $class) {
                    $found[] = $method;
                }
            }
        }

        return $found;
    }

    private function call(ReflectionMethod $method, ?object $object)
    {
        $arguments = [];
        for ($n = mt_rand($method->getNumberOfRequiredParameters(), $method->getNumberOfParameters()); $n > 0; --$n) {
            $arguments[] = self::pick(self::VALUES);
        }
        $this->calls[] = $this->current = $method->class . '::' . $method->name . json_encode($arguments, JSON_INVALID_UTF8_SUBSTITUTE | JSON_PARTIAL_OUTPUT_ON_ERROR);
        $result = null;
        $this->attempt($method, static function () use ($method, $object, $arguments, &$result) {
            $result = $method->invokeArgs($method->isStatic() ? null : $object, $arguments);
        });

        return $result;
    }

    public function calls(float $end): int
    {
        $functions = self::functions();
        for ($count = 0; microtime(true) < $end; $count += 60) {
            $this->calls = [];
            for ($n = 0; $n < 20; ++$n) {
                $this->call(self::pick($functions), null);
            }
            $this->calls = [];
            $objects = self::objects();
            for ($n = 0; $n < 40; ++$n) {
                $object = self::pick($objects);
                $result = $this->call(self::pick(self::methods(get_class($object))), $object);
                if (is_object($result) && strncmp(get_class($result), 'PHPExcel', 8) === 0) {
                    $objects[] = $result;
                }
            }
            if (mt_rand(0, 3) === 0) {  // whatever has been set, the file can be written and read
                $type = self::pick(class_exists(DOMDocument::class) ? ['Excel2007', 'Excel5', 'OpenDocument', 'CSV', 'HTML'] : ['Excel2007', 'Excel5', 'OpenDocument', 'CSV']);
                $this->current = implode("\n    ", $this->calls);
                $this->attempt("Writing and reading $type", static function () use ($type, $objects) {
                    ob_start();
                    try {
                        PHPExcel_IOFactory::createWriter($objects[0], $type)->save('php://output');
                    } finally {
                        $data = ob_get_clean();
                    }
                    try {
                        PHPExcel_IOFactory::createReader($type === 'OpenDocument' ? 'OOCalc' : $type)->loadString($data);
                    } catch (PHPExcel_Exception $e) {
                        throw new LogicException('The written file cannot be read: ' . $e->getMessage());
                    }
                });
            }
        }

        return $count;
    }

    public function report(): int
    {
        foreach ($this->problems as $problem => $how) {
            echo "\n$problem\n    ", substr($how, -4000), "\n";
        }

        return $this->problems ? 1 : 0;
    }
};

$seconds = (float) ($argv[1] ?? 60);
$seed = (int) ($argv[2] ?? 1);
register_shutdown_function(static function () use ($fuzzer) {
    if ((error_get_last()['type'] ?? 0) === E_ERROR) {
        fwrite(STDERR, "PHP stopped while this was tried:\n" . $fuzzer->current . "\n");
    }
});
mt_srand($seed);
echo "Seed $seed\n";
if (class_exists(DOMDocument::class)) {
    echo $fuzzer->documents('HTML', microtime(true) + $seconds), " HTML documents\n";
    echo $fuzzer->documents('Excel2003XML', microtime(true) + $seconds), " Excel 2003 XML documents\n";
}
echo $fuzzer->calls(microtime(true) + $seconds), " calls\n";
exit($fuzzer->report());
