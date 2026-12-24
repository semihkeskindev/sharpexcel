<?php

/**
 * SharpExcel eklentisinin PHP arayüzü. arginfo dosyaları buradan üretilir:
 *   php php-src/build/gen_stub.php sharpexcel.stub.php
 *
 * Eklenti dosya sistemine hiç dokunmaz: dosyalar bayt dizisi olarak girer ve çıkar. Hücreler
 * "B7" gibi adreslerle, aralıklar "A1:C5" ya da boşlukla ayrılmış listelerle verilir.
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
    /** İşlem memory_limit sınırına takıldı. Yarıda kalan kitap kullanılmamalıdır. */
    class MemoryException extends Exception {}

    /** Eklentinin C++ tarafında tuttuğu bellek (bayt); memory_get_usage() bunu içermez. */
    function memory_usage(): int {}

    /**
     * @strict-properties
     * @not-serializable
     */
    final class Workbook
    {
        public function __construct() {}

        /**
         * Bu kitabın ve sayfalarının fırlatacağı istisna sınıflarını değiştirir.
         *
         * @param array $classes "general", "reader", "writer", "calculation", "memory" => SharpExcel\Exception'dan türeyen sınıf adı
         */
        public function setExceptionClasses(array $classes): void {}

        /**
         * @param array $options dataOnly, emptyCells, sheets, filter, maxExpandedSize; csv: delimiter, enclosure, encoding,
         *                       locale, convert (true: sayı ve mantıksal değerler, "data": yalnızca sayılar, false: hepsi metin)
         */
        public static function fromString(string $data, string $format = "", array $options = []): Workbook {}

        /** @param array $options calculate; csv: delimiter, enclosure, encloseAll, separatorLine, lineEnding, bom, encoding, decimalSeparator, formatted, escapeFormulas, turkish; csv, html: sheet; html: fragment */
        public function toString(string $format, array $options = []): string {}

        /** "Xlsx", "Xls", "Ods", "Csv", "Html" ya da tanınmıyorsa "". */
        public static function identify(string $data): string {}

        /** Hücreleri okumadan sayfa adları. */
        public static function sheetNames(string $data, string $format = ""): array {}

        public function getSheetCount(): int {}
        public function getSheet(int $index): Worksheet {}
        public function findSheet(string $title): ?Worksheet {}
        public function createSheet(string $title = "", int $index = -1): Worksheet {}
        /** Başka bir kitabın sayfasını da kopyalar. */
        public function copySheet(Worksheet $source, string $title = "", int $index = -1): Worksheet {}
        public function removeSheet(int $index): void {}
        public function moveSheet(int $from, int $to): void {}
        public function getActiveSheetIndex(): int {}
        public function setActiveSheetIndex(int $index): void {}

        /** Tanımlı adlar: [["name", "formula", "scope" (sayfa sırası ya da null), "hidden", "comment"], ...] */
        public function getNames(): array {}
        public function setName(string $name, string $formula, ?Worksheet $scope = null, bool $hidden = false, string $comment = ""): void {}
        public function removeName(string $name, ?Worksheet $scope = null): void {}

        /** @param string $group "properties", "security" ya da "format" */
        public function get(string $group): array {}
        public function set(string $group, array $values): void {}

        public function getDefaultStyle(): array {}
        public function applyDefaultStyle(array $style): void {}
        public function getStyleCount(): int {}
        public function getStyleByIndex(int $index): array {}

        /** @return mixed sonuç; $asArray ise satır satır dizi */
        public function calculate(string $formula, ?Worksheet $sheet = null, string $cell = "A1", bool $asArray = false) {}
        public function clearCalculationCache(): void {}
        public function registerFunction(string $name, callable $function, int $minArguments = 0, int $maxArguments = -1): void {}

        public static function getFunctionNames(): array {}
        /** En az ve en çok argüman sayısı, sınırsızsa ikincisi -1; işlev yoksa null. */
        public static function getFunctionArguments(string $name): ?array {}
        /** Formülü Türkçe Excel yazımına (TOPLA, noktalı virgül) ya da oradan İngilizceye çevirir. */
        public static function translateFormula(string $formula, bool $toTurkish = true): string {}
        /** @param mixed $value */
        public static function formatValue($value, string $code, array $options = []): string {}
        public static function isDateFormat(string $code): bool {}
        public static function hashPassword(string $password): string {}
    }

    /**
     * Kitaptaki bir sayfanın tutamağı. Sayfa silinirse tutamak geçersizleşir ve istisna fırlatır.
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
        public function setTitle(string $title): void {}

        // Hücreler. Türler: "s" metin, "n" sayı, "b" mantıksal, "f" formül, "e" hata, "null", "inlineStr" zengin metin.
        // Zengin metin, ["text" => ..., "font" => [...] ya da null] parçalarının listesidir.

        /**
         * @param mixed $value
         * @param string $type boşsa değerden çıkarılır: "=..." formül, "12.5" sayı, "007" metin olur;
         *                     "auto" tarih, yüzde ve DOĞRU/YANLIŞ da tanır; "data" sayıları tanır ama formül yapmaz
         */
        public function setValue(string $cell, $value, string $type = ""): void {}
        /** @return mixed */
        public function getValue(string $cell) {}
        /** @return mixed */
        public function getCalculatedValue(string $cell) {}
        /** @return mixed dosyadan gelen ya da en son hesaplanan sonuç */
        public function getCachedValue(string $cell) {}
        /** @param mixed $value */
        public function setCachedValue(string $cell, $value): void {}
        public function getFormattedValue(string $cell): string {}
        public function getType(string $cell): string {}
        public function hasCell(string $cell): bool {}
        public function removeCell(string $cell): void {}
        public function setArrayFormula(string $range, string $formula): void {}
        /** Hücrenin ait olduğu dizi formülünün aralığı ya da "". */
        public function getArrayRange(string $cell): string {}

        /** @return array dolu hücrelerin adresleri; $row ya da $column verilirse yalnızca oradakiler */
        public function getCells(int $row = 0, int $column = 0): array {}
        /** [ilk sütun, ilk satır, son sütun, son satır]; sayfa boşsa [1, 1, 1, 1] */
        public function getDimension(): array {}
        /**
         * Skaler olmayan (nesne) öğeler atlanır ve [adres, öğe] listesi olarak geri verilir.
         *
         * @param mixed $nullValue bu değere eşit öğeler yazılmaz
         */
        public function fromArray(array $rows, string $cell = "A1", $nullValue = null, bool $strict = false, string $type = ""): array {}
        /** @param mixed $nullValue boş hücrelerin yerine konacak değer */
        public function toArray(string $range, $nullValue = null, bool $calculate = true, bool $format = true, bool $cellKeys = false): array {}

        // Stil dizileri PHPExcel'in applyFromArray biçimindedir.
        public function getStyle(string $cell): array {}
        public function applyStyle(string $ranges, array $style): void {}
        /** Var olan stili tamamen değiştirir; verilmeyen özellikler varsayılana döner. */
        public function setStyle(string $ranges, array $style): void {}
        public function getStyleIndex(string $cell): int {}
        public function setStyleIndex(string $ranges, int $index): void {}

        public function getRows(): array {}
        public function getRow(int $row): array {}
        public function setRow(int $row, array $values): void {}
        public function getColumns(): array {}
        public function getColumn(int $column): array {}
        public function setColumn(int $column, array $values): void {}
        /** autoSize sütunların genişliğini hesaplar. */
        public function calculateColumnWidths(): void {}

        public function getMerges(): array {}
        public function merge(string $range): void {}
        public function unmerge(string $range): void {}

        /** @param string $group "sheet", "page", "margins", "headerFooter", "protection", "breaks" ya da "protectedRanges" */
        public function get(string $group): array {}
        public function set(string $group, array $values): void {}

        public function getHyperlinks(): array {}
        public function setHyperlink(string $cell, string $url, string $tooltip = ""): void {}
        public function getComments(): array {}
        /** null: notu siler. */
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
