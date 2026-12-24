<?php

use SharpExcel\Compat\Book;

/**
 * Workbook. Cells, styles and formulas live in the C++ engine; this class connects PHPExcel's interface to it.
 */
class PHPExcel
{
    use \SharpExcel\Compat\NotSerializable;

    /** @var Book */
    private $book;

    /** @var PHPExcel_Worksheet[] in the same order as the sheets in the engine */
    private $worksheets = [];

    /**
     * @var bool there are no sheets; the engine cannot keep a workbook without one, so it has a temporary empty
     *     sheet
     */
    private $empty = false;

    /** @var int */
    private $activeSheetIndex = 0;

    /** @var PHPExcel_DocumentProperties|null */
    private $properties;

    /** @var PHPExcel_DocumentSecurity|null */
    private $security;

    /** @var PHPExcel_Calculation|null */
    private $calculation;

    /** @var string */
    private $id;

    /** @var array macro and ribbon data: only stored, not written to the file */
    private $macros = ['has' => false, 'code' => null, 'certificate' => null, 'ribbon' => null, 'objects' => null];

    public function __construct()
    {
        $this->adopt(Book::create());
        $this->worksheets[0]->setTitle('Worksheet');
    }

    /**
     * Wraps a workbook read by the engine.
     *
     * @internal
     */
    public static function wrap(Book $book): self
    {
        $excel = (new ReflectionClass(self::class))->newInstanceWithoutConstructor();
        $excel->adopt($book);

        return $excel;
    }

    private function adopt(Book $book): void
    {
        $this->id = uniqid('', true);
        $this->book = $book;
        $this->worksheets = [];
        for ($i = 0, $count = $book->native->getSheetCount(); $i < $count; ++$i) {
            $this->worksheets[] = PHPExcel_Worksheet::wrap($this, $book, $book->native->getSheet($i));
        }
        $this->activeSheetIndex = $book->native->getActiveSheetIndex();
    }

    /** @internal */
    public function book(): Book
    {
        return $this->book;
    }

    /** Passes pending changes to the engine and returns the engine's own interface. */
    public function getNativeWorkbook(): SharpExcel\Workbook
    {
        foreach ($this->worksheets as $worksheet) {
            $worksheet->sync();
        }
        if ($this->properties) {
            $this->book->native->set('properties', $this->properties->export());
        }
        if ($this->security) {
            $this->book->native->set('security', $this->security->export());
        }

        return $this->book->prepared();
    }

    /**
     * Returns the workbook as file content: "Excel2007", "Excel5", "OpenDocument", "CSV" or "HTML".
     *
     * @param array $options options of SharpExcel\Workbook::toString
     */
    public function toString(string $format = 'Excel2007', array $options = []): string
    {
        if ($this->empty) {
            throw new PHPExcel_Writer_Exception('The workbook has no worksheets.');
        }

        return $this->getNativeWorkbook()->toString($format, $options);
    }

    // --- Sheets -----------------------------------------------------------------------------------

    public function getActiveSheet()
    {
        return $this->getSheet($this->activeSheetIndex);
    }

    public function createSheet($iSheetIndex = null)
    {
        $worksheet = new PHPExcel_Worksheet($this);
        $this->addSheet($worksheet, $iSheetIndex);

        return $worksheet;
    }

    public function sheetNameExists($pSheetName)
    {
        return $this->getSheetByName($pSheetName) !== null;
    }

    /** Moves the sheet to the workbook in the engine; the $pSheet object stays the same. */
    public function addSheet(PHPExcel_Worksheet $pSheet, $iSheetIndex = null)
    {
        $title = $pSheet->getTitle();
        if ($this->sheetNameExists($title)) {
            throw new PHPExcel_Exception("Workbook already contains a worksheet named '{$title}'. Rename this worksheet first.");
        }
        if ($pSheet->isAdded()) {
            return $this->addExternalSheet($pSheet, $iSheetIndex);
        }
        $this->insert($pSheet, $iSheetIndex, true);

        return $pSheet;
    }

    /** Moves a sheet of another workbook to this one together with its styles. */
    public function addExternalSheet(PHPExcel_Worksheet $pSheet, $iSheetIndex = null)
    {
        $title = $pSheet->getTitle();
        if ($this->sheetNameExists($title)) {
            throw new PHPExcel_Exception("Workbook already contains a worksheet named '{$title}'. Rename the external sheet first.");
        }
        $source = $pSheet->isAdded() ? $pSheet->getParent() : null;
        $names = $source ? $source->getNamedRanges() : [];
        $this->insert($pSheet, $iSheetIndex, false);
        foreach ($names as $name) {
            if ($name->getWorksheet() === $pSheet && !$name->getLocalOnly()) {
                $this->addNamedRange(new PHPExcel_NamedRange($name->getName(), $pSheet, $name->getRange()));
            }
        }

        return $pSheet;
    }

