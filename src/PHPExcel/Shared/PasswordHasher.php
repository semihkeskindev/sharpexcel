<?php

class PHPExcel_Shared_PasswordHasher
{
    /** Excel's 16-bit password hash: only guards against accidental edits, it provides no security. */
    public static function hashPassword($pPassword = '')
    {
        return SharpExcel\Workbook::hashPassword((string) $pPassword) ?: 'CE4B';
    }

    /** The hash to write to the file; an empty password means "protection without a password". */
    public static function stored($password, $alreadyHashed): string
    {
        return $alreadyHashed || (string) $password === '' ? (string) $password : self::hashPassword($password);
    }
}
