<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Functions;

/** Formula engine of a workbook. */
class PHPExcel_Calculation
{
    const RETURN_ARRAY_AS_ERROR = 'error';
    const RETURN_ARRAY_AS_VALUE = 'value';
    const RETURN_ARRAY_AS_ARRAY = 'array';

    /** @var PHPExcel_Calculation|null */
    private static $shared;

    /** @var string */
    private static $arrayReturnType = self::RETURN_ARRAY_AS_VALUE;

    /** @var string */
    private static $locale = 'en_us';

    /** @var bool */
    public $suppressFormulaErrors = false;

    /** @var string|null */
    public $formulaError;

    /** @var int only stored: circular formulas are not iterated, they throw */
    public $cyclicFormulaCount = 1;

    /** @var PHPExcel|null */
    private $workbook;

    /** @var PHPExcel_CalcEngine_Logger */
    private $debugLog;

    /** @var bool */
    private $cacheEnabled = true;

    public function __construct(?PHPExcel $workbook = null)
    {
        $this->workbook = $workbook;
        $this->debugLog = new PHPExcel_CalcEngine_Logger();
    }

    public static function getInstance(?PHPExcel $workbook = null)
    {
        return $workbook ? $workbook->getCalculationEngine() : (self::$shared ?? self::$shared = new self());
    }

    private function workbook(): PHPExcel
    {
        return $this->workbook ?? $this->workbook = new PHPExcel();
    }

    /**
     * Adds a new function that formulas can use: registerFunction('VAT', fn ($amount) => $amount * 0.2).
     * Ranges arrive as arrays of rows.
     */
    public function registerFunction(string $name, callable $function, int $minArguments = 0, int $maxArguments = -1): self
    {
        $this->workbook()->book()->native->registerFunction($name, $function, $minArguments, $maxArguments);

        return $this;
    }

    public function calculate(?PHPExcel_Cell $pCell = null)
    {
        return $this->calculateCellValue($pCell);
    }

    public function calculateCellValue(?PHPExcel_Cell $pCell = null, $resetLog = true)
    {
        return $pCell ? $pCell->getCalculatedValue($resetLog) : null;
    }

    /** Calculates a formula without writing it to a cell. */
    public function calculateFormula($formula, $cellID = null, ?PHPExcel_Cell $pCell = null)
    {
        $worksheet = $pCell ? $pCell->getWorksheet() : $this->workbook()->getActiveSheet();
        $worksheet->book()->prepared();
        try {
            return $worksheet->native()->getWorkbook()->calculate(
                '=' . ltrim((string) $formula, '='),
                $worksheet->native(),
                (string) ($cellID ?? ($pCell ? $pCell->getCoordinate() : 'A1')),
                self::$arrayReturnType === self::RETURN_ARRAY_AS_ARRAY
            );
        } catch (PHPExcel_Calculation_Exception $e) {
            $this->formulaError = $e->getMessage();
            if ($this->suppressFormulaErrors) {
                return false;
            }
            throw $e;
        }
    }

    public function _calculateFormulaValue($formula, $cellID = null, ?PHPExcel_Cell $pCell = null)
    {
        return $this->calculateFormula($formula, $cellID, $pCell);
    }

    /** Values in the range, row by row. */
    public function extractCellRange(&$pRange = 'A1', ?PHPExcel_Worksheet $pSheet = null, $resetLog = true)
    {
        [$title, $range] = PHPExcel_Worksheet::extractSheetTitle((string) $pRange, true);
        if ($title !== '') {
            $pSheet = $this->workbook()->getSheetByName($title);
        }
        if (!$pSheet) {
            return PHPExcel_Calculation_Functions::REF();
        }

        return $pSheet->rangeToArray($range, null, true, false, true);
    }

    public function extractNamedRange(&$pRange = 'A1', ?PHPExcel_Worksheet $pSheet = null, $resetLog = true)
    {
        $name = $this->workbook()->getNamedRange((string) $pRange, $pSheet);

        return $name ? $name->getWorksheet()->rangeToArray($name->getRange(), null, true, false, true) : PHPExcel_Calculation_Functions::REF();
    }