    /** @param int|null $index */
    private function insert(PHPExcel_Worksheet $worksheet, $index, bool $adoptDefaultStyle): void
    {
        $count = count($this->worksheets);
        $index = $index === null ? $count : max(0, min((int) $index, $count));
        $previous = $worksheet->isAdded() ? $worksheet->getParent() : null;
        $position = $previous ? $previous->getIndex($worksheet) : null;
        $native = $worksheet->copyInto($this->book, $index, $adoptDefaultStyle);
        if ($previous) {
            $previous->discard($position);
        }
        $worksheet->moveTo($this, $this->book, $native);
        array_splice($this->worksheets, $index, 0, [$worksheet]);
        if ($this->empty) {
            $this->book->native->removeSheet(1);
            $this->empty = false;
            $this->activeSheetIndex = 0;
        } elseif ($this->activeSheetIndex >= $index) {
            ++$this->activeSheetIndex;
        }
        $this->book->native->setActiveSheetIndex($this->activeSheetIndex);
    }

    public function removeSheetByIndex($pIndex = 0)
    {
        $count = count($this->worksheets);
        if (!isset($this->worksheets[$pIndex])) {
            throw new PHPExcel_Exception("You tried to remove a sheet by the out of bounds index: {$pIndex}. The actual number of sheets is {$count}.");
        }
        // If someone else holds on to the sheet, its content has to be kept (to add it again at another
        // position, for example).
        $worksheet = $this->worksheets[$pIndex];
        $worksheet->sync();
        $alive = WeakReference::create($worksheet);
        $this->worksheets[$pIndex] = null;
        unset($worksheet);
        if ($held = $alive->get()) {
            $held->detach();
        }
        $this->discard((int) $pIndex);
    }

    /** Removes the sheet from the engine and from the list. */
    private function discard(int $index): void
    {
        if (count($this->worksheets) === 1) {
            $this->book->native->createSheet("\u{2063}");
            $this->empty = true;
        }
        $this->book->native->removeSheet($index);
        array_splice($this->worksheets, $index, 1);
        if ($this->activeSheetIndex > $index || $this->activeSheetIndex > count($this->worksheets) - 1) {
            $this->activeSheetIndex = max(0, $this->activeSheetIndex - 1);
        }
        $this->book->native->setActiveSheetIndex($this->activeSheetIndex);
    }

    public function getSheet($pIndex = 0)
    {
        if (!isset($this->worksheets[$pIndex])) {
            $count = count($this->worksheets);
            throw new PHPExcel_Exception("Your requested sheet index: {$pIndex} is out of bounds. The actual number of sheets is {$count}.");
        }

        return $this->worksheets[$pIndex];
    }

    public function getAllSheets()
    {
        return $this->worksheets;
    }

    public function getSheetByName($pName = '')
    {
        foreach ($this->worksheets as $worksheet) {
            if ($worksheet !== null && $worksheet->getTitle() === (string) $pName) {
                return $worksheet;
            }
        }

        return null;
    }

    public function getIndex(PHPExcel_Worksheet $pSheet)
    {
        $index = array_search($pSheet, $this->worksheets, true);
        if ($index === false) {
            throw new PHPExcel_Exception('Sheet does not exist.');
        }

        return $index;
    }

    public function setIndexByName($sheetName, $newIndex)
    {
        $worksheet = $this->getSheetByName($sheetName);
        if (!$worksheet) {
            throw new PHPExcel_Exception('Sheet does not exist.');
        }
        $newIndex = max(0, min((int) $newIndex, count($this->worksheets) - 1));
        $old = $this->getIndex($worksheet);
        $this->book->native->moveSheet($old, $newIndex);
        array_splice($this->worksheets, $old, 1);
        array_splice($this->worksheets, $newIndex, 0, [$worksheet]);
        $this->activeSheetIndex = $this->book->native->getActiveSheetIndex();

        return $newIndex;
    }

    public function getSheetCount()
    {
        return count($this->worksheets);
    }

    public function getActiveSheetIndex()
    {
        return $this->activeSheetIndex;
    }

    public function setActiveSheetIndex($pIndex = 0)
    {
        if (!isset($this->worksheets[$pIndex])) {
            $count = count($this->worksheets);
            throw new PHPExcel_Exception("You tried to set a sheet active by the out of bounds index: {$pIndex}. The actual number of sheets is {$count}.");
        }
        $this->activeSheetIndex = (int) $pIndex;
        $this->book->native->setActiveSheetIndex($this->activeSheetIndex);

        return $this->getActiveSheet();
    }

