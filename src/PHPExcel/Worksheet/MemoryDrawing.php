<?php

/** A picture drawn in memory with GD. */
class PHPExcel_Worksheet_MemoryDrawing extends PHPExcel_Worksheet_BaseDrawing implements PHPExcel_IComparable
{
    public const RENDERING_DEFAULT = 'imagepng';
    public const RENDERING_PNG = 'imagepng';
    public const RENDERING_GIF = 'imagegif';
    public const RENDERING_JPEG = 'imagejpeg';

    public const MIMETYPE_DEFAULT = 'image/png';
    public const MIMETYPE_PNG = 'image/png';
    public const MIMETYPE_GIF = 'image/gif';
    public const MIMETYPE_JPEG = 'image/jpeg';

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
