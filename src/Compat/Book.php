<?php

namespace SharpExcel\Compat;

use SharpExcel\Workbook;
use SharpExcel\Worksheet;

/**
 * A workbook in the engine. Both the PHPExcel object and a sheet that has not been added to a workbook yet are
 * backed by one of these. Exceptions of the engine always come from the PHPExcel_Exception family.
 *
 * @internal
 */
final class Book
{
    private const EXCEPTIONS = [
        'general' => \PHPExcel_Exception::class,
        'reader' => \PHPExcel_Reader_Exception::class,
        'writer' => \PHPExcel_Writer_Exception::class,
        'calculation' => \PHPExcel_Calculation_Exception::class,
        'memory' => \PHPExcel_Exception::class,
    ];

    /** @var Workbook */
    public $native;

    /** @var array<int, array> style number → style; none except number 0 ever changes */
    private $styles = [];

    /** @var bool read from a file: the date system (1900/1904) is the one of the file */
    private $loaded;

    /** @var array format settings last given to the engine */
    private $format = [];

    /** @var array<int, \WeakReference> sheets with rich text objects that may still change */
    private $watched = [];

    private function __construct(Workbook $native, bool $loaded = false)
    {
        $native->setExceptionClasses(self::EXCEPTIONS);
        $this->native = $native;
        $this->loaded = $loaded;
    }

    public function watch(\PHPExcel_Worksheet $worksheet): void
    {
        $this->watched[spl_object_id($worksheet)] = \WeakReference::create($worksheet);
    }

    /**
     * PHPExcel sets the decimal separator and the date system for the whole process; passes them to the engine
     * if they have changed, and also rich text that was changed after it was written to a cell. Every path that
     * needs formatted text or a calculation goes through here.
     */
    public function prepared(): Workbook
    {
        foreach ($this->watched as $id => $reference) {
            $worksheet = $reference->get();
            if (!$worksheet || $worksheet->book() !== $this || !$worksheet->writeRichTexts()) {
                unset($this->watched[$id]);
            }
        }
        $format = [
            'decimalSeparator' => \PHPExcel_Shared_String::getDecimalSeparator(),
            'thousandsSeparator' => \PHPExcel_Shared_String::getThousandsSeparator(),
            'phpStyle' => true,
        ];
        if (!$this->loaded) {
            $format['date1904'] = \PHPExcel_Shared_Date::getExcelCalendar() === \PHPExcel_Shared_Date::CALENDAR_MAC_1904;
        }
        if ($format !== $this->format) {
            $this->native->set('format', $format);
            $this->format = $format;
        }

        return $this->native;
    }

    /** A new workbook with one empty sheet. */
    public static function create(?array $defaultStyle = null): self
    {
        $book = new self(new Workbook());
        if ($defaultStyle !== null) {
            $book->native->applyDefaultStyle($defaultStyle);
        }

        return $book;
    }

    /** @param array $options options of SharpExcel\Workbook::fromString */
    public static function open(string $bytes, string $format, array $options = []): self
    {
        return new self(self::translate(static function () use ($bytes, $format, $options) {
            return Workbook::fromString($bytes, $format, $options);
        }), true);
    }

    /**
     * Converts the exceptions of operations that do not belong to a workbook.
     *
     * @return mixed
     */
    public static function translate(callable $action)
    {
        try {
            return $action();
        } catch (\PHPExcel_Exception $e) {
            throw $e;
        } catch (\SharpExcel\ReaderException $e) {
            throw new \PHPExcel_Reader_Exception($e->getMessage(), 0, $e);
        } catch (\SharpExcel\WriterException $e) {
            throw new \PHPExcel_Writer_Exception($e->getMessage(), 0, $e);
        } catch (\SharpExcel\CalculationException $e) {
            throw new \PHPExcel_Calculation_Exception($e->getMessage(), 0, $e);
        } catch (\SharpExcel\Exception $e) {
            throw new \PHPExcel_Exception($e->getMessage(), 0, $e);
        }
    }

    /** The style with the given number, in applyFromArray format. */
    public function style(int $index): array
    {
        return $this->styles[$index] ?? $this->styles[$index] = $this->native->getStyleByIndex($index);
    }

    public function applyDefaultStyle(array $style): void
    {
        $this->native->applyDefaultStyle($style);
        unset($this->styles[0]);
    }

    /** Adds the style to the workbook and returns its number. */
    public function addStyle(array $style): int
    {
        $sheet = $this->native->createSheet();
        try {
            $sheet->setStyle('A1', $style);

            return $sheet->getStyleIndex('A1');
        } finally {
            $this->native->removeSheet($sheet->getIndex());
        }
    }

    /** An independent copy with its sheets, names and settings. */
    public function duplicate(): self
    {
        $copy = self::create($this->native->getDefaultStyle());
        $copy->loaded = $this->loaded;
        foreach (['format', 'properties', 'security'] as $group) {
            $copy->native->set($group, $this->native->get($group));
        }
        $copy->native->getSheet(0)->setTitle("\u{2063}\u{2063}");  // no sheet has this name, not even in a workbook without sheets
        for ($i = 0, $count = $this->native->getSheetCount(); $i < $count; ++$i) {
            $source = $this->native->getSheet($i);
            $copy->native->copySheet($source, $source->getTitle());
        }
        $copy->native->removeSheet(0);
        foreach ($this->native->getNames() as $name) {
            $scope = $name['scope'] === null ? null : $copy->native->getSheet($name['scope']);
            $copy->native->setName($name['name'], $name['formula'], $scope, $name['hidden'], $name['comment']);
        }
        $copy->native->setActiveSheetIndex($this->native->getActiveSheetIndex());

        return $copy;
    }

    /** A copy of the sheet in a new workbook that contains nothing else: [workbook, sheet]. */
    public function extract(Worksheet $sheet): array
    {
        $book = self::create($this->native->getDefaultStyle());
        $book->loaded = $this->loaded;
        $book->native->set('format', $this->native->get('format'));
        $book->native->getSheet(0)->setTitle("\u{2063}");
        $copy = $book->native->copySheet($sheet, $sheet->getTitle());
        $book->native->removeSheet(0);

        return [$book, $copy];
    }
}
