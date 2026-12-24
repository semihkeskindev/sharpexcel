<?php

class PHPExcel_Style_Color extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    public const COLOR_BLACK = 'FF000000';
    public const COLOR_WHITE = 'FFFFFFFF';
    public const COLOR_RED = 'FFFF0000';
    public const COLOR_DARKRED = 'FF800000';
    public const COLOR_BLUE = 'FF0000FF';
    public const COLOR_DARKBLUE = 'FF000080';
    public const COLOR_GREEN = 'FF00FF00';
    public const COLOR_DARKGREEN = 'FF008000';
    public const COLOR_YELLOW = 'FFFFFF00';
    public const COLOR_DARKYELLOW = 'FF808000';

    protected const BRANCH = ['color'];

    /** Excel's palette colors with the numbers 1-56 */
    private const PALETTE = [
        1 => 'FF000000', 'FFFFFFFF', 'FFFF0000', 'FF00FF00', 'FF0000FF', 'FFFFFF00', 'FFFF00FF', 'FF00FFFF',
        'FF800000', 'FF008000', 'FF000080', 'FF808000', 'FF800080', 'FF008080', 'FFC0C0C0', 'FF808080',
        'FF9999FF', 'FF993366', 'FFFFFFCC', 'FFCCFFFF', 'FF660066', 'FFFF8080', 'FF0066CC', 'FFCCCCFF',
        'FF000080', 'FFFF00FF', 'FFFFFF00', 'FF00FFFF', 'FF800080', 'FF800000', 'FF008080', 'FF0000FF',
        'FF00CCFF', 'FFCCFFFF', 'FFCCFFCC', 'FFFFFF99', 'FF99CCFF', 'FFFF99CC', 'FFCC99FF', 'FFFFCC99',
        'FF3366FF', 'FF33CCCC', 'FF99CC00', 'FFFFCC00', 'FFFF9900', 'FFFF6600', 'FF666699', 'FF969696',
        'FF003366', 'FF339966', 'FF003300', 'FF333300', 'FF993300', 'FF993366', 'FF333399', 'FF333333',
    ];

    public function __construct($pARGB = self::COLOR_BLACK, $isSupervisor = false, $isConditional = false)
    {
        parent::__construct($isSupervisor, $isConditional);
        if (!$isConditional) {
            $this->setARGB($pARGB);
        }
    }

    public function applyFromArray($pStyles = null)
    {
        if (is_array($pStyles) && isset($pStyles['rgb'])) {
            return $this->setRGB($pStyles['rgb']);
        }

        return parent::applyFromArray($pStyles);
    }

    public function getARGB()
    {
        return $this->get('argb');
    }

    public function setARGB($pValue = self::COLOR_BLACK)
    {
        return $this->set('argb', $pValue == '' ? self::COLOR_BLACK : (string) $pValue);
    }

    public function getRGB()
    {
        $argb = $this->getARGB();

        return $argb === null ? null : substr($argb, -6);
    }

    public function setRGB($pValue = '000000')
    {
        return $this->set('argb', 'FF' . ($pValue == '' ? '000000' : $pValue));
    }

    private static function component($RGB, int $offset, $hex)
    {
        $RGB = (string) $RGB;
        $component = (string) substr($RGB, strlen($RGB) - 6 + $offset, 2);

        return $hex ? $component : (int) hexdec((string) preg_replace('/[^0-9A-F]+/i', '', $component));
    }

    public static function getRed($RGB, $hex = true)
    {
        return self::component($RGB, 0, $hex);
    }

    public static function getGreen($RGB, $hex = true)
    {
        return self::component($RGB, 2, $hex);
    }

    public static function getBlue($RGB, $hex = true)
    {
        return self::component($RGB, 4, $hex);
    }

    /** @param float $adjustPercentage from -1 (towards black) to 1 (towards white) */
    public static function changeBrightness($hex, $adjustPercentage)
    {
        $result = strlen((string) $hex) === 8 ? substr($hex, 0, 2) : '';
        foreach ([0, 2, 4] as $offset) {
            $value = self::component($hex, $offset, false);
            $value += $adjustPercentage > 0 ? (255 - $value) * $adjustPercentage : $value * $adjustPercentage;
            $result .= sprintf('%02X', max(0, min(255, (int) $value)));
        }

        return $result;
    }

    public static function indexedColor($pIndex, $background = false)
    {
        return new self(self::PALETTE[(int) $pIndex] ?? ($background ? self::COLOR_WHITE : self::COLOR_BLACK));
    }
}