    // --- Cache: the engine refreshes its results whenever the workbook changes -------------------------

    public function flushInstance()
    {
        $this->clearCalculationCache();
    }

    public function getCalculationCacheEnabled()
    {
        return $this->cacheEnabled;
    }

    public function setCalculationCacheEnabled($pValue = true)
    {
        $this->cacheEnabled = (bool) $pValue;
        $this->clearCalculationCache();
    }

    public function enableCalculationCache()
    {
        $this->setCalculationCacheEnabled(true);
    }

    public function disableCalculationCache()
    {
        $this->setCalculationCacheEnabled(false);
    }

    /** Recalculates functions such as NOW() and RAND() even if nothing has changed. */
    public function clearCalculationCache()
    {
        if ($this->workbook) {
            $this->workbook->book()->native->clearCalculationCache();
        }
    }

    public function clearCalculationCacheForWorksheet($worksheetName)
    {
        $this->clearCalculationCache();
    }

    public function renameCalculationCacheForWorksheet($fromWorksheetName, $toWorksheetName)
    {
    }

    public function getValueFromCache($cellReference, &$cellValue)
    {
        return false;
    }

    public function saveValueToCache($cellReference, $cellValue)
    {
    }

    public function getDebugLog()
    {
        return $this->debugLog;
    }

    // --- Language ------------------------------------------------------------------------------------------

    public function getLocale()
    {
        return self::$locale;
    }

    /** "tr" and "en" are supported; for any other language returns false and changes nothing. */
    public function setLocale($locale = 'en_us')
    {
        $locale = strtolower((string) $locale);
        if (!in_array(substr($locale, 0, 2), ['en', 'tr'], true)) {
            return false;
        }
        self::$locale = $locale;

        return true;
    }

    /** "=SUM(A1:A3)" → "=TOPLA(A1:A3)" */
    public function _translateFormulaToLocale($formula)
    {
        return $this->translateFormula((string) $formula, true);
    }

    public function _translateFormulaToEnglish($formula)
    {
        return $this->translateFormula((string) $formula, false);
    }

    private function translateFormula(string $formula, bool $toLocale): string
    {
        if (strncmp(self::$locale, 'tr', 2) !== 0) {
            return $formula;
        }

        return Book::translate(static function () use ($formula, $toLocale) {
            return SharpExcel\Workbook::translateFormula($formula, $toLocale);
        });
    }

    public static function getTRUE()
    {
        return strncmp(self::$locale, 'tr', 2) === 0 ? 'DOĞRU' : 'TRUE';
    }

    public static function getFALSE()
    {
        return strncmp(self::$locale, 'tr', 2) === 0 ? 'YANLIŞ' : 'FALSE';
    }

    public static function setArrayReturnType($returnType)
    {
        if (!in_array($returnType, [self::RETURN_ARRAY_AS_ERROR, self::RETURN_ARRAY_AS_VALUE, self::RETURN_ARRAY_AS_ARRAY], true)) {
            return false;
        }
        self::$arrayReturnType = $returnType;

        return true;
    }

    public static function getArrayReturnType()
    {
        return self::$arrayReturnType;
    }

    // --- List of functions
    // ---------------------------------------------------------------------------------------

    public function isImplemented($pFunction = '')
    {
        return SharpExcel\Workbook::getFunctionArguments((string) $pFunction) !== null;
    }

    /** @return array<string, array> */
    public function listFunctions()
    {
        return array_fill_keys(SharpExcel\Workbook::getFunctionNames(), ['category' => null]);
    }

    public function listAllFunctionNames()
    {
        return SharpExcel\Workbook::getFunctionNames();
    }

    public function listFunctionNames()
    {
        return SharpExcel\Workbook::getFunctionNames();
    }

    public static function wrapResult($value)
    {
        return is_string($value) && !isset(PHPExcel_Cell_DataType::getErrorCodes()[$value]) ? '"' . $value . '"' : $value;
    }

