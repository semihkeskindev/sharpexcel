<?php

namespace SharpExcel\Compat;

/**
 * A style that is not attached to a cell: new PHPExcel_Style(), rich text font, conditional format.
 *
 * @internal
 */
final class ArrayStyle extends StyleStore
{
    /** Values of the properties that were not given */
    private const DEFAULTS = [
        'font' => [
            'name' => 'Calibri', 'size' => 11, 'bold' => false, 'italic' => false, 'underline' => 'none', 'strike' => false,
            'superScript' => false, 'subScript' => false, 'color' => ['argb' => 'FF000000'],
        ],
        'fill' => ['type' => 'none', 'rotation' => 0, 'startcolor' => ['argb' => 'FFFFFFFF'], 'endcolor' => ['argb' => 'FF000000']],
        'borders' => [
            'left' => self::BORDER, 'right' => self::BORDER, 'top' => self::BORDER, 'bottom' => self::BORDER, 'diagonal' => self::BORDER,
            'diagonaldirection' => 0,
        ],
        'alignment' => ['horizontal' => 'general', 'vertical' => 'bottom', 'rotation' => 0, 'wrap' => false, 'shrinkToFit' => false, 'indent' => 0, 'readorder' => 0],
        'numberformat' => ['code' => 'General'],
        'protection' => ['locked' => 'inherit', 'hidden' => 'inherit'],
        'quotePrefix' => false,
    ];
    private const BORDER = ['style' => 'none', 'color' => ['argb' => 'FF000000']];

    /** @var array only the properties that were given */
    public $values;

    /** @var bool in a conditional format a property that was not given means "none", it does not take a default */
    public $conditional;

    public function __construct(array $values = [], bool $conditional = false)
    {
        $this->values = $values;
        $this->conditional = $conditional;
    }

    public function read(): array
    {
        return $this->conditional ? $this->values : array_replace_recursive(self::DEFAULTS, $this->values);
    }

    public function write(array $changes): void
    {
        if (isset($changes['borders'])) {
            $changes['borders'] = self::expandBorders($changes['borders']);
        }
        if (isset($changes['fill']['color'])) {
            $changes['fill']['startcolor'] = $changes['fill']['color'];
            unset($changes['fill']['color']);
        }
        $this->values = array_replace_recursive($this->values, self::expandColors($changes));
        ++Revision::$number;
    }

    /** ['rgb' => 'FF0000'] → ['argb' => 'FFFF0000'] at any depth */
    private static function expandColors(array $values): array
    {
        if (isset($values['rgb'])) {
            $values['argb'] = 'FF' . $values['rgb'];
            unset($values['rgb']);
        }

        return array_map(static function ($value) {
            return is_array($value) ? self::expandColors($value) : $value;
        }, $values);
    }

    /** Spreads collective borders such as "allborders" and "outline" over the edges of a single cell. */
    private static function expandBorders(array $borders): array
    {
        foreach (['left', 'right', 'top', 'bottom'] as $side) {
            $common = $borders['outline'] ?? $borders['allborders'] ?? $borders['allBorders'] ?? null;
            if (!isset($borders[$side]) && $common !== null) {
                $borders[$side] = $common;
            }
        }

        return array_diff_key($borders, array_flip(['outline', 'allborders', 'allBorders', 'inside', 'vertical', 'horizontal']));
    }
}
