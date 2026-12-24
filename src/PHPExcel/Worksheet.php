<?php

use SharpExcel\Compat\Book;
use SharpExcel\Compat\Coordinates;
use SharpExcel\Compat\RangeMap;
use SharpExcel\Compat\Revision;

/**
 * Worksheet.
 *
 * Cells, styles, merges and dimensions are written directly to the engine. Objects that are rarely used, such
 * as page setup, comments and pictures, are turned into PHP objects when first requested and written back by
 * sync(); this way `$sheet->getPageSetup()` always returns the same object and changes made to it are not lost.
 *
 * A sheet that has not been added to a workbook yet lives in a workbook of its own in the engine.
 */
class PHPExcel_Worksheet implements PHPExcel_IComparable
{
    use \SharpExcel\Compat\NotSerializable;

    public const BREAK_NONE = 0;
    public const BREAK_ROW = 1;
    public const BREAK_COLUMN = 2;

    public const SHEETSTATE_VISIBLE = 'visible';
    public const SHEETSTATE_HIDDEN = 'hidden';
    public const SHEETSTATE_VERYHIDDEN = 'veryHidden';

    private const INVALID_CHARACTERS = ['*', ':', '/', '\\', '?', '[', ']'];

    /** A cell address that can be passed directly to the engine */
    private const PLAIN = '/^[A-Z]{1,3}[1-9][0-9]{0,6}$/D';

    /** @var int[]|null rightmost column and lowest row where a merge starts; null: has to be recalculated */
    private $mergeCorner;

    /** @var PHPExcel|null */
    private $parent;

    /** @var Book */
    private $book;

    /** @var SharpExcel\Worksheet */
    private $sheet;

    /** @var bool is it among the sheets of parent */
    private $added = false;

    /** @var string|null */
    private $codeName;

    /** @var array<string, object> group of settings → its object ("page", "margins"...) */
    private $settings = [];

    /** @var PHPExcel_Style_Color|null */
    private $tabColor;

    /** @var string|null a state the engine refused (hiding the only visible sheet); tried again when saving */
    private $pendingState;

    /** @var PHPExcel_Worksheet_AutoFilter|null */
    private $autoFilter;

    /** @var array<string, PHPExcel_Comment>|null */
    private $comments;

    /** @var RangeMap|null cell or range → PHPExcel_Cell_DataValidation */
    private $validations;

    /** @var RangeMap|null cell or range → PHPExcel_Style_Conditional[] */
    private $conditionals;

    /** @var array<string, int>|null cell → BREAK_ROW or BREAK_COLUMN */
    private $breaks;

    /** @var array<string, array>|null range → how it is protected (name, ranges, password) */
    private $protectedRanges;

    /** @var ArrayObject|null */
    private $drawings;

    /** @var ArrayObject|null */
    private $charts;

    /**
     * @var array<string, array{0: WeakReference, 1: string}> rich texts, which can be changed after they are
     *     written to a cell
     */
    private $richTexts = [];

    /** @var int|null Revision::$number when they were compared for the last time */
    private $richTextRevision;

    /** @var int number of rich texts from which on the ones nobody uses any more are sorted out */
    private $richTextLimit = 1000;

    public function __construct(?PHPExcel $pParent = null, $pTitle = 'Worksheet')
    {
        $this->parent = $pParent;
        $this->book = Book::create($pParent ? $pParent->book()->style(0) : null);
        $this->sheet = $this->book->native->getSheet(0);
        $this->setTitle($pTitle, false);
    }

    /** @internal */
    public static function wrap(PHPExcel $parent, Book $book, SharpExcel\Worksheet $sheet): self
    {
        $worksheet = (new ReflectionClass(self::class))->newInstanceWithoutConstructor();
        $worksheet->moveTo($parent, $book, $sheet);

        return $worksheet;
    }

    // --- Connection to the engine ----------------------------------------------------------------------

    /** @internal */
    public function native(): SharpExcel\Worksheet
    {
        return $this->sheet;
    }

    /** @internal */
    public function book(): Book
    {
        return $this->book;
    }

    /** @internal */
    public function isAdded(): bool
    {
        return $this->added;
    }

    /** @internal */
    public function moveTo(PHPExcel $parent, Book $book, SharpExcel\Worksheet $sheet): void
    {
        $this->parent = $parent;
        $this->book = $book;
        $this->sheet = $sheet;
        $this->added = true;
        if ($this->richTexts) {
            $book->watch($this);
        }
    }

    /**
     * Creates the engine's copy of the sheet in another workbook.
     *
     * @internal
     */
    public function copyInto(Book $target, int $index, bool $adoptDefaultStyle): SharpExcel\Worksheet
    {
        $this->sync();
        if ($adoptDefaultStyle && !$this->added) {
            // On a sheet that was filled before being added to a workbook, unformatted cells take the default
            // of the workbook it joins.
            $this->book->applyDefaultStyle($target->style(0));
        }

        return $target->native->copySheet($this->sheet, $this->sheet->getTitle(), $index);
    }

    /**
     * Moves the content of a sheet removed from a workbook to a workbook of its own.
     *
     * @internal
     */
    public function detach(): void
    {
        [$this->book, $this->sheet] = $this->book->extract($this->sheet);
        $this->added = false;
        if ($this->richTexts) {
            $this->book->watch($this);
        }
    }

    /**
     * Writes pending changes in PHP objects to the engine.
     *
     * @internal
     */
    public function sync(): void
    {
        foreach ($this->settings as $group => $object) {
            $this->sheet->set($group, $object->export());
        }
        if ($this->tabColor) {
            $this->sheet->set('sheet', ['tabColor' => $this->tabColor->getARGB()]);
        }
        if ($this->pendingState !== null) {
            $this->sheet->set('sheet', ['state' => $this->pendingState]);
            $this->pendingState = null;
        }
        if ($this->autoFilter) {
            $this->sheet->setAutoFilter($this->autoFilter->export());
        }
        $this->writeRichTexts();
        if ($this->comments !== null) {
            foreach (array_diff_key($this->sheet->getComments(), $this->comments) as $coordinate => $unused) {
                $this->sheet->setComment($coordinate, null);
            }
            foreach ($this->comments as $coordinate => $comment) {
                $this->sheet->setComment($coordinate, $comment->export());
            }
        }
        if ($this->validations !== null) {
            $list = [];
            foreach ($this->validations->all() as $ranges => $validation) {
                if ($validation->getType() !== PHPExcel_Cell_DataValidation::TYPE_NONE) {
                    $list[] = ['ranges' => $ranges] + $validation->export();
                }
            }
            $this->sheet->setValidations($list);
        }
        if ($this->conditionals !== null) {
            $list = [];
            foreach ($this->conditionals->all() as $ranges => $rules) {
                $exported = [];
                foreach ($rules as $rule) {
                    if ($rule->getConditionType() !== PHPExcel_Style_Conditional::CONDITION_NONE) {
                        $exported[] = $rule->export();
                    }
                }
                if ($exported) {
                    $list[] = ['ranges' => $ranges, 'rules' => $exported];
                }
            }
            $this->sheet->setConditionals($list);
        }
        if ($this->breaks !== null) {
            $breaks = ['rows' => [], 'columns' => []];
            foreach ($this->breaks as $cell => $kind) {
                [$column, $row] = PHPExcel_Cell::coordinateFromString($cell);
                if ($kind == self::BREAK_ROW) {
                    $breaks['rows'][$row] = (int) $row;
                } elseif ($kind == self::BREAK_COLUMN && $column !== 'A') {
                    $breaks['columns'][$column] = PHPExcel_Cell::columnIndexFromString($column) - 1;
                }
            }
            $this->sheet->set('breaks', array_map('array_values', $breaks));
        }
        if ($this->protectedRanges !== null) {
            $this->sheet->set('protectedRanges', array_values($this->protectedRanges));
        }
        if ($this->drawings) {
            $list = [];
            foreach ($this->drawings as $drawing) {
                $exported = $drawing->export();
                if ($exported) {
                    $list[] = $exported;
                }
            }
            $this->sheet->setDrawings($list);
        }
        if ($this->charts) {
            $list = [];
            foreach ($this->charts as $chart) {
                $list[] = $chart->export();
            }
            $this->sheet->setCharts($list);
        }
    }