    public static function unwrapResult($value)
    {
        return is_string($value) && strlen($value) > 1 && $value[0] === '"' && substr($value, -1) === '"' ? substr($value, 1, -1) : $value;
    }

    public function __clone()
    {
        throw new PHPExcel_Calculation_Exception('Cloning the calculation engine is not allowed!');
    }
}

/** No calculation log is kept; the settings are only stored. */
class PHPExcel_CalcEngine_Logger
{
    /** @var bool */
    private $write = false;

    /** @var bool */
    private $echo = false;

    public function setWriteDebugLog($pValue = false)
    {
        $this->write = (bool) $pValue;
    }

    public function getWriteDebugLog()
    {
        return $this->write;
    }

    public function setEchoDebugLog($pValue = false)
    {
        $this->echo = (bool) $pValue;
    }

    public function getEchoDebugLog()
    {
        return $this->echo;
    }

    public function writeDebugLog()
    {
    }

    public function clearLog()
    {
    }

    public function getLog()
    {
        return [];
    }
}

/** Description of a formula function: category, name in Excel and in PHPExcel. */
class PHPExcel_Calculation_Function
{
    const CATEGORY_CUBE = 'Cube';
    const CATEGORY_DATABASE = 'Database';
    const CATEGORY_DATE_AND_TIME = 'Date and Time';
    const CATEGORY_ENGINEERING = 'Engineering';
    const CATEGORY_FINANCIAL = 'Financial';
    const CATEGORY_INFORMATION = 'Information';
    const CATEGORY_LOGICAL = 'Logical';
    const CATEGORY_LOOKUP_AND_REFERENCE = 'Lookup and Reference';
    const CATEGORY_MATH_AND_TRIG = 'Math and Trig';
    const CATEGORY_STATISTICAL = 'Statistical';
    const CATEGORY_TEXT_AND_DATA = 'Text and Data';

    /** @var string */
    private $category;

    /** @var string */
    private $excelName;

    /** @var string */
    private $phpExcelName;

    public function __construct($pCategory = null, $pExcelName = null, $pPHPExcelName = null)
    {
        if ($pCategory === null || $pExcelName === null || $pPHPExcelName === null) {
            throw new PHPExcel_Calculation_Exception('Invalid parameters passed.');
        }
        $this->category = $pCategory;
        $this->excelName = $pExcelName;
        $this->phpExcelName = $pPHPExcelName;
    }

    public function getCategory()
    {
        return $this->category;
    }

    public function setCategory($value = null)
    {
        if ($value === null) {
            throw new PHPExcel_Calculation_Exception('Invalid parameter passed.');
        }
        $this->category = $value;
    }

    public function getExcelName()
    {
        return $this->excelName;
    }

    public function setExcelName($value)
    {
        $this->excelName = $value;
    }

    public function getPHPExcelName()
    {
        return $this->phpExcelName;
    }

    public function setPHPExcelName($value)
    {
        $this->phpExcelName = $value;
    }
}

/** Error values and helpers shared by the formula functions. */
class PHPExcel_Calculation_Functions extends Functions
{
    const COMPATIBILITY_EXCEL = 'Excel';
    const COMPATIBILITY_GNUMERIC = 'Gnumeric';
    const COMPATIBILITY_OPENOFFICE = 'OpenOfficeCalc';

    const RETURNDATE_PHP_NUMERIC = 'P';
    const RETURNDATE_PHP_OBJECT = 'O';
    const RETURNDATE_EXCEL = 'E';

    protected const NAMES = ['IS_BLANK' => 'ISBLANK', 'IS_ERR' => 'ISERR', 'IS_ERROR' => 'ISERROR', 'IS_NA' => 'ISNA', 'IS_EVEN' => 'ISEVEN', 'IS_ODD' => 'ISODD',
        'IS_NUMBER' => 'ISNUMBER', 'IS_LOGICAL' => 'ISLOGICAL', 'IS_TEXT' => 'ISTEXT', 'IS_NONTEXT' => 'ISNONTEXT', 'N' => 'N', 'TYPE' => 'TYPE', 'ERROR_TYPE' => 'ERROR.TYPE'];

