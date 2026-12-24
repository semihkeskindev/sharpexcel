<?php

/**
 * For projects that do not use Composer: include this file instead of the old line `require
 * 'Classes/PHPExcel.php'`. Not needed in Composer projects.
 */
spl_autoload_register(static function (string $class): void {
    static $files = [
        'PHPExcel' => 'PHPExcel', 'PHPExcel_Chart' => 'Chart', 'PHPExcel_Comment' => 'Comment', 'PHPExcel_DocumentProperties' => 'Document', 'PHPExcel_DocumentSecurity' => 'Document',
        'PHPExcel_Exception' => 'Exceptions', 'PHPExcel_Reader_Exception' => 'Exceptions', 'PHPExcel_Writer_Exception' => 'Exceptions', 'PHPExcel_Calculation_Exception' => 'Exceptions',
        'PHPExcel_Chart_Exception' => 'Exceptions', 'PHPExcel_IComparable' => 'Style', 'PHPExcel_IOFactory' => 'IOFactory', 'PHPExcel_NamedRange' => 'NamedRange',
        'PHPExcel_Settings' => 'Settings', 'PHPExcel_CachedObjectStorageFactory' => 'Settings', 'PHPExcel_Autoloader' => 'Settings', 'PHPExcel_HashTable' => 'Settings',
        'PHPExcel_ReferenceHelper' => 'ReferenceHelper', 'PHPExcel_Helper_HTML' => 'ReferenceHelper', 'PHPExcel_WorksheetIterator' => 'Iterators',
        'PHPExcel_Reader_HTML' => 'HtmlReader', 'PHPExcel_Reader_Excel2003XML' => 'Excel2003XmlReader',
        'PHPExcel_Worksheet_Row' => 'Iterators', 'PHPExcel_Worksheet_Column' => 'Iterators', 'PHPExcel_Worksheet_BaseDrawing' => 'Drawing',
        'PHPExcel_Worksheet_MemoryDrawing' => 'Drawing', 'PHPExcel_Worksheet_HeaderFooterDrawing' => 'Drawing',
    ];
    static $prefixes = [
        'PHPExcel_Cell' => 'Cell', 'PHPExcel_RichText' => 'RichText', 'PHPExcel_Style' => 'Style', 'PHPExcel_Chart_' => 'Chart', 'PHPExcel_Shared_' => 'Shared',
        'PHPExcel_Calculation' => 'Calculation', 'PHPExcel_CalcEngine_' => 'Calculation', 'PHPExcel_Reader_' => 'Reader', 'PHPExcel_Writer_PDF' => 'Pdf', 'PHPExcel_Writer_' => 'Writer',
        'PHPExcel_Worksheet_AutoFilter' => 'AutoFilter', 'PHPExcel_Worksheet_Drawing' => 'Drawing',
    ];
    if (strncmp($class, 'SharpExcel\\Compat\\', 18) === 0) {
        $file = 'Compat/' . substr($class, 18);
    } elseif (strncmp($class, 'SharpExcel\\', 11) === 0) {
        $file = 'Compat/MissingExtension';  // if the extension is loaded, these classes are already defined
    } elseif (isset($files[$class])) {
        $file = $files[$class];
    } elseif (strncmp($class, 'PHPExcel_', 9) === 0) {
        $file = preg_match('/^PHPExcel_Worksheet_\w*Iterator$/D', $class) ? 'Iterators' : ($class === 'PHPExcel_Worksheet' ? 'Worksheet' : null);
        foreach ($file === null ? $prefixes : [] as $prefix => $name) {
            if (strncmp($class, $prefix, strlen($prefix)) === 0) {
                $file = $name;
                break;
            }
        }
        $file = $file ?? (strncmp($class, 'PHPExcel_Worksheet_', 19) === 0 ? 'WorksheetSettings' : null);
    } else {
        return;
    }
    if ($file !== null && is_file(__DIR__ . '/' . $file . '.php')) {
        require_once __DIR__ . '/' . $file . '.php';
    }
});