    /**
     * Updates the PHP objects with the new state of the engine after rows or columns were inserted or deleted.
     * If the number of objects is unchanged so is their order, and objects held by the caller stay valid.
     */
    private function reload(): void
    {
        $this->mergeCorner = null;
        foreach ($this->settings as $group => $object) {
            $object->import($this->sheet->get($group));
        }
        if ($this->autoFilter) {
            $this->autoFilter->import($this->sheet->getAutoFilter());
        }
        $this->richTexts = [];
        $this->breaks = $this->protectedRanges = null;
        if ($this->comments !== null) {
            $positions = array_keys($this->sheet->getComments());
            $old = array_values($this->comments);
            $this->comments = count($positions) === count($old) ? ($positions ? array_combine($positions, $old) : []) : null;
        }
        if ($this->validations !== null) {
            $current = $this->sheet->getValidations();
            $old = array_values($this->validations->all());
            $same = count($current) === count($old);
            $this->validations = new RangeMap();
            foreach ($current as $i => $values) {
                $validation = $same ? $old[$i] : new PHPExcel_Cell_DataValidation();
                $validation->import($values);
                $this->validations->set($values['ranges'], $validation);
            }
        }
        $this->conditionals = null;
        if ($this->drawings) {
            $current = $this->sheet->getDrawings();
            if (count($current) === count($this->drawings)) {
                foreach (array_values($this->drawings->getArrayCopy()) as $i => $drawing) {
                    $drawing->setCoordinates($current[$i]['cell']);
                }
            } else {
                $this->drawings->exchangeArray($this->wrapDrawings($current));
            }
        }
        if ($this->charts) {
            $current = $this->sheet->getCharts();
            if (count($current) === count($this->charts)) {
                foreach (array_values($this->charts->getArrayCopy()) as $i => $chart) {
                    $chart->import($current[$i]);
                }
            }
        }
    }

    /** Row and column edits: write the objects, change the engine, read back. */
    private function edit(callable $change): self
    {
        $this->sync();
        $change($this->sheet);
        $this->reload();

        return $this;
    }

    /** @return mixed a setting from the "sheet" group */
    private function option(string $name)
    {
        return $this->sheet->get('sheet')[$name];
    }

    private function setOption(string $name, $value): self
    {
        $this->sheet->set('sheet', [$name => $value]);

        return $this;
    }

    /** The PHP object for a group of settings; created when first requested. */
    private function group(string $group, string $class)
    {
        if (!isset($this->settings[$group])) {
            $object = new $class();
            $object->import($this->sheet->get($group));
            $this->settings[$group] = $object;
        }

        return $this->settings[$group];
    }

    // --- Name and state -----------------------------------------------------------------------------------

    public function getParent()
    {
        return $this->parent;
    }

    public function rebindParent(PHPExcel $parent)
    {
        if ($this->parent !== $parent) {
            if ($this->added) {
                $this->parent->removeSheetByIndex($this->parent->getIndex($this));  // the content is preserved with detach()
            }
            $this->parent = $parent;
        }

        return $this;
    }

    public function getTitle()
    {
        return $this->sheet->getTitle();
    }

    /**
     * If the name exists in the workbook a number is appended. Formulas that refer to this sheet are updated in
     * any case.
     */
    public function setTitle($pValue = 'Worksheet', $updateFormulaCellReferences = true)
    {
        $title = (string) $pValue;
        if ($title === $this->sheet->getTitle()) {
            return $this;
        }
        if (str_replace(self::INVALID_CHARACTERS, '', $title) !== $title) {
            throw new PHPExcel_Exception('Invalid character found in sheet title');
        }
        if (PHPExcel_Shared_String::CountCharacters($title) > 31) {
            throw new PHPExcel_Exception('Maximum 31 characters allowed in sheet title.');
        }
        $candidate = $title;
        for ($i = 1; $this->isTitleTaken($candidate); ++$i) {
            $suffix = ' ' . $i;
            $candidate = PHPExcel_Shared_String::Substring($title, 0, 31 - strlen($suffix)) . $suffix;
        }
        $this->sheet->setTitle($candidate, (bool) $updateFormulaCellReferences);

        return $this;
    }

    /** Excel does not distinguish case in sheet names. */
    private function isTitleTaken(string $title): bool
    {
        $books = $this->added || !$this->parent ? [$this->book] : [$this->parent->book(), $this->book];
        foreach ($books as $book) {
            $other = $book->native->findSheet($title);
            if ($other !== null && $other != $this->sheet) {
                return true;
            }
        }

        return false;
    }

    public static function getInvalidCharacters()
    {
        return self::INVALID_CHARACTERS;
    }

    public function getSheetState()
    {
        return $this->pendingState ?? $this->option('state');
    }

    public function setSheetState($value = self::SHEETSTATE_VISIBLE)
    {
        $this->pendingState = null;
        try {
            $this->setOption('state', $value);
        } catch (PHPExcel_Exception $e) {
            // At least one sheet has to stay visible; if another sheet is about to be added, the problem will
            // be gone by the time of saving.
            if (!in_array($value, [self::SHEETSTATE_HIDDEN, self::SHEETSTATE_VERYHIDDEN], true)) {
                throw $e;
            }
            $this->pendingState = $value;
        }

        return $this;
    }

    public function setCodeName($pValue = null)
    {
        $this->codeName = $pValue === null ? null : (string) $pValue;

        return $this;
    }

    /** Only kept in this object; neither read from nor written to files. */
    public function getCodeName()
    {
        return $this->codeName;
    }

    public function hasCodeName()
    {
        return $this->codeName !== null;
    }

