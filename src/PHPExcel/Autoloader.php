<?php

/** Composer loads the classes; a call to Register() in old code does no harm. */
class PHPExcel_Autoloader
{
    public static function register()
    {
        return true;
    }

    public static function load($pClassName)
    {
        return class_exists($pClassName);
    }
}
