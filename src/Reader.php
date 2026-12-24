<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Files;

interface PHPExcel_Reader_IReader
{
    public function canRead($pFilename);

    public function load($pFilename);
}

/** Büyük dosyanın bir bölümünü okumak için: false dönen hücreler atlanır. */
interface PHPExcel_Reader_IReadFilter
{
    public function readCell($column, $row, $worksheetName = '');
}

class PHPExcel_Reader_DefaultReadFilter implements PHPExcel_Reader_IReadFilter
{
    public function readCell($column, $row, $worksheetName = '')
    {
        return true;
    }
}

/** Okuyucuların ortak ayarları. */
abstract class PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    /** Motordaki biçim adı */
    protected const FORMAT = '';

    /** @var bool */
    protected $readDataOnly = false;

    /** @var bool */
    protected $readEmptyCells = true;

    /** @var bool */
    protected $includeCharts = false;

    /** @var string[]|null */
    protected $loadSheetsOnly;

    /** @var PHPExcel_Reader_IReadFilter */
    protected $readFilter;

    /** @var int|null */
    private $maxExpandedSize;

    public function __construct()
    {
        $this->readFilter = new PHPExcel_Reader_DefaultReadFilter();
    }

    public function getReadDataOnly()
    {
        return $this->readDataOnly;
    }

    /** true: yalnızca değerler ve formüller; stil, resim, not okunmaz. */
    public function setReadDataOnly($pValue = false)
    {
        $this->readDataOnly = (bool) $pValue;

        return $this;
    }

    public function getReadEmptyCells()
    {
        return $this->readEmptyCells;
    }

    /** false: yalnızca biçimi olan boş hücreler atlanır. */
    public function setReadEmptyCells($pValue = true)
    {
        $this->readEmptyCells = (bool) $pValue;

        return $this;
    }

    public function getIncludeCharts()
    {
        return $this->includeCharts;
    }

    /** Grafikler her durumda okunur ve kaybolmadan geri yazılır; bu ayar yalnızca saklanır. */
    public function setIncludeCharts($pValue = false)
    {
        $this->includeCharts = (bool) $pValue;

        return $this;
    }

    public function getLoadSheetsOnly()
    {
        return $this->loadSheetsOnly;
    }

    /** @param string|string[]|null $value okunacak sayfa adları */
    public function setLoadSheetsOnly($value = null)
    {
        if ($value === null) {
            return $this->setLoadAllSheets();
        }
        $this->loadSheetsOnly = is_array($value) ? $value : [$value];

        return $this;
    }

    public function setLoadAllSheets()
    {
        $this->loadSheetsOnly = null;

        return $this;
    }

    public function getReadFilter()
    {
        return $this->readFilter;
    }

    public function setReadFilter(PHPExcel_Reader_IReadFilter $pValue)
    {
        $this->readFilter = $pValue;

        return $this;
    }

    /**
     * Dosyanın bellekte açılabileceği en büyük boy (bayt). Küçücük ama açılınca gigabaytlar tutan
     * dosyalara karşıdır; aşılırsa PHPExcel_Reader_Exception fırlatılır. Varsayılan 2 GB'dir, ayrıca
     * memory_limit her zaman geçerlidir.
     */
    public function setMaxExpandedSize(?int $bytes): self
    {
        $this->maxExpandedSize = $bytes;

        return $this;
    }

    /** Motorun okuma seçenekleri. */
    protected function options(): array
    {
        $options = ['dataOnly' => $this->readDataOnly, 'emptyCells' => $this->readEmptyCells];
        if ($this->loadSheetsOnly !== null) {
            $options['sheets'] = $this->loadSheetsOnly;
        }
        if ($this->maxExpandedSize !== null) {
            $options['maxExpandedSize'] = $this->maxExpandedSize;
        }
        if ($this->readFilter && get_class($this->readFilter) !== PHPExcel_Reader_DefaultReadFilter::class) {
            $filter = $this->readFilter;
            $options['filter'] = static function (int $column, int $row, string $sheet) use ($filter): bool {
                return (bool) $filter->readCell(PHPExcel_Cell::stringFromColumnIndex($column - 1), $row, $sheet);
            };
        }

        return $options;
    }

    /** Uzantıya değil içeriğe bakar. */
    public function canRead($pFilename)
    {
        if (!Files::exists((string) $pFilename)) {
            throw new PHPExcel_Reader_Exception('Could not open ' . $pFilename . ' for reading! File does not exist.');
        }

        return PHPExcel_IOFactory::identifyData(Files::read((string) $pFilename)) === substr(strrchr(static::class, '_'), 1);
    }

    public function load($pFilename)
    {
        return $this->loadString(Files::read((string) $pFilename));
    }

    /** Dosya yerine içeriğinden okur (yüklenen dosya, veritabanı alanı...). */
    public function loadString(string $data): PHPExcel
    {
        $book = Book::open($data, static::FORMAT, $this->options());
        PHPExcel_Shared_Date::setExcelCalendar(
            $book->native->get('format')['date1904'] ? PHPExcel_Shared_Date::CALENDAR_MAC_1904 : PHPExcel_Shared_Date::CALENDAR_WINDOWS_1900
        );

        return PHPExcel::wrap($book);
    }

    /** @return string[] hücreler okunmadan sayfa adları */
    public function listWorksheetNames($pFilename)
    {
        $data = Files::read((string) $pFilename);

        return Book::translate(static function () use ($data) {
            return SharpExcel\Workbook::sheetNames($data, static::FORMAT);
        });
    }

    /** @return array[] [['worksheetName', 'lastColumnLetter', 'lastColumnIndex', 'totalRows', 'totalColumns'], ...] */
    public function listWorksheetInfo($pFilename)
    {
        $reader = clone $this;
        $reader->readDataOnly = true;
        $info = [];
        foreach ($reader->load($pFilename)->getAllSheets() as $sheet) {
            [, , $columns, $rows] = $sheet->native()->getDimension();
            if ($columns === 1 && $rows === 1 && !$sheet->cellExists('A1')) {
                $rows = 0;  // boş sayfa
            }
            $info[] = [
                'worksheetName' => $sheet->getTitle(),
                'lastColumnLetter' => PHPExcel_Cell::stringFromColumnIndex($columns - 1),
                'lastColumnIndex' => $columns - 1,
                'totalRows' => $rows,
                'totalColumns' => $columns,
            ];
        }

        return $info;
    }

    /** XML'de belge türü tanımı (DOCTYPE) varsa istisna fırlatır; dış varlık saldırıları buradan gelir. */
    public function securityScan($xml)
    {
        if (preg_match('/<\0?!\0?D\0?O\0?C\0?T\0?Y\0?P\0?E/i', $xml)) {
            throw new PHPExcel_Reader_Exception('Detected use of a document type definition in XML, spreadsheet file load() aborted to prevent XXE/XEE attacks');
        }

        return $xml;
    }

    public function securityScanFile($filestream)
    {
        return $this->securityScan(Files::read((string) $filestream));
    }

    /** Okunan sayfayı, verilen kitabın $sheetIndex sırasındaki sayfasına yazar. */
    protected function copyValues(PHPExcel_Worksheet $from, PHPExcel $into, int $sheetIndex, int $rowOffset = 0): PHPExcel
    {
        while ($into->getSheetCount() <= $sheetIndex) {
            $into->createSheet();
        }
        $target = $into->setActiveSheetIndex($sheetIndex);
        foreach ($from->native()->getCells() as $coordinate) {
            [$column, $row] = PHPExcel_Cell::coordinateFromString($coordinate);
            $target->native()->setValue($column . ($row + $rowOffset), $from->native()->getValue($coordinate), $from->native()->getType($coordinate));
        }

        return $into;
    }
}

