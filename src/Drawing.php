<?php

use SharpExcel\Compat\Files;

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

/** A picture added from a file (PNG, JPEG, GIF or BMP). */
class PHPExcel_Worksheet_Drawing extends PHPExcel_Worksheet_BaseDrawing implements PHPExcel_IComparable
{
    /** @var string */
    private $path = '';

    /** @var string|null content read from the file or taken from the workbook */
    private $contents;

    /** @internal a picture read from the workbook */
    public static function wrap(PHPExcel_Worksheet $worksheet, array $values): self
    {
        $drawing = new self();
        $drawing->worksheet = $worksheet;
        $drawing->contents = $values['data'];
        $drawing->path = 'data:image/' . $values['extension'] . ';base64,';
        $drawing->name = $values['name'];
        $drawing->description = $values['description'];
        $drawing->coordinates = $values['cell'];
        foreach (['offsetX', 'offsetY', 'width', 'height', 'rotation'] as $property) {
            $drawing->$property = $values[$property];
        }

        return $drawing;
    }

    public function getContents(): string
    {
        if ($this->contents === null) {
            $this->contents = $this->path !== '' && Files::exists($this->path) ? (string) @file_get_contents($this->path) : '';
        }

        return $this->contents;
    }

    private function isEmbedded(): bool
    {
        return strncmp($this->path, 'data:', 5) === 0;
    }

    public function getFilename()
    {
        return $this->isEmbedded() ? 'image' . $this->getImageIndex() . '.' . $this->getExtension() : basename($this->path);
    }

    public function getIndexedFilename()
    {
        $name = str_replace(' ', '_', $this->getFilename());

        return str_replace('.' . $this->getExtension(), '', $name) . $this->getImageIndex() . '.' . $this->getExtension();
    }

    public function getExtension()
    {
        if ($this->isEmbedded()) {
            return substr($this->path, 11, strpos($this->path, ';') - 11);
        }

        return pathinfo($this->path, PATHINFO_EXTENSION);
    }

    /**
     * Path of the picture. For pictures read from a workbook it is a data: address that fopen() and
     * file_get_contents() can open; getContents() is faster if you only need the content.
     */
    public function getPath()
    {
        return $this->isEmbedded() ? $this->path . base64_encode((string) $this->contents) : $this->path;
    }

    /**
     * A local file path or the data: address returned by getPath(). Remote addresses (http://) are not opened.
     *
     * @param bool $pVerifyFile the file is read immediately; throws if it does not exist
     */
    public function setPath($pValue = '', $pVerifyFile = true)
    {
        $path = (string) $pValue;
        if (preg_match('~^data:image/([a-z]+);base64,~', $path, $m)) {
            $this->path = $m[0];
            $this->contents = (string) base64_decode(substr($path, strlen($m[0])), true);
        } else {
            if ($pVerifyFile && !Files::exists($path)) {
                throw new PHPExcel_Exception("File $path not found!");
            }
            $this->path = $path;
            $this->contents = null;
        }
        if (($pVerifyFile || $this->contents !== null) && $this->width === 0 && $this->height === 0) {
            $size = @getimagesizefromstring($this->getContents());
            if ($size) {
                [$this->width, $this->height] = $size;
            }
        }

        return $this;
    }
}

/** A picture drawn in memory with GD. */
class PHPExcel_Worksheet_MemoryDrawing extends PHPExcel_Worksheet_BaseDrawing implements PHPExcel_IComparable
{
    const RENDERING_DEFAULT = 'imagepng';
    const RENDERING_PNG = 'imagepng';
    const RENDERING_GIF = 'imagegif';
    const RENDERING_JPEG = 'imagejpeg';

    const MIMETYPE_DEFAULT = 'image/png';
    const MIMETYPE_PNG = 'image/png';
    const MIMETYPE_GIF = 'image/gif';
    const MIMETYPE_JPEG = 'image/jpeg';

    /** @var resource|GdImage|null */
    private $imageResource;

    /** @var string */
    private $renderingFunction = self::RENDERING_DEFAULT;

    /** @var string */
    private $mimeType = self::MIMETYPE_DEFAULT;

    /** @var string */
    private $uniqueName;

    public function __construct()
    {
        $this->uniqueName = md5(uniqid('', true));
        parent::__construct();
    }