    /** @var string */
    private static $returnDateType = self::RETURNDATE_EXCEL;

    public static function setCompatibilityMode($compatibilityMode)
    {
        return $compatibilityMode === self::COMPATIBILITY_EXCEL;
    }

    public static function getCompatibilityMode()
    {
        return self::COMPATIBILITY_EXCEL;
    }

    /** Result of the PHPExcel_Calculation_DateTime methods: Excel serial number, Unix time or DateTime. */
    public static function setReturnDateType($returnDateType)
    {
        if (!in_array($returnDateType, [self::RETURNDATE_PHP_NUMERIC, self::RETURNDATE_PHP_OBJECT, self::RETURNDATE_EXCEL], true)) {
            return false;
        }
        self::$returnDateType = $returnDateType;

        return true;
    }

    public static function getReturnDateType()
    {
        return self::$returnDateType;
    }

    public static function DUMMY()
    {
        return '#Not Yet Implemented';
    }

    public static function DIV0()
    {
        return '#DIV/0!';
    }

    public static function NA()
    {
        return '#N/A';
    }

    public static function NaN()
    {
        return '#NUM!';
    }

    public static function NAME()
    {
        return '#NAME?';
    }

    public static function REF()
    {
        return '#REF!';
    }

    public static function NULL()
    {
        return '#NULL!';
    }

    public static function VALUE()
    {
        return '#VALUE!';
    }

    public static function VERSION()
    {
        return 'SharpExcel ' . \SharpExcel\VERSION;
    }

    /** Flattens nested arrays into a single list. */
    public static function flattenArray($array)
    {
        $flat = [];
        $values = (array) $array;
        array_walk_recursive($values, static function ($value) use (&$flat) {
            $flat[] = $value;
        });

        return $flat;
    }

    public static function flattenSingleValue($value = '')
    {
        while (is_array($value)) {
            $value = array_pop($value);
        }

        return $value;
    }
}

class PHPExcel_Calculation_Financial extends Functions
{
}

class PHPExcel_Calculation_MathTrig extends Functions
{
    protected const NAMES = ['CEILING' => 'CEILING', 'INT' => 'INT', 'LOG_BASE' => 'LOG', 'MOD' => 'MOD', 'RAND' => 'RAND', 'SIGN' => 'SIGN', 'SQRTPI' => 'SQRTPI', 'TRUNC' => 'TRUNC'];
}

class PHPExcel_Calculation_Statistical extends Functions
{
}

class PHPExcel_Calculation_Engineering extends Functions
{
    protected const NAMES = ['BINTODEC' => 'BIN2DEC', 'BINTOHEX' => 'BIN2HEX', 'BINTOOCT' => 'BIN2OCT', 'DECTOBIN' => 'DEC2BIN', 'DECTOHEX' => 'DEC2HEX', 'DECTOOCT' => 'DEC2OCT',
        'HEXTOBIN' => 'HEX2BIN', 'HEXTODEC' => 'HEX2DEC', 'HEXTOOCT' => 'HEX2OCT', 'OCTTOBIN' => 'OCT2BIN', 'OCTTODEC' => 'OCT2DEC', 'OCTTOHEX' => 'OCT2HEX', 'CONVERTUOM' => 'CONVERT'];
}

class PHPExcel_Calculation_Database extends Functions
{
}

class PHPExcel_Calculation_LookupRef extends Functions
{
    protected const NAMES = ['CELL_ADDRESS' => 'ADDRESS'];
}

class PHPExcel_Calculation_Logical extends Functions
{
    protected const NAMES = ['LOGICAL_AND' => 'AND', 'LOGICAL_OR' => 'OR', 'NOT' => 'NOT', 'STATEMENT_IF' => 'IF', 'IFERROR' => 'IFERROR', 'TRUE' => 'TRUE', 'FALSE' => 'FALSE'];
}