    public function setActiveSheetIndexByName($pValue = '')
    {
        $worksheet = $this->getSheetByName($pValue);
        if (!$worksheet) {
            throw new PHPExcel_Exception('Workbook does not contain sheet:' . $pValue);
        }

        return $this->setActiveSheetIndex($this->getIndex($worksheet));
    }

    public function getSheetNames()
    {
        return array_map(static function (PHPExcel_Worksheet $worksheet) {
            return $worksheet->getTitle();
        }, $this->worksheets);
    }

    public function sheetCodeNameExists($pSheetCodeName)
    {
        return $this->getSheetByCodeName($pSheetCodeName) !== null;
    }

    public function getSheetByCodeName($pName = '')
    {
        foreach ($this->worksheets as $worksheet) {
            if ($worksheet->getCodeName() === $pName) {
                return $worksheet;
            }
        }

        return null;
    }

    public function getWorksheetIterator()
    {
        return new PHPExcel_WorksheetIterator($this);
    }

    /** Lets go of the sheets; gives memory back immediately if the workbook is not going to be used again. */
    public function disconnectWorksheets()
    {
        foreach ($this->worksheets as $worksheet) {
            $worksheet->disconnectCells();
        }
        $this->worksheets = [];
        $this->calculation = null;
        $this->book = Book::create();
        $this->book->native->getSheet(0)->setTitle("\u{2063}");
        $this->empty = true;
        $this->activeSheetIndex = 0;
    }

    // --- Defined names ----------------------------------------------------------------------------------

    /**
     * Names that refer to a range of cells. Names that contain constants or formulas stay in the engine and are
     * not visible here.
     */
    public function getNamedRanges()
    {
        $ranges = [];
        foreach ($this->book->native->getNames() as $name) {
            $range = PHPExcel_NamedRange::wrap($this, $name);
            if ($range) {
                $scope = $range->getLocalOnly() ? $range->getScope()->getTitle() . '!' : '';
                $ranges[$scope . $range->getName()] = $range;
            }
        }

        return $ranges;
    }

    public function addNamedRange(PHPExcel_NamedRange $namedRange)
    {
        $namedRange->bindTo($this);

        return true;
    }

    public function getNamedRange($namedRange, ?PHPExcel_Worksheet $pSheet = null)
    {
        $found = null;
        if ($namedRange != '') {
            foreach ($this->getNamedRanges() as $range) {
                if (strcasecmp($range->getName(), $namedRange) !== 0) {
                    continue;
                }
                if ($range->getLocalOnly()) {
                    if ($pSheet !== null && $range->getScope() === $pSheet) {
                        return $range;
                    }
                } else {
                    $found = $range;
                }
            }
        }

        return $found;
    }

    public function removeNamedRange($namedRange, ?PHPExcel_Worksheet $pSheet = null)
    {
        if ($pSheet === null) {
            $this->book->native->removeName((string) $namedRange);
        } elseif ($pSheet->isAdded()) {
            $this->book->native->removeName((string) $namedRange, $pSheet->native());
        }

        return $this;
    }

    // --- Styles --------------------------------------------------------------------------------------------

    /** The style that affects all cells without formatting of their own. */
    public function getDefaultStyle()
    {
        return PHPExcel_Style::ofDefault($this->book);
    }

    public function getCellXfCollection()
    {
        $styles = [];
        for ($i = 0, $count = $this->book->native->getStyleCount(); $i < $count; ++$i) {
            $styles[] = $this->getCellXfByIndex($i);
        }

        return $styles;
    }

    public function getCellXfByIndex($pIndex = 0)
    {
        return PHPExcel_Style::ofArray($this->book->style((int) $pIndex))->setIndex((int) $pIndex);
    }

    public function getCellXfByHashCode($pValue = '')
    {
        foreach ($this->getCellXfCollection() as $style) {
            if ($style->getHashCode() === $pValue) {
                return $style;
            }
        }

        return false;
    }

    public function cellXfExists($pCellStyle = null)
    {
        return $pCellStyle instanceof PHPExcel_Style && $this->getCellXfByHashCode($pCellStyle->getHashCode()) !== false;
    }

    public function addCellXf(PHPExcel_Style $style)
    {
        $style->setIndex($this->book->addStyle($style->export()));
    }

    /** Style numbers do not change in the engine; unused ones are not written to the file anyway. */
    public function removeCellXfByIndex($pIndex = 0)
    {
        $this->getCellXfByIndex($pIndex);
    }