/** .xlsx ve .xlsm */
class PHPExcel_Reader_Excel2007 extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Xlsx';
}

/** .xls (Excel 97-2003; Excel 5/95 dosyaları değerleriyle açılır) */
class PHPExcel_Reader_Excel5 extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Xls';
}

/** .ods */
class PHPExcel_Reader_OOCalc extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Ods';

    /** Sayfaların yalnızca değerlerini, var olan kitabın aynı sıradaki sayfalarına yazar. */
    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        foreach ($this->load($pFilename)->getAllSheets() as $index => $sheet) {
            $this->copyValues($sheet, $objPHPExcel, $index);
        }

        return $objPHPExcel;
    }
}

/**
 * .csv
 *
 * PHPExcel'den farkı: "=" ile başlayan alanlar formül olmaz, metin kalır (CSV çoğunlukla dışarıdan
 * gelir) ve kodlama belirtilmezse UTF-8 olmayan dosyalar Türkçe Windows (1254) sayılır.
 */
class PHPExcel_Reader_CSV extends PHPExcel_Reader_Abstract implements PHPExcel_Reader_IReader
{
    protected const FORMAT = 'Csv';

    /** @var string|null */
    private $inputEncoding;

    /** @var string|null */
    private $delimiter = ',';

    /** @var string */
    private $enclosure = '"';

    /** @var int */
    private $sheetIndex = 0;