class PHPExcel_Calculation_TextData extends Functions
{
    protected const NAMES = ['CHARACTER' => 'CHAR', 'TRIMNONPRINTABLE' => 'CLEAN', 'TRIMSPACES' => 'TRIM', 'ASCIICODE' => 'CODE', 'SEARCHSENSITIVE' => 'FIND', 'SEARCHINSENSITIVE' => 'SEARCH',
        'FIXEDFORMAT' => 'FIXED', 'STRINGLENGTH' => 'LEN', 'LOWERCASE' => 'LOWER', 'UPPERCASE' => 'UPPER', 'PROPERCASE' => 'PROPER', 'RETURNSTRING' => 'T', 'TEXTFORMAT' => 'TEXT'];
}

class PHPExcel_Calculation_DateTime extends Functions
{
    protected const NAMES = ['DATETIMENOW' => 'NOW', 'DATENOW' => 'TODAY', 'DAYOFMONTH' => 'DAY', 'DAYOFWEEK' => 'WEEKDAY', 'WEEKOFYEAR' => 'WEEKNUM', 'MONTHOFYEAR' => 'MONTH',
        'HOUROFDAY' => 'HOUR', 'MINUTEOFHOUR' => 'MINUTE', 'SECONDOFMINUTE' => 'SECOND'];

    /** Those that return a date or a time */
    private const DATES = ['DATE', 'DATEVALUE', 'TIME', 'TIMEVALUE', 'EDATE', 'EOMONTH', 'WORKDAY', 'NOW', 'TODAY'];

    public static function __callStatic(string $name, array $arguments)
    {
        array_walk_recursive($arguments, static function (&$value) {
            $value = is_string($value) ? self::readable($value) : $value;
        });
        $function = self::NAMES[$name] ?? strtoupper($name);
        if (($function === 'WORKDAY' || $function === 'NETWORKDAYS') && count($arguments) > 2) {
            // Holidays can be given as an array or one by one; dates in text form are converted to serial
            // numbers.
            $holidays = PHPExcel_Calculation_Functions::flattenArray(array_splice($arguments, 2));
            $arguments[] = array_map([self::class, 'serial'], $holidays);
        }
        $result = self::evaluate($function, $arguments);
        if (!is_numeric($result) || !in_array($function, self::DATES, true)) {
            return $result;
        }
        switch (PHPExcel_Calculation_Functions::getReturnDateType()) {
            case PHPExcel_Calculation_Functions::RETURNDATE_PHP_NUMERIC:
                return $result < 1 ? (int) round($result * 86400) : (int) PHPExcel_Shared_Date::ExcelToPHP($result);
            case PHPExcel_Calculation_Functions::RETURNDATE_PHP_OBJECT:
                return PHPExcel_Shared_Date::ExcelToPHPObject($result);
            default:
                return $result;
        }
    }

    /**
     * PHPExcel reads "07/12/1982" as day/month/year in every language; it also accepts ordinals such as "1st
     * Feb 2010".
     */
    public static function readable(string $text): string
    {
        $text = preg_replace('/(\d)(?:st|nd|rd|th)\b/i', '$1', $text);
        if (!preg_match('~^(\d{1,2})[ ./\-](\d{1,2})[ ./\-](\d{4})$~', $text, $m)) {
            return $text;
        }
        [$day, $month] = $m[2] > 12 ? [$m[2], $m[1]] : [$m[1], $m[2]];

        return sprintf('%04d-%02d-%02d', $m[3], $month, $day);
    }

    /** @return mixed */
    private static function serial($value)
    {
        return is_string($value) && !is_numeric($value) ? self::evaluate('DATEVALUE', [$value]) : $value;
    }

    public static function isLeapYear($year)
    {
        return ($year % 4 === 0 && $year % 100 !== 0) || $year % 400 === 0;
    }

    public static function getDateValue($dateValue)
    {
        return is_numeric($dateValue) ? $dateValue : self::DATEVALUE($dateValue);
    }
}
