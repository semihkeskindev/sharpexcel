<?php

class PHPExcel_Style_Protection extends PHPExcel_Style_Supervisor implements PHPExcel_IComparable
{
    const PROTECTION_INHERIT = 'inherit';
    const PROTECTION_PROTECTED = 'protected';
    const PROTECTION_UNPROTECTED = 'unprotected';

    protected const BRANCH = ['protection'];

    public function getLocked()
    {
        return $this->get('locked');
    }

    public function setLocked($pValue = self::PROTECTION_INHERIT)
    {
        return $this->set('locked', $pValue);
    }

    public function getHidden()
    {
        return $this->get('hidden');
    }

    public function setHidden($pValue = self::PROTECTION_INHERIT)
    {
        return $this->set('hidden', $pValue);
    }
}
