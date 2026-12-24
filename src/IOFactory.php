<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Files;

/** Selects the reader and writer for a file type. */
class PHPExcel_IOFactory
{
    /** Type reported by the engine → PHPExcel reader */
    private const READERS = ['Xlsx' => 'Excel2007', 'Xls' => 'Excel5', 'Ods' => 'OOCalc', 'Csv' => 'CSV', 'Html' => 'HTML'];

    /** @var array[] for adding your own readers and writers; {0} is the place of the type name */
    private static $searchLocations = [
        ['type' => 'IWriter', 'path' => 'PHPExcel/Writer/{0}.php', 'class' => 'PHPExcel_Writer_{0}'],
        ['type' => 'IReader', 'path' => 'PHPExcel/Reader/{0}.php', 'class' => 'PHPExcel_Reader_{0}'],
    ];

    public static function getSearchLocations()
    {
        return self::$searchLocations;
    }

    public static function setSearchLocations($value)
    {
        if (!is_array($value)) {
            throw new PHPExcel_Reader_Exception('Invalid parameter passed.');
        }
        self::$searchLocations = $value;
    }

    public static function addSearchLocation($type = '', $location = '', $classname = '')
    {
        self::$searchLocations[] = ['type' => $type, 'path' => $location, 'class' => $classname];
    }

    /**
     * The type name may come from the user: letters, digits and underscores only, and only the expected
     * interface.
     */
    private static function findClass(string $kind, string $type, string $interface): ?string
    {
        if (!preg_match('/^\w+$/D', $type)) {
            return null;
        }
        foreach (self::$searchLocations as $location) {
            if ($location['type'] === $kind) {
                $class = str_replace('{0}', $type, $location['class']);
                if (class_exists($class) && is_subclass_of($class, $interface) && !(new ReflectionClass($class))->isAbstract()) {
                    return $class;
                }
            }
        }

        return null;
    }

    /** @param string $writerType "Excel2007", "Excel5", "OpenDocument", "CSV", "HTML" or "PDF" */
    public static function createWriter(PHPExcel $phpExcel, $writerType = '')
    {
        $class = self::findClass('IWriter', (string) $writerType, PHPExcel_Writer_IWriter::class);
        if ($class === null) {
            throw new PHPExcel_Reader_Exception("No IWriter found for type $writerType");
        }

        return new $class($phpExcel);
    }

    /** @param string $readerType "Excel2007", "Excel5", "OOCalc", "CSV", "HTML" or "Excel2003XML" */
    public static function createReader($readerType = '')
    {
        $class = self::findClass('IReader', (string) $readerType, PHPExcel_Reader_IReader::class);
        if ($class === null) {
            throw new PHPExcel_Reader_Exception("No IReader found for type $readerType");
        }

        return new $class();
    }

    public static function load($pFilename)
    {
        return self::loadString(Files::read((string) $pFilename));
    }

    /** Reads from the content instead of a file; detects the type from the content. */
    public static function loadString(string $data): PHPExcel
    {
        return self::createReader(self::identifyData($data))->loadString($data);
    }

    public static function identify($pFilename)
    {
        return self::identifyData(Files::read((string) $pFilename));
    }

    /** Looks at the content; does not trust the extension. */
    public static function identifyData(string $data): string
    {
        $start = ltrim(substr($data, 0, 4096), "\xEF\xBB\xBF \t\r\n");
        if (strpos($start, 'urn:schemas-microsoft-com:office:spreadsheet') !== false && preg_match('/^<(?:\?xml|\w*:?Workbook)/', $start)) {
            return 'Excel2003XML';
        }
        if (strncmp($start, 'ID;P', 4) === 0) {
            return 'SYLK';
        }
        $type = Book::translate(static function () use ($data) {
            return SharpExcel\Workbook::identify($data);
        });
        if (!isset(self::READERS[$type])) {
            throw new PHPExcel_Reader_Exception('Unable to identify a reader for this file');
        }

        return self::READERS[$type];
    }

    public static function createReaderForFile($pFilename)
    {
        return self::createReader(self::identify($pFilename));
    }
}
