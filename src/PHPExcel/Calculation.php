<?php

use SharpExcel\Compat\Book;

/** Formula engine of a workbook. */
class PHPExcel_Calculation
{
    public const RETURN_ARRAY_AS_ERROR = 'error';
    public const RETURN_ARRAY_AS_VALUE = 'value';
    public const RETURN_ARRAY_AS_ARRAY = 'array';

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

    /**
     * The language of _translateFormulaToLocale(): "de", "pt_br"... Returns false and changes nothing if the
     * language is not known; SharpExcel\Workbook::getLocales() lists the known ones.
     */
    public function setLocale($locale = 'en_us')
    {
        $locale = strtolower((string) $locale);
        $language = strtok($locale, '_-');
        $known = array_map(static function (string $code): string {
            return strtok($code, '-');
        }, SharpExcel\Workbook::getLocales());
        if ($language !== 'no' && !in_array($language, $known, true)) {
            return false;
        }
        self::$locale = $locale;

        return true;
    }

    /** "=SUM(A1:A3)" → "=SUMME(A1:A3)" */
    public function _translateFormulaToLocale($formula)
    {
        return self::translateFormula((string) $formula, false);
    }

    public function _translateFormulaToEnglish($formula)
    {
        return self::translateFormula((string) $formula, true);
    }

    private static function translateFormula(string $formula, bool $toEnglish): string
    {
        return Book::translate(static function () use ($formula, $toEnglish) {
            return SharpExcel\Workbook::translateFormula($formula, self::$locale, $toEnglish);
        });
    }

    public static function getTRUE()
    {
        return self::translateFormula('TRUE', false);
    }

    public static function getFALSE()
    {
        return self::translateFormula('FALSE', false);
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
