<?php

use SharpExcel\Compat\Values;

/**
 * Sheet protection. setSheet(true) turns protection on; for the other settings true forbids the operation.
 * The password prevents editing; it does not encrypt the content.
 */
class PHPExcel_Worksheet_Protection
{
    use Values;

    /** @var array */
    private $values = [
        'sheet' => false, 'objects' => false, 'scenarios' => false, 'formatCells' => false, 'formatColumns' => false, 'formatRows' => false,
        'insertColumns' => false, 'insertRows' => false, 'insertHyperlinks' => false, 'deleteColumns' => false, 'deleteRows' => false,
        'selectLockedCells' => false, 'sort' => false, 'autoFilter' => false, 'pivotTables' => false, 'selectUnlockedCells' => false, 'password' => '',
    ];

    public function __construct()
    {
    }

    public function isProtectionEnabled()
    {
        return in_array(true, $this->values, true);
    }

    public function getSheet()
    {
        return $this->values['sheet'];
    }

    public function setSheet($pValue = false)
    {
        return $this->set('sheet', (bool) $pValue);
    }

    public function getObjects()
    {
        return $this->values['objects'];
    }

    public function setObjects($pValue = false)
    {
        return $this->set('objects', (bool) $pValue);
    }

    public function getScenarios()
    {
        return $this->values['scenarios'];
    }

    public function setScenarios($pValue = false)
    {
        return $this->set('scenarios', (bool) $pValue);
    }

    public function getFormatCells()
    {
        return $this->values['formatCells'];
    }

    public function setFormatCells($pValue = false)
    {
        return $this->set('formatCells', (bool) $pValue);
    }

    public function getFormatColumns()
    {
        return $this->values['formatColumns'];
    }

    public function setFormatColumns($pValue = false)
    {
        return $this->set('formatColumns', (bool) $pValue);
    }

    public function getFormatRows()
    {
        return $this->values['formatRows'];
    }

    public function setFormatRows($pValue = false)
    {
        return $this->set('formatRows', (bool) $pValue);
    }

    public function getInsertColumns()
    {
        return $this->values['insertColumns'];
    }

    public function setInsertColumns($pValue = false)
    {
        return $this->set('insertColumns', (bool) $pValue);
    }

    public function getInsertRows()
    {
        return $this->values['insertRows'];
    }

    public function setInsertRows($pValue = false)
    {
        return $this->set('insertRows', (bool) $pValue);
    }

    public function getInsertHyperlinks()
    {
        return $this->values['insertHyperlinks'];
    }

    public function setInsertHyperlinks($pValue = false)
    {
        return $this->set('insertHyperlinks', (bool) $pValue);
    }

    public function getDeleteColumns()
    {
        return $this->values['deleteColumns'];
    }

    public function setDeleteColumns($pValue = false)
    {
        return $this->set('deleteColumns', (bool) $pValue);
    }

    public function getDeleteRows()
    {
        return $this->values['deleteRows'];
    }

    public function setDeleteRows($pValue = false)
    {
        return $this->set('deleteRows', (bool) $pValue);
    }

    public function getSelectLockedCells()
    {
        return $this->values['selectLockedCells'];
    }

    public function setSelectLockedCells($pValue = false)
    {
        return $this->set('selectLockedCells', (bool) $pValue);
    }

    public function getSort()
    {
        return $this->values['sort'];
    }

    public function setSort($pValue = false)
    {
        return $this->set('sort', (bool) $pValue);
    }

    public function getAutoFilter()
    {
        return $this->values['autoFilter'];
    }

    public function setAutoFilter($pValue = false)
    {
        return $this->set('autoFilter', (bool) $pValue);
    }

    public function getPivotTables()
    {
        return $this->values['pivotTables'];
    }

    public function setPivotTables($pValue = false)
    {
        return $this->set('pivotTables', (bool) $pValue);
    }

    public function getSelectUnlockedCells()
    {
        return $this->values['selectUnlockedCells'];
    }

    public function setSelectUnlockedCells($pValue = false)
    {
        return $this->set('selectUnlockedCells', (bool) $pValue);
    }

    /** 16-bit hash of the password. */
    public function getPassword()
    {
        return $this->values['password'];
    }

    public function setPassword($pValue = '', $pAlreadyHashed = false)
    {
        return $this->set('password', PHPExcel_Shared_PasswordHasher::stored($pValue, $pAlreadyHashed));
    }
}
