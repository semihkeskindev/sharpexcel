<?php

/**
 * PHP interface of the SharpExcel extension. The arginfo files are generated from this file:
 *   php php-src/build/gen_stub.php sharpexcel.stub.php
 *
 * The extension never touches the file system: files go in and out as byte strings. Cells are given by
 * addresses such as "B7", ranges as "A1:C5" or as lists separated by spaces.
 *
 * @generate-class-entries
 * @generate-legacy-arginfo 70000
 * @undocumentable
 */

namespace SharpExcel {

    /**
     * @var string
     * @cvalue SHARPEXCEL_EXT_VERSION
     */
    const VERSION = UNKNOWN;

    class Exception extends \RuntimeException {}
    class ReaderException extends Exception {}
    class WriterException extends Exception {}
    class CalculationException extends Exception {}
    /** The operation hit the memory_limit. A workbook left half finished must not be used. */
    class MemoryException extends Exception {}

    /** Memory held by the C++ side of the extension (bytes); not included in memory_get_usage(). */
    function memory_usage(): int {}

    /**
     * @strict-properties
     * @not-serializable
     */
    final class Workbook
    {
        public function __construct() {}

        /**
         * Changes the exception classes that this workbook and its sheets throw.
         *
         * @param array $classes "general", "reader", "writer", "calculation", "memory" => name of a class
         *     derived from SharpExcel\Exception
         */
        public function setExceptionClasses(array $classes): void {}

        /**
         * @param array $options dataOnly, emptyCells, sheets, filter, maxExpandedSize; csv: delimiter,
         *     enclosure, encoding,
         *                       locale, convert (true: numbers and booleans, "data": numbers only, false:
         *                       everything is text)
         */
        public static function fromString(string $data, string $format = "", array $options = []): Workbook {}

        /**
         * @param array $options calculate; csv: locale (the layout an Excel in that language expects), delimiter,
         *     enclosure, encloseAll, separatorLine, lineEnding, bom, encoding, decimalSeparator, formatted,
         *     escapeFormulas; csv, html: sheet; html: fragment
         */
        public function toString(string $format, array $options = []): string {}

        /** "Xlsx", "Xls", "Ods", "Csv", "Html", or "" if not recognized. */
        public static function identify(string $data): string {}

        /** Sheet names, without reading the cells. */
        public static function sheetNames(string $data, string $format = ""): array {}

        public function getSheetCount(): int {}
        public function getSheet(int $index): Worksheet {}
        public function findSheet(string $title): ?Worksheet {}
        public function createSheet(string $title = "", int $index = -1): Worksheet {}
        /** Can copy a sheet of another workbook too. */
        public function copySheet(Worksheet $source, string $title = "", int $index = -1): Worksheet {}
        public function removeSheet(int $index): void {}
        public function moveSheet(int $from, int $to): void {}
        public function getActiveSheetIndex(): int {}
        public function setActiveSheetIndex(int $index): void {}

        /** Defined names: [["name", "formula", "scope" (sheet index or null), "hidden", "comment"], ...] */
        public function getNames(): array {}
        /** One of them, or null; a name that is only valid on the sheet $scope comes before a global one. */
        public function getName(string $name, ?Worksheet $scope = null): ?array {}
        public function setName(string $name, string $formula, ?Worksheet $scope = null, bool $hidden = false, string $comment = ""): void {}
        public function removeName(string $name, ?Worksheet $scope = null): void {}

        /** @param string $group "properties", "security" or "format" */
        public function get(string $group): array {}
        public function set(string $group, array $values): void {}

        public function getDefaultStyle(): array {}
        public function applyDefaultStyle(array $style): void {}
        public function getStyleCount(): int {}
        public function getStyleByIndex(int $index): array {}

        /** @return mixed the result; an array of rows if $asArray */
        public function calculate(string $formula, ?Worksheet $sheet = null, string $cell = "A1", bool $asArray = false) {}
        public function clearCalculationCache(): void {}
        public function registerFunction(string $name, callable $function, int $minArguments = 0, int $maxArguments = -1): void {}

        public static function getFunctionNames(): array {}
        /**
         * Minimum and maximum number of arguments, the second is -1 if unlimited; null if there is no such
         * function.
         */
        public static function getFunctionArguments(string $name): ?array {}
        /**
         * Translates a formula to the notation of an Excel in another language, or from there to English:
         * translateFormula('=SUM(A1,0.5)', 'de') → '=SUMME(A1;0,5)'
         */
        public static function translateFormula(string $formula, string $locale, bool $toEnglish = false): string {}
        /** Locales for translateFormula, "language" and "locale": ["en", "de", "pt-br", ...] */
        public static function getLocales(): array {}
        /** @param mixed $value */
        public static function formatValue($value, string $code, array $options = []): string {}
        public static function isDateFormat(string $code): bool {}
        public static function hashPassword(string $password): string {}
    }

