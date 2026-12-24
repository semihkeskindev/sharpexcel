<?php

/** Lock for the structure of the workbook. The password prevents editing; it does not encrypt the content. */
class PHPExcel_DocumentSecurity
{
    /** @var array */
    private $values = ['lockStructure' => false, 'lockWindows' => false, 'password' => ''];

    /** @var bool */
    private $lockRevision = false;

    /** @var string */
    private $revisionsPassword = '';

    public function __construct()
    {
    }

    /** @internal */
    public function export(): array
    {
        return $this->values;
    }

    /** @internal */
    public function import(array $values): void
    {
        $this->values = array_intersect_key($values, $this->values) + $this->values;
    }

    public function isSecurityEnabled()
    {
        return $this->lockRevision || $this->values['lockStructure'] || $this->values['lockWindows'];
    }

    public function getLockRevision()
    {
        return $this->lockRevision;
    }

    /** The lock for change tracking is only stored, not written to the file. */
    public function setLockRevision($pValue = false)
    {
        $this->lockRevision = (bool) $pValue;

        return $this;
    }

    public function getLockStructure()
    {
        return $this->values['lockStructure'];
    }

    public function setLockStructure($pValue = false)
    {
        $this->values['lockStructure'] = (bool) $pValue;

        return $this;
    }

    public function getLockWindows()
    {
        return $this->values['lockWindows'];
    }

    public function setLockWindows($pValue = false)
    {
        $this->values['lockWindows'] = (bool) $pValue;

        return $this;
    }

    public function getRevisionsPassword()
    {
        return $this->revisionsPassword;
    }

    public function setRevisionsPassword($pValue = '', $pAlreadyHashed = false)
    {
        $this->revisionsPassword = PHPExcel_Shared_PasswordHasher::stored($pValue, $pAlreadyHashed);

        return $this;
    }

    /** 16-bit hash of the password. */
    public function getWorkbookPassword()
    {
        return $this->values['password'];
    }

    public function setWorkbookPassword($pValue = '', $pAlreadyHashed = false)
    {
        $this->values['password'] = PHPExcel_Shared_PasswordHasher::stored($pValue, $pAlreadyHashed);

        return $this;
    }

    public function __clone()
    {
    }
}
