<?php

/**
 * Eklentinin sınıfları yalnızca eklenti yüklü değilken buradan aranır; "sınıf bulunamadı" yerine
 * ne yapılacağını söyleyen bir hata verilir. Aşağıdaki boş bildirimler hiç çalışmaz: Composer'ın
 * sınıf haritası bu adlar için bu dosyayı bulsun diye durur.
 */

namespace SharpExcel;

if (true) {
    throw new \RuntimeException(
        'The "sharpexcel" PHP extension is not loaded for PHP ' . PHP_VERSION . ' (' . PHP_SAPI . '). '
        . 'Build it with "vendor/bin/sharpexcel-kur" and enable it with extension=sharpexcel in php.ini.'
    );
} else {
    class Workbook
    {
    }

    class Worksheet
    {
    }

    class Exception
    {
    }

    class ReaderException
    {
    }

    class WriterException
    {
    }

    class CalculationException
    {
    }

    class MemoryException
    {
    }
}