    public function getHashCode()
    {
        return md5(spl_object_id($this) . __CLASS__);
    }

    // --- Cells
    // -------------------------------------------------------------------------------------------------

    /** Can the engine write this value directly (no object, no custom binder)? */
    private static function isDirect($value): bool
    {
        return $value === null || is_scalar($value);
    }

    public function setCellValue($pCoordinate = 'A1', $pValue = null, $returnCell = false)
    {
        $type = PHPExcel_Cell::engineType();
        if ($type !== null && !$returnCell && self::isDirect($pValue) && preg_match(self::PLAIN, (string) $pCoordinate)) {
            $this->sheet->setValue($pCoordinate, $pValue, $type);

            return $this;
        }
        $cell = $this->getCell($pCoordinate);
        $cell->setValue($pValue);

        return $returnCell ? $cell : $this;
    }

    public function setCellValueByColumnAndRow($pColumn = 0, $pRow = 1, $pValue = null, $returnCell = false)
    {
        return $this->setCellValue(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow, $pValue, $returnCell);
    }

    public function setCellValueExplicit($pCoordinate = 'A1', $pValue = null, $pDataType = PHPExcel_Cell_DataType::TYPE_STRING, $returnCell = false)
    {
        $cell = $this->getCell($pCoordinate);
        $cell->setValueExplicit($pValue, $pDataType);

        return $returnCell ? $cell : $this;
    }

    public function setCellValueExplicitByColumnAndRow($pColumn = 0, $pRow = 1, $pValue = null, $pDataType = PHPExcel_Cell_DataType::TYPE_STRING, $returnCell = false)
    {
        return $this->setCellValueExplicit(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow, $pValue, $pDataType, $returnCell);
    }

    /**
     * "B7", "Sheet 2!B7" or a defined name. Unlike in PHPExcel, a cell that is only requested for reading is
     * not created on the sheet.
     */
    public function getCell($pCoordinate = 'A1', $createIfNotExists = true)
    {
        $pCoordinate = (string) $pCoordinate;
        if (preg_match(self::PLAIN, $pCoordinate)) {
            return $createIfNotExists || $this->sheet->hasCell($pCoordinate) ? PHPExcel_Cell::at($this, $pCoordinate) : null;
        }
        [$sheet, $address] = $this->locate($pCoordinate);

        return $sheet->getCell($address, $createIfNotExists);
    }

    public function getCellByColumnAndRow($pColumn = 0, $pRow = 1, $createIfNotExists = true)
    {
        return $this->getCell(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow, $createIfNotExists);
    }

    public function cellExists($pCoordinate = 'A1')
    {
        $pCoordinate = (string) $pCoordinate;
        if (preg_match(self::PLAIN, $pCoordinate)) {
            return $this->sheet->hasCell($pCoordinate);
        }
        try {
            [$sheet, $address] = $this->locate($pCoordinate);
        } catch (PHPExcel_Exception $e) {
            if (preg_match('/^[a-z_\\\\][\w.\\\\]*$/iu', $pCoordinate)) {
                return false;  // there is no such name
            }
            throw $e;
        }

        return $sheet->native()->hasCell($address);
    }

    public function cellExistsByColumnAndRow($pColumn = 0, $pRow = 1)
    {
        return $this->cellExists(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow);
    }

    /**
     * Resolves an address that contains a sheet name or a defined name.
     *
     * @return array{0: PHPExcel_Worksheet, 1: string}
     */
    private function locate(string $coordinate): array
    {
        $sheet = $this;
        if (strpos($coordinate, '!') !== false) {
            [$title, $coordinate] = self::extractSheetTitle($coordinate, true);
            $sheet = $title === $this->getTitle() ? $this : ($this->parent ? $this->parent->getSheetByName($title) : null);
            if (!$sheet) {
                throw new PHPExcel_Exception('Sheet not found for name: ' . $title);
            }
        }
        $address = strtoupper($coordinate);
        if (preg_match('/^([A-Z]{1,3})0*([1-9][0-9]{0,6})$/D', $address, $m)) {
            return [$sheet, $m[1] . $m[2]];
        }
        if (strpbrk($address, ':,') !== false) {
            throw new PHPExcel_Exception('Cell coordinate can not be a range of cells.');
        }
        if (strpos($address, '$') !== false) {
            throw new PHPExcel_Exception('Cell coordinate must not be absolute.');
        }
        $name = $this->parent ? $this->parent->getNamedRange($coordinate, $this) : null;
        $address = $name ? PHPExcel_Cell::splitRange(str_replace('$', '', $name->getRange()))[0][0] : '';
        if (!preg_match(self::PLAIN, $address)) {
            throw new PHPExcel_Exception('Invalid cell coordinate ' . $coordinate);
        }

        return [$name->getWorksheet(), $address];
    }

    /** @internal if rich text written to a cell is changed later, it is written again before anyone reads the cell */
    public function watch(string $coordinate, PHPExcel_RichText $richText): void
    {
        if (count($this->richTexts) >= $this->richTextLimit) {
            $this->richTexts = array_filter($this->richTexts, static function (array $entry): bool {
                return $entry[0]->get() !== null;
            });
            $this->richTextLimit = max(1000, 2 * count($this->richTexts));
        }
        $this->richTexts[$coordinate] = [WeakReference::create($richText), $richText->getHashCode()];
        $this->book->watch($this);
    }

    /** @internal writes the rich text objects that were changed; false if there is none left that could change */
    public function writeRichTexts(): bool
    {
        if ($this->richTextRevision !== Revision::$number) {
            $this->richTextRevision = Revision::$number;
            foreach ($this->richTexts as $coordinate => [$reference, $written]) {
                $richText = $reference->get();
                if (!$richText) {
                    unset($this->richTexts[$coordinate]);
                } elseif ($richText->getHashCode() !== $written && $this->sheet->getType($coordinate) === 'inlineStr') {
                    $this->sheet->setValue($coordinate, $richText->export(), 'inlineStr');
                    $this->richTexts[$coordinate][1] = $richText->getHashCode();
                }
            }
        }

        return $this->richTexts !== [];
    }

    /** @internal */
    public function watchedRichText(string $coordinate): ?PHPExcel_RichText
    {
        return isset($this->richTexts[$coordinate]) ? $this->richTexts[$coordinate][0]->get() : null;
    }

    public function getCellCollection($pSorted = true)
    {
        return $this->sheet->getCells();
    }

    public function sortCellCollection()
    {
        return $this->getCellCollection();
    }

    /** There is no cell cache: cells are in the engine's memory. */
    public function getCellCacheController()
    {
        return null;
    }

    public function disconnectCells()
    {
        $this->book = Book::create();
        $this->sheet = $this->book->native->getSheet(0);
        $this->settings = $this->richTexts = [];
        $this->autoFilter = $this->comments = $this->validations = $this->conditionals = $this->drawings = $this->charts = $this->tabColor = null;
        $this->breaks = $this->protectedRanges = null;
        $this->added = false;
        $this->parent = null;
    }

