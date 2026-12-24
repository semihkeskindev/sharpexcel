<?php

use SharpExcel\Compat\Values;

/** Zoom and view mode. */
class PHPExcel_Worksheet_SheetView
{
    use Values;

    public const SHEETVIEW_NORMAL = 'normal';
    public const SHEETVIEW_PAGE_LAYOUT = 'pageLayout';
    public const SHEETVIEW_PAGE_BREAK_PREVIEW = 'pageBreakPreview';

    /** @var array */
    private $values = ['zoomScale' => 100, 'viewMode' => self::SHEETVIEW_NORMAL];

    /** @var int */
    private $zoomScaleNormal = 100;

    public function __construct()
    {
    }

    public function getZoomScale()
    {
        return $this->values['zoomScale'];
    }

    public function setZoomScale($pValue = 100)
    {
        if ($pValue !== null && $pValue < 1) {
            throw new PHPExcel_Exception('Scale must be greater than or equal to 1.');
        }

        return $this->set('zoomScale', $pValue === null ? 100 : (int) $pValue);
    }

    public function getZoomScaleNormal()
    {
        return $this->zoomScaleNormal;
    }

    public function setZoomScaleNormal($pValue = 100)
    {
        if ($pValue !== null && $pValue < 1) {
            throw new PHPExcel_Exception('Scale must be greater than or equal to 1.');
        }
        $this->zoomScaleNormal = $pValue;

        return $this;
    }

    public function getView()
    {
        return $this->values['viewMode'];
    }

    public function setView($pValue = null)
    {
        if ($pValue !== null && !in_array($pValue, [self::SHEETVIEW_NORMAL, self::SHEETVIEW_PAGE_LAYOUT, self::SHEETVIEW_PAGE_BREAK_PREVIEW], true)) {
            throw new PHPExcel_Exception('Invalid sheetview layout type.');
        }

        return $this->set('viewMode', $pValue ?? self::SHEETVIEW_NORMAL);
    }
}
