<?php

use SharpExcel\Compat\Files;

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