    public function garbageCollect()
    {
        return $this;
    }

    // --- Dimensions
    // -----------------------------------------------------------------------------------------------

    /** @return int[] last used column and row; like PHPExcel, counts the first cell of merges too */
    private function corner(): array
    {
        if ($this->mergeCorner === null) {
            $this->mergeCorner = [1, 1];
            array_map([$this, 'includeMerge'], $this->sheet->getMerges());
        }
        [, , $column, $row] = $this->sheet->getDimension();

        return [max($column, $this->mergeCorner[0]), max($row, $this->mergeCorner[1])];
    }

    private function includeMerge(string $range): void
    {
        if ($this->mergeCorner !== null && preg_match('/^([A-Z]+)(\d+)/', $range, $m)) {
            $this->mergeCorner = [max($this->mergeCorner[0], PHPExcel_Cell::columnIndexFromString($m[1])), max($this->mergeCorner[1], (int) $m[2])];
        }
    }

    public function getHighestColumn($row = null)
    {
        if ($row === null) {
            return PHPExcel_Cell::stringFromColumnIndex($this->corner()[0] - 1);
        }

        return PHPExcel_Cell::stringFromColumnIndex($this->sheet->getHighestColumn((int) $row) - 1);
    }

    public function getHighestDataColumn($row = null)
    {
        return $this->getHighestColumn($row);
    }

    public function getHighestRow($column = null)
    {
        if ($column === null) {
            return $this->corner()[1];
        }

        return $this->sheet->getHighestRow(PHPExcel_Cell::columnIndexFromString($column));
    }

    public function getHighestDataRow($column = null)
    {
        return $this->getHighestRow($column);
    }

    public function getHighestRowAndColumn()
    {
        return ['row' => $this->getHighestRow(), 'column' => $this->getHighestColumn()];
    }

    public function calculateWorksheetDimension()
    {
        return 'A1:' . $this->getHighestColumn() . $this->getHighestRow();
    }

    public function calculateWorksheetDataDimension()
    {
        return $this->calculateWorksheetDimension();
    }

    public function shrinkRangeToFit($range)
    {
        [$right, $bottom] = $this->corner();
        $blocks = [];
        foreach (explode(' ', strtoupper((string) $range)) as $block) {
            $corners = explode(':', $block);
            foreach ($corners as $i => $corner) {
                if (preg_match('/^([A-Z]{1,3})([0-9]+)$/D', $corner, $m)) {
                    $column = min(PHPExcel_Cell::columnIndexFromString($m[1]), $right);
                    $corners[$i] = PHPExcel_Cell::stringFromColumnIndex($column - 1) . min((int) $m[2], $bottom);
                }
            }
            $blocks[] = implode(':', $corners);
        }

        return implode(' ', $blocks);
    }

    // --- Bulk transfer
    // -----------------------------------------------------------------------------------------------

    public function fromArray($source = null, $nullValue = null, $startCell = 'A1', $strictNullComparison = false)
    {
        if (!is_array($source)) {
            throw new PHPExcel_Exception('Parameter $source should be an array.');
        }
        $type = PHPExcel_Cell::engineType();
        if ($type !== null) {
            // Objects (dates, rich text) come back from the engine and are written one by one.
            foreach ($this->sheet->fromArray($source, strtoupper((string) $startCell), $nullValue, (bool) $strictNullComparison, $type) as [$coordinate, $value]) {
                $this->getCell($coordinate)->setValue($value);
            }

            return $this;
        }
        if (!is_array(end($source))) {
            $source = [$source];
        }
        [$column, $row] = PHPExcel_Cell::coordinateFromString(strtoupper((string) $startCell));
        $first = PHPExcel_Cell::columnIndexFromString($column) - 1;
        foreach ($source as $values) {
            $index = $first;
            foreach ($values as $value) {
                if ($strictNullComparison ? $value !== $nullValue : $value != $nullValue) {
                    $this->getCellByColumnAndRow($index, $row)->setValue($value);
                }
                ++$index;
            }
            ++$row;
        }

        return $this;
    }

    public function rangeToArray($pRange = 'A1', $nullValue = null, $calculateFormulas = true, $formatData = true, $returnCellRef = false)
    {
        $this->book->prepared();

        return $this->sheet->toArray(strtoupper(str_replace('$', '', (string) $pRange)), $nullValue, (bool) $calculateFormulas, (bool) $formatData, (bool) $returnCellRef);
    }

    public function namedRangeToArray($pNamedRange = '', $nullValue = null, $calculateFormulas = true, $formatData = true, $returnCellRef = false)
    {
        $name = $this->parent ? $this->parent->getNamedRange($pNamedRange, $this) : null;
        if (!$name) {
            throw new PHPExcel_Exception('Named Range ' . $pNamedRange . ' does not exist.');
        }

        return $name->getWorksheet()->rangeToArray($name->getRange(), $nullValue, $calculateFormulas, $formatData, $returnCellRef);
    }

    public function toArray($nullValue = null, $calculateFormulas = true, $formatData = true, $returnCellRef = false)
    {
        return $this->rangeToArray($this->calculateWorksheetDimension(), $nullValue, $calculateFormulas, $formatData, $returnCellRef);
    }

    public function getRowIterator($startRow = 1, $endRow = null)
    {
        return new PHPExcel_Worksheet_RowIterator($this, $startRow, $endRow);
    }

    public function getColumnIterator($startColumn = 'A', $endColumn = null)
    {
        return new PHPExcel_Worksheet_ColumnIterator($this, $startColumn, $endColumn);
    }

    // --- Styles
    // ----------------------------------------------------------------------------------------------------------

    /** "A1", "A1:C5", "A:C", "1:3", "A" (the whole column) or ranges separated by commas. */
    public function getStyle($pCellCoordinate = 'A1')
    {
        return PHPExcel_Style::ofRange($this, Coordinates::normalizeRanges((string) $pCellCoordinate));
    }

    public function getStyleByColumnAndRow($pColumn = 0, $pRow = 1, $pColumn2 = null, $pRow2 = null)
    {
        $range = PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow;
        if ($pColumn2 !== null && $pRow2 !== null) {
            $range .= ':' . PHPExcel_Cell::stringFromColumnIndex($pColumn2) . $pRow2;
        }

        return $this->getStyle($range);
    }

    public function getStyles()
    {
        return [];
    }

    public function getDefaultStyle()
    {
        return PHPExcel_Style::ofDefault($this->added ? $this->parent->book() : $this->book);
    }

    public function setDefaultStyle(PHPExcel_Style $pValue)
    {
        $this->getDefaultStyle()->applyFromArray($pValue->export());

        return $this;
    }

    public function setSharedStyle(?PHPExcel_Style $pSharedCellStyle = null, $pRange = '')
    {
        return $this->duplicateStyle($pSharedCellStyle, $pRange);
    }

