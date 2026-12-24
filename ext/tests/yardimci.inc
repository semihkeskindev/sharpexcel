<?php

/** Değeri tek satırda, türü anlaşılacak biçimde gösterir. */
function goster($deger): string
{
    if (is_array($deger)) {
        $sirali = array_keys($deger) === range(0, count($deger) - 1);
        $ogeler = [];
        foreach ($deger as $anahtar => $oge) {
            $ogeler[] = ($sirali ? '' : $anahtar . ': ') . goster($oge);
        }

        return '[' . implode(', ', $ogeler) . ']';
    }
    if (is_string($deger)) {
        return '"' . addcslashes($deger, "\0..\37\"\\") . '"';
    }
    if ($deger === null || is_bool($deger)) {
        return $deger === null ? 'null' : ($deger ? 'true' : 'false');
    }

    return is_object($deger) ? get_class($deger) : (is_float($deger) ? 'f' : '') . $deger;
}

/** Çağrıyı dener, istisnayı sınıfıyla yazar. */
function dene(callable $f): void
{
    try {
        $f();
        echo "hata yok\n";
    } catch (Throwable $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
