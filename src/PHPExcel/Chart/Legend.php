<?php

class PHPExcel_Chart_Legend
{
    public const xlLegendPositionBottom = -4107;
    public const xlLegendPositionCorner = 2;
    public const xlLegendPositionCustom = -4161;
    public const xlLegendPositionLeft = -4131;
    public const xlLegendPositionRight = -4152;
    public const xlLegendPositionTop = -4160;

    public const POSITION_RIGHT = 'r';
    public const POSITION_LEFT = 'l';
    public const POSITION_BOTTOM = 'b';
    public const POSITION_TOP = 't';
    public const POSITION_TOPRIGHT = 'tr';

    private const POSITIONS = [
        self::xlLegendPositionBottom => self::POSITION_BOTTOM, self::xlLegendPositionCorner => self::POSITION_TOPRIGHT,
        self::xlLegendPositionCustom => '??', self::xlLegendPositionLeft => self::POSITION_LEFT,
        self::xlLegendPositionRight => self::POSITION_RIGHT, self::xlLegendPositionTop => self::POSITION_TOP,
    ];

    /** @var string */
    private $position = self::POSITION_RIGHT;

    /** @var bool */
    private $overlay;

    /** @var PHPExcel_Chart_Layout|null */
    private $layout;

    public function __construct($position = self::POSITION_RIGHT, ?PHPExcel_Chart_Layout $layout = null, $overlay = false)
    {
        $this->setPosition($position);
        $this->layout = $layout;
        $this->overlay = (bool) $overlay;
    }

    public function getPosition()
    {
        return $this->position;
    }

    /** @return bool true if the position is valid */
    public function setPosition($position = self::POSITION_RIGHT)
    {
        if ($position === '??' || !in_array($position, self::POSITIONS, true)) {
            return false;
        }
        $this->position = $position;

        return true;
    }

    public function getPositionXL()
    {
        return array_search($this->position, self::POSITIONS, true);
    }

    public function setPositionXL($positionXL = self::xlLegendPositionRight)
    {
        if ($positionXL === self::xlLegendPositionCustom) {
            return true;  // a custom layout is not a position of its own; the last position stays
        }

        return $this->setPosition(self::POSITIONS[$positionXL] ?? '??');
    }

    public function getOverlay()
    {
        return $this->overlay;
    }

    public function setOverlay($overlay = false)
    {
        if (!is_bool($overlay)) {
            return false;
        }
        $this->overlay = $overlay;

        return true;
    }

    public function getLayout()
    {
        return $this->layout;
    }
}