    public function duplicateStyle(?PHPExcel_Style $pCellStyle = null, $pRange = '')
    {
        if ($pCellStyle === null) {
            throw new PHPExcel_Exception('No style was given.');
        }
        $range = Coordinates::normalizeRanges((string) $pRange);
        // Every cell gets the whole style; borders apply to the cells, not to the outline of the range.
        $this->sheet->setStyleIndex($range, $pCellStyle->indexIn($this->book) ?? $this->book->addStyle($pCellStyle->export()));

        return $this;
    }

    public function duplicateStyleArray($pStyles = null, $pRange = '', $pAdvanced = true)
    {
        $this->getStyle($pRange)->applyFromArray($pStyles, $pAdvanced);

        return $this;
    }

    // --- Conditional formats
    // ------------------------------------------------------------------------------------------------

    private function conditionals(): RangeMap
    {
        if (!$this->conditionals) {
            $this->conditionals = new RangeMap();
            foreach ($this->sheet->getConditionals() as $format) {
                $rules = $this->conditionals->all()[$format['ranges']] ?? [];
                foreach ($format['rules'] as $values) {
                    $rules[] = $rule = new PHPExcel_Style_Conditional();
                    $rule->import($values);
                }
                $this->conditionals->set($format['ranges'], $rules);
            }
        }

        return $this->conditionals;
    }

    /** @return array<string, PHPExcel_Style_Conditional[]> cell or range → rules */
    public function getConditionalStylesCollection()
    {
        return $this->conditionals()->all();
    }

    public function getConditionalStyles($pCoordinate = 'A1')
    {
        return $this->conditionals()->find((string) $pCoordinate) ?? [];
    }

    public function conditionalStylesExists($pCoordinate = 'A1')
    {
        return $this->conditionals()->find((string) $pCoordinate) !== null;
    }

    public function setConditionalStyles($pCoordinate, $pValue)
    {
        $this->conditionals()->set((string) $pCoordinate, (array) $pValue);

        return $this;
    }

    public function removeConditionalStyles($pCoordinate = 'A1')
    {
        $this->conditionals()->remove((string) $pCoordinate);

        return $this;
    }

    public function duplicateConditionalStyle(?array $pCellStyle = null, $pRange = '')
    {
        foreach ((array) $pCellStyle as $rule) {
            if (!$rule instanceof PHPExcel_Style_Conditional) {
                throw new PHPExcel_Exception('Style is not a conditional style');
            }
        }

        return $this->setConditionalStyles($pRange, $pCellStyle);
    }

    // --- Rows and columns
    // -------------------------------------------------------------------------------------------------------

    public function getRowDimension($pRow = 1, $create = true)
    {
        if (!$create && !isset($this->sheet->getRows()[(int) $pRow])) {
            return null;
        }

        return PHPExcel_Worksheet_RowDimension::of($this, (int) $pRow);
    }

    /** @return PHPExcel_Worksheet_RowDimension[] row number → its properties */
    public function getRowDimensions()
    {
        $rows = [];
        foreach ($this->sheet->getRows() as $row => $unused) {
            $rows[$row] = PHPExcel_Worksheet_RowDimension::of($this, $row);
        }

        return $rows;
    }

    public function getDefaultRowDimension()
    {
        return PHPExcel_Worksheet_RowDimension::of($this, null);
    }

    public function getColumnDimension($pColumn = 'A', $create = true)
    {
        $index = PHPExcel_Cell::columnIndexFromString($pColumn);
        if (!$create && !isset($this->sheet->getColumns()[$index])) {
            return null;
        }

        return PHPExcel_Worksheet_ColumnDimension::of($this, $index);
    }

    public function getColumnDimensionByColumn($pColumn = 0)
    {
        return $this->getColumnDimension(PHPExcel_Cell::stringFromColumnIndex($pColumn));
    }

    /** @return PHPExcel_Worksheet_ColumnDimension[] column letter → its properties */
    public function getColumnDimensions()
    {
        $columns = [];
        foreach ($this->sheet->getColumns() as $index => $unused) {
            $columns[PHPExcel_Cell::stringFromColumnIndex($index - 1)] = PHPExcel_Worksheet_ColumnDimension::of($this, $index);
        }

        return $columns;
    }

    public function getDefaultColumnDimension()
    {
        return PHPExcel_Worksheet_ColumnDimension::of($this, null);
    }

    public function refreshColumnDimensions()
    {
        return $this;
    }

    public function refreshRowDimensions()
    {
        return $this;
    }

    /** Calculates the width of autoSize columns; the writers do this themselves. */
    public function calculateColumnWidths($calculateMergeCells = false)
    {
        $this->sheet->calculateColumnWidths();

        return $this;
    }

    public function insertNewRowBefore($pBefore = 1, $pNumRows = 1)
    {
        [$pBefore, $pNumRows] = [(int) $pBefore, (int) $pNumRows];
        if ($pBefore < 1) {
            throw new PHPExcel_Exception('Rows can only be inserted before at least row 1.');
        }
        if ($pNumRows < 1) {
            return $this;
        }

        return $this->edit(static function (SharpExcel\Worksheet $sheet) use ($pBefore, $pNumRows) {
            $sheet->insertRows($pBefore, $pNumRows);
            if ($pBefore > 1) {
                // New rows take the formatting of the one above.
                foreach ($sheet->getCells($pBefore - 1) as $coordinate) {
                    $column = rtrim($coordinate, '0123456789');
                    $sheet->setStyleIndex($column . $pBefore . ':' . $column . ($pBefore + $pNumRows - 1), $sheet->getStyleIndex($coordinate));
                }
            }
        });
    }

    public function insertNewColumnBefore($pBefore = 'A', $pNumCols = 1)
    {
        if (is_numeric($pBefore)) {
            throw new PHPExcel_Exception('Column references should not be numeric.');
        }

        return $this->insertNewColumnBeforeByIndex(PHPExcel_Cell::columnIndexFromString($pBefore) - 1, $pNumCols);
    }

    public function insertNewColumnBeforeByIndex($pBefore = 0, $pNumCols = 1)
    {
        [$pBefore, $pNumCols] = [(int) $pBefore, (int) $pNumCols];
        if ($pBefore < 0) {
            throw new PHPExcel_Exception('Columns can only be inserted before at least column A (0).');
        }
        if ($pNumCols < 1) {
            return $this;
        }

        return $this->edit(static function (SharpExcel\Worksheet $sheet) use ($pBefore, $pNumCols) {
            $sheet->insertColumns($pBefore + 1, $pNumCols);
            if ($pBefore > 0) {
                // New columns take the formatting of the one to the left; as in PHPExcel, their width stays at
                // the default.
                for ($column = $pBefore + 1; $column <= $pBefore + $pNumCols; ++$column) {
                    $sheet->setColumn($column, ['width' => -1]);
                }
                $first = PHPExcel_Cell::stringFromColumnIndex($pBefore);
                $last = PHPExcel_Cell::stringFromColumnIndex($pBefore + $pNumCols - 1);
                foreach ($sheet->getCells(0, $pBefore) as $coordinate) {
                    $row = ltrim($coordinate, 'A..Z');
                    $sheet->setStyleIndex($first . $row . ':' . $last . $row, $sheet->getStyleIndex($coordinate));
                }
            }
        });
    }