    public function getContents(): string
    {
        if (!$this->imageResource || !function_exists($this->renderingFunction)) {
            return '';
        }
        ob_start();
        try {
            ($this->renderingFunction)($this->imageResource);
        } finally {
            $contents = (string) ob_get_clean();
        }

        return $contents;
    }

    public function getImageResource()
    {
        return $this->imageResource;
    }

    /** @param resource|GdImage|null $value result of a GD function such as imagecreatetruecolor() */
    public function setImageResource($value = null)
    {
        $this->imageResource = $value;
        if ($value !== null) {
            $this->width = imagesx($value);
            $this->height = imagesy($value);
        }

        return $this;
    }

    public function getRenderingFunction()
    {
        return $this->renderingFunction;
    }

    public function setRenderingFunction($value = self::RENDERING_DEFAULT)
    {
        // The name is called directly: known GD functions only.
        if (!in_array($value, [self::RENDERING_PNG, self::RENDERING_GIF, self::RENDERING_JPEG], true)) {
            throw new PHPExcel_Exception('Unsupported rendering function: ' . (is_string($value) ? $value : gettype($value)));
        }
        $this->renderingFunction = $value;

        return $this;
    }

    public function getMimeType()
    {
        return $this->mimeType;
    }

    public function setMimeType($value = self::MIMETYPE_DEFAULT)
    {
        $this->mimeType = $value;

        return $this;
    }

    public function getIndexedFilename()
    {
        $extension = substr(strrchr($this->mimeType, '/') ?: '/png', 1);

        return $this->uniqueName . $this->getImageIndex() . '.' . $extension;
    }
}

/** A picture in a header or footer; only stored, not written to the file. */
class PHPExcel_Worksheet_HeaderFooterDrawing extends PHPExcel_Worksheet_Drawing implements PHPExcel_IComparable
{
}

class PHPExcel_Worksheet_Drawing_Shadow implements PHPExcel_IComparable
{
    const SHADOW_BOTTOM = 'b';
    const SHADOW_BOTTOM_LEFT = 'bl';
    const SHADOW_BOTTOM_RIGHT = 'br';
    const SHADOW_CENTER = 'ctr';
    const SHADOW_LEFT = 'l';
    const SHADOW_TOP = 't';
    const SHADOW_TOP_LEFT = 'tl';
    const SHADOW_TOP_RIGHT = 'tr';

    /** @var array */
    private $values = ['visible' => false, 'blurRadius' => 6, 'distance' => 2, 'direction' => 0, 'alignment' => self::SHADOW_BOTTOM_RIGHT, 'alpha' => 50];

    /** @var PHPExcel_Style_Color */
    private $color;

    public function __construct()
    {
        $this->color = new PHPExcel_Style_Color();
    }

    private function set(string $name, $value): self
    {
        $this->values[$name] = $value;

        return $this;
    }

    public function getVisible()
    {
        return $this->values['visible'];
    }

    public function setVisible($pValue = false)
    {
        return $this->set('visible', (bool) $pValue);
    }

    public function getBlurRadius()
    {
        return $this->values['blurRadius'];
    }

    public function setBlurRadius($pValue = 6)
    {
        return $this->set('blurRadius', $pValue);
    }

    public function getDistance()
    {
        return $this->values['distance'];
    }

    public function setDistance($pValue = 2)
    {
        return $this->set('distance', $pValue);
    }

    public function getDirection()
    {
        return $this->values['direction'];
    }

    public function setDirection($pValue = 0)
    {
        return $this->set('direction', $pValue);
    }

    public function getAlignment()
    {
        return $this->values['alignment'];
    }

    public function setAlignment($pValue = 0)
    {
        return $this->set('alignment', $pValue);
    }

    public function getColor()
    {
        return $this->color;
    }

    public function setColor(?PHPExcel_Style_Color $pValue = null)
    {
        $this->color = $pValue ?? new PHPExcel_Style_Color();

        return $this;
    }

    public function getAlpha()
    {
        return $this->values['alpha'];
    }

    public function setAlpha($pValue = 0)
    {
        return $this->set('alpha', $pValue);
    }

    public function getHashCode()
    {
        return md5(serialize($this->values) . $this->color->getHashCode() . __CLASS__);
    }

    public function __clone()
    {
        $this->color = clone $this->color;
    }
}