    /**
     * Handle of a sheet in the workbook. If the sheet is deleted, the handle becomes invalid and throws.
     *
     * @strict-properties
     * @not-serializable
     */
    final class Worksheet
    {
        private function __construct() {}

        public function getWorkbook(): Workbook {}
        public function isAttached(): bool {}
        public function getIndex(): int {}
        public function getTitle(): string {}
        public function setTitle(string $title, bool $updateReferences = true): void {}

        // Cells. Types: "s" text, "n" number, "b" boolean, "f" formula, "e" error, "null", "inlineStr" rich
        // text.
        // Rich text is a list of runs: ["text" => ..., "font" => [...] or null].

        /**
         * @param mixed $value
         * @param string $type if empty, derived from the value: "=..." becomes a formula, "12.5" a number,
         *     "007" text;
         *                     "auto" also recognizes dates, percentages and TRUE/FALSE; "data" recognizes
         *                     numbers but never creates formulas
         */
        public function setValue(string $cell, $value, string $type = ""): void {}
        /** @return mixed */
        public function getValue(string $cell) {}
        /** @return mixed */
        public function getCalculatedValue(string $cell) {}
        /** @return mixed the result from the file or of the last calculation */
        public function getCachedValue(string $cell) {}
        /** @param mixed $value */
        public function setCachedValue(string $cell, $value): void {}
        public function getFormattedValue(string $cell): string {}
        public function getType(string $cell): string {}
        public function hasCell(string $cell): bool {}
        public function removeCell(string $cell): void {}
        public function setArrayFormula(string $range, string $formula): void {}
        /** Range of the array formula the cell belongs to, or "". */
        public function getArrayRange(string $cell): string {}

        /** @return array addresses of the non-empty cells; only those in $row or $column if given */
        public function getCells(int $row = 0, int $column = 0): array {}
        /** [first column, first row, last column, last row]; [1, 1, 1, 1] if the sheet is empty */
        public function getDimension(): array {}
        /** Last row with a cell in the column, last column with a cell in the row; 1 if there is none. */
        public function getHighestRow(int $column): int {}
        public function getHighestColumn(int $row): int {}
        /**
         * Elements that are not scalars (objects) are skipped and returned as a list of [address, element].
         *
         * @param mixed $nullValue elements equal to this value are not written
         */
        public function fromArray(array $rows, string $cell = "A1", $nullValue = null, bool $strict = false, string $type = ""): array {}
        /** @param mixed $nullValue value to use for empty cells */
        public function toArray(string $range, $nullValue = null, bool $calculate = true, bool $format = true, bool $cellKeys = false): array {}

        // Style arrays have the format of PHPExcel's applyFromArray.
        public function getStyle(string $cell): array {}
        public function applyStyle(string $ranges, array $style): void {}
        /** Replaces the existing style entirely; properties that are not given return to their defaults. */
        public function setStyle(string $ranges, array $style): void {}
        public function getStyleIndex(string $cell): int {}
        public function setStyleIndex(string $ranges, int $index): void {}

        public function getRows(): array {}
        public function getRow(int $row): array {}
        public function setRow(int $row, array $values): void {}
        public function getColumns(): array {}
        public function getColumn(int $column): array {}
        public function setColumn(int $column, array $values): void {}
        /** Calculates the width of autoSize columns. */
        public function calculateColumnWidths(): void {}

        public function getMerges(): array {}
        /** The merged range that contains the cell, or "". */
        public function getMerge(string $cell): string {}
        public function merge(string $range): void {}
        public function unmerge(string $range): void {}

        /**
         * @param string $group "sheet", "page", "margins", "headerFooter", "protection", "breaks" or
         *     "protectedRanges"
         */
        public function get(string $group): array {}
        public function set(string $group, array $values): void {}

        /** cell => ["url" => ..., "tooltip" => ...] */
        public function getHyperlinks(): array {}
        public function getHyperlink(string $cell): ?array {}
        public function setHyperlink(string $cell, string $url, string $tooltip = ""): void {}
        public function getComments(): array {}
        /** null: deletes the comment. */
        public function setComment(string $cell, ?array $comment): void {}
        public function getValidations(): array {}
        public function setValidations(array $validations): void {}
        public function getConditionals(): array {}
        public function setConditionals(array $conditionals): void {}
        public function getAutoFilter(): ?array {}
        public function setAutoFilter(?array $filter): void {}
        public function applyAutoFilter(): void {}
        public function getDrawings(): array {}
        public function setDrawings(array $drawings): void {}
        public function getCharts(): array {}
        public function setCharts(array $charts): void {}

        public function insertRows(int $before, int $count = 1): void {}
        public function removeRows(int $first, int $count = 1): void {}
        public function insertColumns(int $before, int $count = 1): void {}
        public function removeColumns(int $first, int $count = 1): void {}
    }
}