    public function removeRow($pRow = 1, $pNumRows = 1)
    {
        [$pRow, $pNumRows] = [(int) $pRow, (int) $pNumRows];
        if ($pRow < 1) {
            throw new PHPExcel_Exception('Rows to be deleted should at least start from row 1.');
        }
        if ($pNumRows < 1) {
            return $this;
        }

        return $this->edit(static function (SharpExcel\Worksheet $sheet) use ($pRow, $pNumRows) {
            $sheet->removeRows($pRow, $pNumRows);
        });
    }

    public function removeColumn($pColumn = 'A', $pNumCols = 1)
    {
        if (is_numeric($pColumn)) {
            throw new PHPExcel_Exception('Column references should not be numeric.');
        }

        return $this->removeColumnByIndex(PHPExcel_Cell::columnIndexFromString($pColumn) - 1, $pNumCols);
    }

    public function removeColumnByIndex($pColumn = 0, $pNumCols = 1)
    {
        [$pColumn, $pNumCols] = [(int) $pColumn, (int) $pNumCols];
        if ($pColumn < 0) {
            throw new PHPExcel_Exception('Columns to be deleted should at least start from column 0');
        }
        if ($pNumCols < 1) {
            return $this;
        }

        return $this->edit(static function (SharpExcel\Worksheet $sheet) use ($pColumn, $pNumCols) {
            $sheet->removeColumns($pColumn + 1, $pNumCols);
        });
    }

    // --- Merges, protection, page breaks
    // ---------------------------------------------------------------------------------------------

    public function mergeCells($pRange = 'A1:A1')
    {
        $range = strtoupper(str_replace('$', '', (string) $pRange));
        if (strpos($range, ':') === false) {
            throw new PHPExcel_Exception('Merge must be set on a range of cells.');
        }
        $this->sheet->merge($range);
        $this->includeMerge($range);

        return $this;
    }

    public function mergeCellsByColumnAndRow($pColumn1 = 0, $pRow1 = 1, $pColumn2 = 0, $pRow2 = 1)
    {
        return $this->mergeCells(Coordinates::block($pColumn1, $pRow1, $pColumn2, $pRow2));
    }

    public function unmergeCells($pRange = 'A1:A1')
    {
        $range = strtoupper(str_replace('$', '', (string) $pRange));
        if (strpos($range, ':') === false) {
            throw new PHPExcel_Exception('Merge can only be removed from a range of cells.');
        }
        $corner = strstr($range, ':', true);
        if (!preg_match(self::PLAIN, $corner) || $this->sheet->getMerge($corner) !== $range) {
            throw new PHPExcel_Exception('Cell range ' . $range . ' not known as merged.');
        }
        $this->sheet->unmerge($range);
        $this->mergeCorner = null;

        return $this;
    }

    public function unmergeCellsByColumnAndRow($pColumn1 = 0, $pRow1 = 1, $pColumn2 = 0, $pRow2 = 1)
    {
        return $this->unmergeCells(Coordinates::block($pColumn1, $pRow1, $pColumn2, $pRow2));
    }

    /** @return array<string, string> range → range */
    public function getMergeCells()
    {
        $merges = $this->sheet->getMerges();

        return $merges ? array_combine($merges, $merges) : [];
    }

    public function setMergeCells($pValue = [])
    {
        foreach ($this->sheet->getMerges() as $range) {
            $this->sheet->unmerge($range);
        }
        foreach ($pValue as $range) {
            $this->mergeCells($range);
        }

        return $this;
    }

    private function protectedRanges(): array
    {
        return $this->protectedRanges ?? $this->protectedRanges = array_column($this->sheet->get('protectedRanges'), null, 'ranges');
    }

    /** A range that can be edited with a password while sheet protection is on. */
    public function protectCells($pRange = 'A1', $pPassword = '', $pAlreadyHashed = false)
    {
        $range = Coordinates::normalizeRanges((string) $pRange);
        $this->protectedRanges();
        $this->protectedRanges[$range] = [
            'name' => 'p' . md5($range),
            'ranges' => $range,
            'password' => PHPExcel_Shared_PasswordHasher::stored($pPassword, $pAlreadyHashed),
        ];

        return $this;
    }

    public function protectCellsByColumnAndRow($pColumn1 = 0, $pRow1 = 1, $pColumn2 = 0, $pRow2 = 1, $pPassword = '', $pAlreadyHashed = false)
    {
        return $this->protectCells(Coordinates::block($pColumn1, $pRow1, $pColumn2, $pRow2), $pPassword, $pAlreadyHashed);
    }

    public function unprotectCells($pRange = 'A1')
    {
        $range = Coordinates::normalizeRanges((string) $pRange);
        if (!isset($this->protectedRanges()[$range])) {
            throw new PHPExcel_Exception('Cell range ' . $range . ' not known as protected.');
        }
        unset($this->protectedRanges[$range]);

        return $this;
    }

    public function unprotectCellsByColumnAndRow($pColumn1 = 0, $pRow1 = 1, $pColumn2 = 0, $pRow2 = 1, $pPassword = '', $pAlreadyHashed = false)
    {
        return $this->unprotectCells(Coordinates::block($pColumn1, $pRow1, $pColumn2, $pRow2));
    }

    /** @return array<string, string> range → password hash */
    public function getProtectedCells()
    {
        return array_column($this->protectedRanges(), 'password', 'ranges');
    }

    /** BREAK_ROW puts a page break below the cell, BREAK_COLUMN to its left. */
    public function setBreak($pCell = 'A1', $pBreak = self::BREAK_NONE)
    {
        $cell = Coordinates::cell((string) $pCell);
        if ($cell === '') {
            throw new PHPExcel_Exception('No cell coordinate specified.');
        }
        PHPExcel_Cell::coordinateFromString($cell);
        $this->sheet->hasCell($cell);  // The engine checks whether the sheet reaches that far.
        $this->getBreaks();
        if ($pBreak == self::BREAK_NONE) {
            unset($this->breaks[$cell]);
        } else {
            $this->breaks[$cell] = $pBreak;
        }

        return $this;
    }

    public function setBreakByColumnAndRow($pColumn = 0, $pRow = 1, $pBreak = self::BREAK_NONE)
    {
        return $this->setBreak(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow, $pBreak);
    }

    /** @return array<string, int> cell → BREAK_ROW or BREAK_COLUMN */
    public function getBreaks()
    {
        if ($this->breaks === null) {
            $this->breaks = [];
            $breaks = $this->sheet->get('breaks');
            foreach ($breaks['rows'] as $row) {
                $this->breaks['A' . $row] = self::BREAK_ROW;
            }
            foreach ($breaks['columns'] as $column) {
                $this->breaks[PHPExcel_Cell::stringFromColumnIndex($column) . '1'] = self::BREAK_COLUMN;
            }
        }

        return $this->breaks;
    }