    /** @var bool */
    private $contiguous = false;

    /** @var int */
    private $contiguousRow = -1;

    public function setInputEncoding($pValue = 'UTF-8')
    {
        $this->inputEncoding = $pValue;

        return $this;
    }

    public function getInputEncoding()
    {
        return $this->inputEncoding ?? 'UTF-8';
    }

    public function getDelimiter()
    {
        return $this->delimiter;
    }

    /** null: içerikten bulunur (virgül, noktalı virgül, sekme ya da dikey çizgi). */
    public function setDelimiter($pValue = ',')
    {
        $this->delimiter = $pValue;

        return $this;
    }

    public function getEnclosure()
    {
        return $this->enclosure;
    }

    public function setEnclosure($pValue = '"')
    {
        $this->enclosure = $pValue == '' ? '"' : $pValue;

        return $this;
    }

    public function getSheetIndex()
    {
        return $this->sheetIndex;
    }

    public function setSheetIndex($pValue = 0)
    {
        $this->sheetIndex = (int) $pValue;

        return $this;
    }

    /** true: art arda yüklenen dosyalar birbirinin altına eklenir. */
    public function setContiguous($contiguous = false)
    {
        $this->contiguous = (bool) $contiguous;
        if (!$contiguous) {
            $this->contiguousRow = -1;
        }

        return $this;
    }

    public function getContiguous()
    {
        return $this->contiguous;
    }

    public function canRead($pFilename)
    {
        return Files::exists((string) $pFilename);
    }

    public function loadString(string $data): PHPExcel
    {
        if ($this->inputEncoding !== null && !preg_match('/^UTF-?8$/i', $this->inputEncoding)) {
            $data = PHPExcel_Shared_String::ConvertEncoding($data, 'UTF-8', $this->inputEncoding);
        }
        // Ayracı dosyanın kendisi bildiriyorsa ("sep=;") motor onu kullanır.
        $declared = preg_match('/^(?:\xEF\xBB\xBF)?sep=[^\r\n]\r?\n/i', $data) === 1;
        $options = ['delimiter' => $declared ? '' : (string) $this->delimiter, 'enclosure' => $this->enclosure, 'convert' => 'data'] + $this->options();
        $book = Book::open($data, self::FORMAT, $options);
        $book->native->getSheet(0)->setTitle('Worksheet');
        $excel = PHPExcel::wrap($book);
        if (PHPExcel_Cell::engineType() !== '') {
            // Özel değer bağlayıcı: her alan ona sorulur.
            $sheet = $excel->getActiveSheet();
            foreach ($sheet->native()->getCells() as $coordinate) {
                $cell = $sheet->getCell($coordinate);
                if ($cell->getDataType() === PHPExcel_Cell_DataType::TYPE_STRING) {
                    $cell->setValue($cell->getValue());
                }
            }
        }

        return $excel;
    }

    public function listWorksheetNames($pFilename)
    {
        Files::read((string) $pFilename);

        return ['Worksheet'];
    }

    public function loadIntoExisting($pFilename, PHPExcel $objPHPExcel)
    {
        $sheet = $this->load($pFilename)->getActiveSheet();
        $offset = 0;
        if ($this->contiguous) {
            while ($objPHPExcel->getSheetCount() <= $this->sheetIndex) {
                $objPHPExcel->createSheet();
            }
            $offset = ($this->contiguousRow === -1 ? $objPHPExcel->getSheet($this->sheetIndex)->getHighestRow() : $this->contiguousRow) - 1;
            $this->contiguousRow = $offset + $sheet->getHighestRow() + 1;
        }

        return $this->copyValues($sheet, $objPHPExcel, $this->sheetIndex, $offset);
    }
}

/** Yeni sürümü olmayan eski biçimler: sınıf adları durur, dosya açılmaz. */
abstract class PHPExcel_Reader_Unsupported extends PHPExcel_Reader_Abstract
{
    public function canRead($pFilename)
    {
        return false;
    }

    public function loadString(string $data): PHPExcel
    {
        throw new PHPExcel_Reader_Exception(substr(strrchr(static::class, '_'), 1) . ' files are not supported; save the file as .xlsx or .ods first.');
    }

    public function listWorksheetNames($pFilename)
    {
        return $this->loadString('');
    }
}

/** @internal desteklenmiyor */
class PHPExcel_Reader_SYLK extends PHPExcel_Reader_Unsupported implements PHPExcel_Reader_IReader
{
}

/** @internal desteklenmiyor */
class PHPExcel_Reader_Gnumeric extends PHPExcel_Reader_Unsupported implements PHPExcel_Reader_IReader
{
}
