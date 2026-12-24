<?php

/** Two objects with the same content have the same hash. */
interface PHPExcel_IComparable
{
    public function getHashCode();
}