    // --- View
    // -------------------------------------------------------------------------------------------------------------------------

    public function getFreezePane()
    {
        return $this->option('freezePane');
    }

    public function freezePane($pCell = '')
    {
        $cell = strtoupper((string) $pCell);
        if (strpbrk($cell, ':,') !== false) {
            throw new PHPExcel_Exception('Freeze pane can not be set on a range of cells.');
        }

        return $this->setOption('freezePane', $cell);
    }

    public function freezePaneByColumnAndRow($pColumn = 0, $pRow = 1)
    {
        return $this->freezePane(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow);
    }

    public function unfreezePane()
    {
        return $this->freezePane('');
    }

    public function getShowGridlines()
    {
        return $this->option('showGridlines');
    }

    public function setShowGridlines($pValue = false)
    {
        return $this->setOption('showGridlines', (bool) $pValue);
    }

    public function getPrintGridlines()
    {
        return $this->getPageSetup()->export()['printGridlines'];
    }

    public function setPrintGridlines($pValue = false)
    {
        $this->getPageSetup()->import(['printGridlines' => (bool) $pValue]);

        return $this;
    }

    public function getShowRowColHeaders()
    {
        return $this->option('showHeadings');
    }

    public function setShowRowColHeaders($pValue = false)
    {
        return $this->setOption('showHeadings', (bool) $pValue);
    }

    public function getShowSummaryBelow()
    {
        return $this->option('summaryBelow');
    }

    public function setShowSummaryBelow($pValue = true)
    {
        return $this->setOption('summaryBelow', (bool) $pValue);
    }

    public function getShowSummaryRight()
    {
        return $this->option('summaryRight');
    }

    public function setShowSummaryRight($pValue = true)
    {
        return $this->setOption('summaryRight', (bool) $pValue);
    }

    public function getRightToLeft()
    {
        return $this->option('rightToLeft');
    }

    public function setRightToLeft($value = false)
    {
        return $this->setOption('rightToLeft', (bool) $value);
    }

    public function getTabColor()
    {
        if (!$this->tabColor) {
            $this->tabColor = new PHPExcel_Style_Color($this->option('tabColor') ?? PHPExcel_Style_Color::COLOR_BLACK);
        }

        return $this->tabColor;
    }

    public function resetTabColor()
    {
        $this->tabColor = null;

        return $this->setOption('tabColor', null);
    }

    public function isTabColorSet()
    {
        return $this->tabColor !== null || $this->option('tabColor') !== null;
    }

    public function getSelectedCells()
    {
        return $this->option('selection');
    }

    public function getSelectedCell()
    {
        return $this->getSelectedCells();
    }

    public function getActiveCell()
    {
        return explode(':', $this->getSelectedCells())[0];
    }

    public function setSelectedCells($pCoordinate = 'A1')
    {
        return $this->setOption('selection', explode(' ', Coordinates::normalizeRanges((string) $pCoordinate))[0]);
    }

    public function setSelectedCell($pCoordinate = 'A1')
    {
        return $this->setSelectedCells($pCoordinate);
    }

    public function setSelectedCellByColumnAndRow($pColumn = 0, $pRow = 1)
    {
        return $this->setSelectedCells(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow);
    }

    // --- Settings objects
    // ----------------------------------------------------------------------------------------------------------------

    public function getPageSetup()
    {
        return $this->group('page', PHPExcel_Worksheet_PageSetup::class);
    }

    public function setPageSetup(PHPExcel_Worksheet_PageSetup $pValue)
    {
        $this->settings['page'] = $pValue;

        return $this;
    }

    public function getPageMargins()
    {
        return $this->group('margins', PHPExcel_Worksheet_PageMargins::class);
    }

    public function setPageMargins(PHPExcel_Worksheet_PageMargins $pValue)
    {
        $this->settings['margins'] = $pValue;

        return $this;
    }

    public function getHeaderFooter()
    {
        return $this->group('headerFooter', PHPExcel_Worksheet_HeaderFooter::class);
    }

    public function setHeaderFooter(PHPExcel_Worksheet_HeaderFooter $pValue)
    {
        $this->settings['headerFooter'] = $pValue;

        return $this;
    }

    public function getSheetView()
    {
        return $this->group('sheet', PHPExcel_Worksheet_SheetView::class);
    }

    public function setSheetView(PHPExcel_Worksheet_SheetView $pValue)
    {
        $this->settings['sheet'] = $pValue;

        return $this;
    }

    public function getProtection()
    {
        if (!isset($this->settings['protection']) && !$this->sheet->get('protection')['sheet']) {
            // If protection was never turned on, PHPExcel's defaults apply: setSheet(true) alone only locks the
            // content of cells; other operations are forbidden separately with calls such as setSort(true).
            $this->settings['protection'] = new PHPExcel_Worksheet_Protection();
        }

        return $this->group('protection', PHPExcel_Worksheet_Protection::class);
    }

    public function setProtection(PHPExcel_Worksheet_Protection $pValue)
    {
        $this->settings['protection'] = $pValue;

        return $this;
    }

    // --- AutoFilter
    // -----------------------------------------------------------------------------------------------------------------------------

    public function getAutoFilter()
    {
        if (!$this->autoFilter) {
            $this->autoFilter = new PHPExcel_Worksheet_AutoFilter('', $this);
            $this->autoFilter->import($this->sheet->getAutoFilter());
        }

        return $this->autoFilter;
    }

    /** @param PHPExcel_Worksheet_AutoFilter|string $pValue */
    public function setAutoFilter($pValue)
    {
        if ($pValue instanceof PHPExcel_Worksheet_AutoFilter) {
            $pValue->setParent($this);
            $this->autoFilter = $pValue;
        } elseif (is_string($pValue)) {
            $this->getAutoFilter()->setRange($pValue);
        }

        return $this;
    }

    public function setAutoFilterByColumnAndRow($pColumn1 = 0, $pRow1 = 1, $pColumn2 = 0, $pRow2 = 1)
    {
        return $this->setAutoFilter(Coordinates::block($pColumn1, $pRow1, $pColumn2, $pRow2));
    }

    public function removeAutoFilter()
    {
        $this->getAutoFilter()->setRange('');

        return $this;
    }

    // --- Comments, hyperlinks, validation
    // -----------------------------------------------------------------------------------------------------------

    /** @return array<string, PHPExcel_Comment> cell → comment */
    public function getComments()
    {
        if ($this->comments === null) {
            $this->comments = [];
            foreach ($this->sheet->getComments() as $coordinate => $values) {
                $this->comments[$coordinate] = $comment = new PHPExcel_Comment();
                $comment->import($values);
            }
        }

        return $this->comments;
    }

    public function setComments($pValue = [])
    {
        $this->comments = $pValue;

        return $this;
    }

