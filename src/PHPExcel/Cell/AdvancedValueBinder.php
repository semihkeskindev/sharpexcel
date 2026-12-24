<?php

/**
 * Interprets text as if it had been typed into Excel and gives the cell a matching format: "10%", "1/2",
 * "$12.50", "14:30", "2026-12-24". Notations PHPExcel does not know, such as "12,5%" or "€1.250,00", are
 * resolved by the engine.
 */
class PHPExcel_Cell_AdvancedValueBinder extends PHPExcel_Cell_DefaultValueBinder implements PHPExcel_Cell_IValueBinder
{
    private const NUMBER = '[+\-]?(?:\d++(?:\.\d*+)?|\.\d++)';

    public function bindValue(PHPExcel_Cell $cell, $value = null)
    {
        if (!is_string($value) || static::dataTypeForValue($value) !== PHPExcel_Cell_DataType::TYPE_STRING) {
            return parent::bindValue($cell, $value);
        }
        [$number, $format] = $this->parse(trim($value)) ?? [null, null];
        if ($number !== null) {
            $cell->setValueExplicit($number, PHPExcel_Cell_DataType::TYPE_NUMERIC);
            $cell->getStyle()->getNumberFormat()->setFormatCode($format);
        } else {
            $cell->getWorksheet()->native()->setValue($cell->getCoordinate(), $value, 'auto');
        }

        return true;
    }

    /** @return array{0: float, 1: string}|null the number and its format code */
    private function parse(string $value): ?array
    {
        if (preg_match('/^(' . self::NUMBER . ')\s*%$/D', $value, $m)) {
            return [(float) $m[1] / 100, PHPExcel_Style_NumberFormat::FORMAT_PERCENTAGE_00];
        }
        if (preg_match('~^([+\-]?)(?:(\d+)\s+)?(\d+)\s*/\s*(\d+)$~D', $value, $m) && (int) $m[4] !== 0) {
            $number = (int) $m[2] + $m[3] / $m[4];

            return [$m[1] === '-' ? -$number : $number, $m[2] === '' ? '??/??' : '# ??/??'];
        }
        $symbol = preg_quote(PHPExcel_Shared_String::getCurrencyCode(), '/');
        if (preg_match('/^(-?)(' . $symbol . '|\$|€) *(\d{1,3}(?:,\d{3})*|\d+)(\.\d{1,2})?$/uD', $value, $m)) {
            $format = $m[2] === '$' ? PHPExcel_Style_NumberFormat::FORMAT_CURRENCY_USD_SIMPLE
                : ($m[2] === '€' ? PHPExcel_Style_NumberFormat::FORMAT_CURRENCY_EUR_SIMPLE : '"' . $m[2] . '"#,##0.00_-');

            return [(float) ($m[1] . str_replace(',', '', $m[3]) . ($m[4] ?? '')), $format];
        }
        if (preg_match('/^(\d|[01]\d|2[0-3]):([0-5]\d)(?::([0-5]\d))?$/D', $value, $m)) {
            return [($m[1] * 3600 + $m[2] * 60 + (int) ($m[3] ?? 0)) / 86400, isset($m[3]) ? 'h:mm:ss' : 'h:mm'];
        }
        $date = PHPExcel_Shared_Date::stringToExcel($value);

        return $date === false ? null : [(float) $date, 'yyyy-mm-dd' . (strpos($value, ':') === false ? '' : ' h:mm')];
    }
}