    public function getCellXfSupervisor()
    {
        return $this->getActiveSheet()->getStyle('A1');
    }

    public function getCellStyleXfCollection()
    {
        return [$this->getDefaultStyle()];
    }

    public function getCellStyleXfByIndex($pIndex = 0)
    {
        return $this->getDefaultStyle();
    }

    public function getCellStyleXfByHashCode($pValue = '')
    {
        return $this->getDefaultStyle()->getHashCode() === $pValue ? $this->getDefaultStyle() : false;
    }

    public function addCellStyleXf(PHPExcel_Style $pStyle)
    {
        $this->addCellXf($pStyle);
    }

    public function removeCellStyleXfByIndex($pIndex = 0)
    {
    }

    /** The engine does not write unused styles to the file; no separate cleanup is needed. */
    public function garbageCollect()
    {
    }

    // --- Document information
    // -----------------------------------------------------------------------------------

    public function getProperties()
    {
        if (!$this->properties) {
            $this->properties = new PHPExcel_DocumentProperties();
            $this->properties->import($this->book->native->get('properties'));
        }

        return $this->properties;
    }

    public function setProperties(PHPExcel_DocumentProperties $pValue)
    {
        $this->properties = $pValue;
    }

    public function getSecurity()
    {
        if (!$this->security) {
            $this->security = new PHPExcel_DocumentSecurity();
            $this->security->import($this->book->native->get('security'));
        }

        return $this->security;
    }

    public function setSecurity(PHPExcel_DocumentSecurity $pValue)
    {
        $this->security = $pValue;
    }

    public function getCalculationEngine()
    {
        return $this->calculation ?? $this->calculation = new PHPExcel_Calculation($this);
    }

    public function getID()
    {
        return $this->id;
    }

    /** An independent copy of the workbook with its sheets. */
    public function copy()
    {
        return clone $this;
    }

    public function __clone()
    {
        $codeNames = [];
        foreach ($this->worksheets as $worksheet) {
            $worksheet->sync();
            $codeNames[] = $worksheet->getCodeName();
        }
        if ($this->properties) {
            $this->properties = clone $this->properties;
        }
        if ($this->security) {
            $this->security = clone $this->security;
        }
        $this->calculation = null;
        $empty = $this->empty;
        $this->adopt($this->book->duplicate());
        if ($empty) {
            $this->worksheets = [];
        }
        foreach ($this->worksheets as $i => $worksheet) {
            $worksheet->setCodeName($codeNames[$i]);
        }
    }

    // --- Macros and ribbon
    // ------------------------------------------------------------------------------------------
    // The data is only stored. Files with macros are written without them.

    public function hasMacros()
    {
        return $this->macros['has'];
    }

    public function setHasMacros($hasMacros = false)
    {
        $this->macros['has'] = (bool) $hasMacros;
    }

    public function setMacrosCode($MacrosCode = null)
    {
        $this->macros['code'] = $MacrosCode;
        $this->macros['has'] = $MacrosCode !== null;
    }

    public function getMacrosCode()
    {
        return $this->macros['code'];
    }

    public function setMacrosCertificate($Certificate = null)
    {
        $this->macros['certificate'] = $Certificate;
    }

    public function hasMacrosCertificate()
    {
        return $this->macros['certificate'] !== null;
    }

    public function getMacrosCertificate()
    {
        return $this->macros['certificate'];
    }

    public function discardMacros()
    {
        $this->macros['has'] = false;
        $this->macros['code'] = $this->macros['certificate'] = null;
    }

    public function setRibbonXMLData($Target = null, $XMLData = null)
    {
        $this->macros['ribbon'] = $Target !== null && $XMLData !== null ? ['target' => $Target, 'data' => $XMLData] : null;
    }

    public function getRibbonXMLData($What = 'all')
    {
        return $What === 'all' ? $this->macros['ribbon'] : ($this->macros['ribbon'][strtolower($What)] ?? null);
    }

    public function setRibbonBinObjects($BinObjectsNames = null, $BinObjectsData = null)
    {
        $this->macros['objects'] = $BinObjectsNames !== null && $BinObjectsData !== null ? ['names' => $BinObjectsNames, 'data' => $BinObjectsData] : null;
    }

    public function getRibbonBinObjects($What = 'all')
    {
        return $What === 'all' ? $this->macros['objects'] : ($this->macros['objects'][strtolower($What)] ?? null);
    }

    public function hasRibbon()
    {
        return $this->macros['ribbon'] !== null;
    }

    public function hasRibbonBinObjects()
    {
        return $this->macros['objects'] !== null;
    }
}
