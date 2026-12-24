<?php

namespace SharpExcel\Compat;

use SharpExcel\Workbook;
use SharpExcel\Worksheet;

/**
 * Motordaki bir kitap. PHPExcel nesnesi de, henüz bir kitaba eklenmemiş sayfa da bunlardan birine
 * dayanır. Motorun istisnaları her yerde PHPExcel_Exception ailesinden gelir.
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

    /** @var array<int, array> stil numarası → stil; 0 numara dışındakiler hiç değişmez */
    private $styles = [];

    /** @var bool dosyadan okundu: tarih sistemi (1900/1904) dosyanınkidir */
    private $loaded;

    /** @var array motora en son verilen biçim ayarları */
    private $format = [];

    private function __construct(Workbook $native, bool $loaded = false)
    {
        $native->setExceptionClasses(self::EXCEPTIONS);
        $this->native = $native;
        $this->loaded = $loaded;
    }

    /**
     * Ondalık ayracı ve tarih sistemi PHPExcel'de süreç genelinde ayarlanır; değiştiyse motora
     * aktarır. Biçimlenmiş metin ya da hesaplama isteyen her yol buradan geçer.
     */
    public function prepared(): Workbook
    {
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

    /** Tek boş sayfalı yeni kitap. */
    public static function create(?array $defaultStyle = null): self
    {
        $book = new self(new Workbook());
        if ($defaultStyle !== null) {
            $book->native->applyDefaultStyle($defaultStyle);
        }

        return $book;
    }

    /** @param array $options SharpExcel\Workbook::fromString seçenekleri */
    public static function open(string $bytes, string $format, array $options = []): self
    {
        return new self(self::translate(static function () use ($bytes, $format, $options) {
            return Workbook::fromString($bytes, $format, $options);
        }), true);
    }

    /**
     * Kitaba bağlı olmayan işlemlerin istisnalarını çevirir.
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

    /** Numarası verilen stil, applyFromArray biçiminde. */
    public function style(int $index): array
    {
        return $this->styles[$index] ?? $this->styles[$index] = $this->native->getStyleByIndex($index);
    }

    public function applyDefaultStyle(array $style): void
    {
        $this->native->applyDefaultStyle($style);
        unset($this->styles[0]);
    }

    /** Stili kitaba ekler ve numarasını verir. */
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

    /** Sayfaları, adları ve ayarlarıyla bağımsız bir kopya. */
    public function duplicate(): self
    {
        $copy = self::create($this->native->getDefaultStyle());
        $copy->loaded = $this->loaded;
        foreach (['format', 'properties', 'security'] as $group) {
            $copy->native->set($group, $this->native->get($group));
        }
        $copy->native->getSheet(0)->setTitle("\u{2063}");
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

    /** Sayfanın, içinde yalnızca kendisi olan yeni bir kitaptaki kopyası: [kitap, sayfa]. */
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
