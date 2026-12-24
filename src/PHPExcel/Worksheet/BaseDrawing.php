<?php

/** What all pictures on a sheet have in common. Sizes are in pixels. */
class PHPExcel_Worksheet_BaseDrawing implements PHPExcel_IComparable
{
    /** @var int */
    private static $imageCounter = 0;

    /** @var int */
    private $imageIndex;

    /** @var string */
    protected $name = '';

    /** @var string */
    protected $description = '';

    /** @var PHPExcel_Worksheet|null */
    protected $worksheet;

    /** @var string */
    protected $coordinates = 'A1';

    /** @var int */
    protected $offsetX = 0;

    /** @var int */
    protected $offsetY = 0;

    /** @var int */
    protected $width = 0;

    /** @var int */
    protected $height = 0;

    /** @var bool */
    protected $resizeProportional = true;

    /** @var int */
    protected $rotation = 0;

    /** @var PHPExcel_Worksheet_Drawing_Shadow only stored, not written to the file */
    protected $shadow;

    public function __construct()
    {
        $this->shadow = new PHPExcel_Worksheet_Drawing_Shadow();
        $this->imageIndex = ++self::$imageCounter;
    }

    /** Raw content of the picture; if empty, the picture is not written to the file. */
    public function getContents(): string
    {
        return '';
    }

    /** @internal */
    public function export(): array
    {
        $data = $this->getContents();

        return $data === '' ? [] : [
            'name' => $this->name, 'description' => $this->description, 'data' => $data, 'cell' => $this->coordinates,
            'offsetX' => $this->offsetX, 'offsetY' => $this->offsetY, 'width' => $this->width, 'height' => $this->height, 'rotation' => $this->rotation,
        ];
    }

    public function getImageIndex()
    {
        return $this->imageIndex;
    }

    public function getName()
    {
        return $this->name;
    }

    public function setName($pValue = '')
    {
        $this->name = (string) $pValue;

        return $this;
    }

    public function getDescription()
    {
        return $this->description;
    }

    public function setDescription($pValue = '')
    {
        $this->description = (string) $pValue;

        return $this;
    }

    public function getWorksheet()
    {
        return $this->worksheet;
    }

    /** Puts the picture on a sheet; null removes it. $pOverrideOld is needed if it is on another sheet. */
    public function setWorksheet(?PHPExcel_Worksheet $pValue = null, $pOverrideOld = false)
    {
        if ($this->worksheet !== null && $this->worksheet !== $pValue) {
            if (!$pOverrideOld) {
                throw new PHPExcel_Exception('A PHPExcel_Worksheet has already been assigned. Drawings can only exist on one PHPExcel_Worksheet.');
            }
            $drawings = $this->worksheet->getDrawingCollection();
            $drawings->exchangeArray(array_values(array_filter($drawings->getArrayCopy(), function ($drawing) {
                return $drawing !== $this;
            })));
            $this->worksheet = null;
        }
        if ($this->worksheet === null && $pValue !== null) {
            $this->worksheet = $pValue;
            $pValue->getDrawingCollection()->append($this);
        }

        return $this;
    }

    public function getCoordinates()
    {
        return $this->coordinates;
    }

    public function setCoordinates($pValue = 'A1')
    {
        $this->coordinates = strtoupper((string) $pValue);

        return $this;
    }

    public function getOffsetX()
    {
        return $this->offsetX;
    }

    public function setOffsetX($pValue = 0)
    {
        $this->offsetX = (int) $pValue;

        return $this;
    }

    public function getOffsetY()
    {
        return $this->offsetY;
    }

    public function setOffsetY($pValue = 0)
    {
        $this->offsetY = (int) $pValue;

        return $this;
    }

    public function getWidth()
    {
        return $this->width;
    }

    /** With setResizeProportional(true) the height changes in proportion. */
    public function setWidth($pValue = 0)
    {
        if ($this->resizeProportional && $pValue != 0) {
            $this->height = (int) round($this->height / ($this->width ?: 1) * $pValue);
        }
        $this->width = (int) $pValue;

        return $this;
    }

    public function getHeight()
    {
        return $this->height;
    }

    public function setHeight($pValue = 0)
    {
        if ($this->resizeProportional && $pValue != 0) {
            $this->width = (int) round($this->width / ($this->height ?: 1) * $pValue);
        }
        $this->height = (int) $pValue;

        return $this;
    }

    /** Fits into the given box if proportions are kept. */
    public function setWidthAndHeight($width = 0, $height = 0)
    {
        if ($this->resizeProportional && $width != 0 && $height != 0 && $this->width > 0 && $this->height > 0) {
            $ratio = min($width / $this->width, $height / $this->height);
            $width = (int) ceil($this->width * $ratio);
            $height = (int) ceil($this->height * $ratio);
        }
        $this->width = (int) $width;
        $this->height = (int) $height;

        return $this;
    }

    public function getResizeProportional()
    {
        return $this->resizeProportional;
    }

    public function setResizeProportional($pValue = true)
    {
        $this->resizeProportional = (bool) $pValue;

        return $this;
    }

    public function getRotation()
    {
        return $this->rotation;
    }

    public function setRotation($pValue = 0)
    {
        $this->rotation = (int) $pValue;

        return $this;
    }

    public function getShadow()
    {
        return $this->shadow;
    }

    public function setShadow(?PHPExcel_Worksheet_Drawing_Shadow $pValue = null)
    {
        $this->shadow = $pValue ?? new PHPExcel_Worksheet_Drawing_Shadow();

        return $this;
    }

    public function getHashCode()
    {
        return md5(serialize($this->export()) . static::class);
    }

    public function __clone()
    {
        $this->worksheet = null;
        $this->shadow = clone $this->shadow;
        $this->imageIndex = ++self::$imageCounter;
    }
}
