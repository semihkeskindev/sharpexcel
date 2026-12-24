<?php

namespace SharpExcel\Compat;

/**
 * Counts the changes to texts and fonts that are not attached to a cell. As long as the number stays the same, the rich
 * texts that were written to cells do not have to be compared with what was written.
 *
 * @internal
 */
final class Revision
{
    /** @var int */
    public static $number = 0;
}