    public function getComment($pCellCoordinate = 'A1')
    {
        $coordinate = strtoupper((string) $pCellCoordinate);
        if (strpbrk($coordinate, ':,') !== false) {
            throw new PHPExcel_Exception('Cell coordinate string can not be a range of cells.');
        }
        if (strpos($coordinate, '$') !== false) {
            throw new PHPExcel_Exception('Cell coordinate string must not be absolute.');
        }
        if ($coordinate === '') {
            throw new PHPExcel_Exception('Cell coordinate can not be zero-length string.');
        }
        $this->getComments();

        return $this->comments[$coordinate] ?? $this->comments[$coordinate] = new PHPExcel_Comment();
    }

    public function getCommentByColumnAndRow($pColumn = 0, $pRow = 1)
    {
        return $this->getComment(PHPExcel_Cell::stringFromColumnIndex($pColumn) . $pRow);
    }

    public function getHyperlink($pCellCoordinate = 'A1')
    {
        return PHPExcel_Cell_Hyperlink::of($this, Coordinates::cell((string) $pCellCoordinate));
    }

    /** null removes the hyperlink. */
    public function setHyperlink($pCellCoordinate = 'A1', ?PHPExcel_Cell_Hyperlink $pHyperlink = null)
    {
        $this->sheet->setHyperlink(
            Coordinates::cell((string) $pCellCoordinate),
            $pHyperlink ? (string) $pHyperlink->getUrl() : '',
            $pHyperlink ? (string) $pHyperlink->getTooltip() : ''
        );

        return $this;
    }

    public function hyperlinkExists($pCoordinate = 'A1')
    {
        return $this->sheet->getHyperlink(Coordinates::cell((string) $pCoordinate)) !== null;
    }

    /** @return array<string, PHPExcel_Cell_Hyperlink> cell → hyperlink */
    public function getHyperlinkCollection()
    {
        $links = [];
        foreach ($this->sheet->getHyperlinks() as $coordinate => $unused) {
            $links[$coordinate] = PHPExcel_Cell_Hyperlink::of($this, $coordinate);
        }

        return $links;
    }

    private function validations(): RangeMap
    {
        if (!$this->validations) {
            $this->validations = new RangeMap();
            foreach ($this->sheet->getValidations() as $values) {
                $validation = new PHPExcel_Cell_DataValidation();
                $validation->import($values);
                $this->validations->set($values['ranges'], $validation);
            }
        }

        return $this->validations;
    }

    /** If a rule read from a file belongs to a range, every cell in the range returns the same object. */
    public function getDataValidation($pCellCoordinate = 'A1')
    {
        $validation = $this->validations()->find((string) $pCellCoordinate);
        if (!$validation) {
            $validation = new PHPExcel_Cell_DataValidation();
            $this->validations->set((string) $pCellCoordinate, $validation);
        }

        return $validation;
    }

    public function setDataValidation($pCellCoordinate = 'A1', ?PHPExcel_Cell_DataValidation $pDataValidation = null)
    {
        if ($pDataValidation) {
            $this->validations()->set((string) $pCellCoordinate, $pDataValidation);
        } else {
            $this->validations()->remove((string) $pCellCoordinate);
        }

        return $this;
    }

    public function dataValidationExists($pCoordinate = 'A1')
    {
        return $this->validations()->find((string) $pCoordinate) !== null;
    }

    /** @return array<string, PHPExcel_Cell_DataValidation> cell or range → rule */
    public function getDataValidationCollection()
    {
        return $this->validations()->all();
    }

    // --- Pictures and charts
    // -----------------------------------------------------------------------------------------------------------------------------

    /** @return ArrayObject list of PHPExcel_Worksheet_BaseDrawing */
    public function getDrawingCollection()
    {
        if (!$this->drawings) {
            $this->drawings = new ArrayObject($this->wrapDrawings($this->sheet->getDrawings()));
        }

        return $this->drawings;
    }

    private function wrapDrawings(array $list): array
    {
        return array_map(function (array $values) {
            return PHPExcel_Worksheet_Drawing::wrap($this, $values);
        }, $list);
    }

    /** @return ArrayObject list of PHPExcel_Chart */
    public function getChartCollection()
    {
        if (!$this->charts) {
            $this->charts = new ArrayObject();
            foreach ($this->sheet->getCharts() as $values) {
                $chart = PHPExcel_Chart::wrap($values);
                $chart->setWorksheet($this);
                $this->charts[] = $chart;
            }
        }

        return $this->charts;
    }

    public function addChart(?PHPExcel_Chart $pChart = null, $iChartIndex = null)
    {
        if ($pChart === null) {
            throw new PHPExcel_Exception('No chart was given.');
        }
        $pChart->setWorksheet($this);
        $charts = $this->getChartCollection()->getArrayCopy();
        array_splice($charts, $iChartIndex === null ? count($charts) : (int) $iChartIndex, 0, [$pChart]);
        $this->charts->exchangeArray($charts);

        return $pChart;
    }

    public function getChartCount()
    {
        return count($this->getChartCollection());
    }

    public function getChartByIndex($index = null)
    {
        $charts = array_values($this->getChartCollection()->getArrayCopy());
        if (!$charts) {
            return false;
        }

        return $charts[$index ?? count($charts) - 1] ?? false;
    }

    public function getChartNames()
    {
        $names = [];
        foreach ($this->getChartCollection() as $chart) {
            $names[] = $chart->getName();
        }

        return $names;
    }

    public function getChartByName($chartName = '')
    {
        foreach ($this->getChartCollection() as $chart) {
            if ($chart->getName() === $chartName) {
                return $chart;
            }
        }

        return false;
    }

    // --- Other
    // ----------------------------------------------------------------------------------------------------------------------------------------------

    /** "Sheet 2!A1" → "A1"; ["Sheet 2", "A1"] if $returnRange is given. */
    public static function extractSheetTitle($pRange, $returnRange = false)
    {
        $pRange = (string) $pRange;
        $separator = strrpos($pRange, '!');
        if ($separator === false) {
            return $returnRange ? ['', $pRange] : '';
        }
        $title = substr($pRange, 0, $separator);
        if (strlen($title) > 1 && $title[0] === "'" && substr($title, -1) === "'") {
            $title = str_replace("''", "'", substr($title, 1, -1));
        }
        $range = substr($pRange, $separator + 1);

        return $returnRange ? [$title, $range] : $range;
    }

    /** A copy of the sheet that has not been added to a workbook. */
    public function copy()
    {
        return clone $this;
    }

    public function __clone()
    {
        // $this is the new object now; the source sheet in the engine is the same for both.
        $this->sync();
        [$this->book, $this->sheet] = $this->book->extract($this->sheet);
        $this->added = false;
        $this->settings = $this->richTexts = [];
        $this->tabColor = $this->autoFilter = $this->comments = $this->validations = $this->conditionals = $this->drawings = $this->charts = null;
        $this->breaks = $this->protectedRanges = null;
    }
}
