<?php

use SharpExcel\Compat\Functions;

class PHPExcel_Calculation_TextData extends Functions
{
    protected const NAMES = ['CHARACTER' => 'CHAR', 'TRIMNONPRINTABLE' => 'CLEAN', 'TRIMSPACES' => 'TRIM', 'ASCIICODE' => 'CODE', 'SEARCHSENSITIVE' => 'FIND', 'SEARCHINSENSITIVE' => 'SEARCH',
        'FIXEDFORMAT' => 'FIXED', 'STRINGLENGTH' => 'LEN', 'LOWERCASE' => 'LOWER', 'UPPERCASE' => 'UPPER', 'PROPERCASE' => 'PROPER', 'RETURNSTRING' => 'T', 'TEXTFORMAT' => 'TEXT'];
}
