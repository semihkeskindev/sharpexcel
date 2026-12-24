<?php

namespace SharpExcel\Tests\Compatibility;

use DateTime;
use DateTimeZone;
use PHPExcel;
use PHPExcel_CachedObjectStorageFactory;
use PHPExcel_Exception;
use PHPExcel_Settings;
use PHPExcel_Shared_CodePage;
use PHPExcel_Shared_Date;
use PHPExcel_Shared_Drawing;
use PHPExcel_Shared_File;
use PHPExcel_Shared_Font;
use PHPExcel_Shared_PasswordHasher;
use PHPExcel_Shared_String;
use PHPExcel_Shared_TimeZone;
use PHPExcel_Style_Font;
use SharpExcel\Tests\TestCase;

final class SharedTest extends TestCase
{
    public function testDates(): void
    {
        foreach ([[25569, 0], [61, -2203891200], [46015, 1766534400], [46015.5, 1766577600]] as [$serial, $timestamp]) {
            self::assertLike($timestamp, PHPExcel_Shared_Date::ExcelToPHP($serial), (string) $serial);
            self::assertLike($serial, PHPExcel_Shared_Date::PHPToExcel($timestamp), (string) $serial);
        }
        self::assertLike(gmmktime(6, 0, 0), PHPExcel_Shared_Date::ExcelToPHP(0.25), 'a time without a day is a time of today');
        self::assertSame('2025-12-24 12:00:00', PHPExcel_Shared_Date::ExcelToPHPObject(46015.5)->format('Y-m-d H:i:s'));
        self::assertLike(46015.75, PHPExcel_Shared_Date::PHPToExcel(new DateTime('2025-12-24 18:00', new DateTimeZone('UTC'))));
        self::assertLike(46015, PHPExcel_Shared_Date::PHPToExcel('2025-12-24'));
        self::assertFalse(PHPExcel_Shared_Date::PHPToExcel('no date'));
        self::assertLike([46015, 1, 59, 61], [
            PHPExcel_Shared_Date::FormattedPHPToExcel(2025, 12, 24), PHPExcel_Shared_Date::FormattedPHPToExcel(1900, 1, 1),
            PHPExcel_Shared_Date::FormattedPHPToExcel(1900, 2, 28), PHPExcel_Shared_Date::FormattedPHPToExcel(1900, 3, 1),
        ]);
        self::assertLike(46015.5, PHPExcel_Shared_Date::FormattedPHPToExcel(2025, 12, 24, 12, 0, 0));
        self::assertLike([46015, 46015.75, false], [PHPExcel_Shared_Date::stringToExcel('2025-12-24'), PHPExcel_Shared_Date::stringToExcel('2025-12-24 18:00'), PHPExcel_Shared_Date::stringToExcel('12:00')]);
        self::assertFalse(PHPExcel_Shared_Date::stringToExcel('nothing'));
        self::assertLike([1, 9, 12], [PHPExcel_Shared_Date::monthStringToNumber('Jan'), PHPExcel_Shared_Date::monthStringToNumber('September'), PHPExcel_Shared_Date::monthStringToNumber('Dec')]);
        self::assertSame('Foo', PHPExcel_Shared_Date::monthStringToNumber('Foo'));
        self::assertLike([1, 22, 3], [PHPExcel_Shared_Date::dayStringToNumber('1st'), PHPExcel_Shared_Date::dayStringToNumber('22nd'), PHPExcel_Shared_Date::dayStringToNumber('3rd')]);
    }

    public function testCalendarOf1904(): void
    {
        self::assertLike(PHPExcel_Shared_Date::CALENDAR_WINDOWS_1900, PHPExcel_Shared_Date::getExcelCalendar());
        self::assertFalse(PHPExcel_Shared_Date::setExcelCalendar(1950));
        self::assertTrue(PHPExcel_Shared_Date::setExcelCalendar(PHPExcel_Shared_Date::CALENDAR_MAC_1904));
        try {
            self::assertLike(1904, PHPExcel_Shared_Date::getExcelCalendar());
            self::assertLike(44553, PHPExcel_Shared_Date::FormattedPHPToExcel(2025, 12, 24));
            self::assertLike(1766534400, PHPExcel_Shared_Date::ExcelToPHP(44553));
        } finally {
            PHPExcel_Shared_Date::setExcelCalendar(PHPExcel_Shared_Date::CALENDAR_WINDOWS_1900);
        }
    }

    public function testDateFormats(): void
    {
        foreach (['yyyy-mm-dd', 'd/m/y', 'h:mm:ss', 'mmm-yy', 'm/d/yy h:mm', '[$-409]d-mmm-yyyy'] as $code) {
            self::assertTrue(PHPExcel_Shared_Date::isDateTimeFormatCode($code), $code);
        }
        foreach (['General', '0.00', '#,##0', '@', '0.00E+00', '# ?/?'] as $code) {
            self::assertFalse(PHPExcel_Shared_Date::isDateTimeFormatCode($code), $code);
        }
        $sheet = (new PHPExcel())->getActiveSheet()->setCellValue('A1', 46015)->setCellValue('A2', 5);
        $sheet->getStyle('A1')->getNumberFormat()->setFormatCode('d.m.yyyy');
        self::assertTrue(PHPExcel_Shared_Date::isDateTimeFormat($sheet->getStyle('A1')->getNumberFormat()));
        self::assertTrue(PHPExcel_Shared_Date::isDateTime($sheet->getCell('A1')));
        self::assertFalse(PHPExcel_Shared_Date::isDateTime($sheet->getCell('A2')));
    }

    public function testTimeZones(): void
    {
        self::assertSame('UTC', PHPExcel_Shared_TimeZone::getTimeZone());
        self::assertTrue(PHPExcel_Shared_TimeZone::_validateTimeZone('Europe/Berlin'));
        self::assertFalse(PHPExcel_Shared_TimeZone::setTimeZone('Moon/Crater'));
        self::assertTrue(PHPExcel_Shared_TimeZone::setTimeZone('Asia/Tokyo'));
        try {
            self::assertSame('Asia/Tokyo', PHPExcel_Shared_TimeZone::getTimeZone());
            self::assertLike(32400, PHPExcel_Shared_TimeZone::getTimeZoneAdjustment(null, 1766534400));
        } finally {
            PHPExcel_Shared_TimeZone::setTimeZone('UTC');
        }
        self::assertLike([3600, 7200], [PHPExcel_Shared_TimeZone::getTimeZoneAdjustment('Europe/Berlin', 1766534400), PHPExcel_Shared_TimeZone::getTimeZoneAdjustment('Europe/Berlin', 1750000000)]);
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Shared_TimeZone::getTimeZoneAdjustment('Moon/Crater', 0);
        }, 'Invalid timezone Moon/Crater');
    }

    public function testText(): void
    {
        self::assertSame(['ŞÄR', 'şär', 'Şär Eß'], [PHPExcel_Shared_String::StrToUpper('şär'), PHPExcel_Shared_String::StrToLower('ŞÄR'), PHPExcel_Shared_String::StrToTitle('şär eß')]);
        self::assertSame(['hELLO', 'äB'], [PHPExcel_Shared_String::StrCaseReverse('Hello'), PHPExcel_Shared_String::StrCaseReverse('Äb')]);
        self::assertSame([true, false], [PHPExcel_Shared_String::mb_is_upper('Ä'), PHPExcel_Shared_String::mb_is_upper('ä')]);
        self::assertSame(['a', 'ü', 'c'], PHPExcel_Shared_String::mb_str_split('aüc'));
        self::assertSame(['ell', 'öäü'], [PHPExcel_Shared_String::Substring('hello', 1, 3), PHPExcel_Shared_String::Substring('äöäü', 1, 3)]);
        self::assertLike(4, PHPExcel_Shared_String::CountCharacters('äöäü'));
        self::assertSame([true, false], [PHPExcel_Shared_String::IsUTF8('ä'), PHPExcel_Shared_String::IsUTF8("\xE4")]);
        self::assertSame('ok', PHPExcel_Shared_String::SanitizeUTF8('ok'));
        self::assertSame("\xE4", PHPExcel_Shared_String::ConvertEncoding('ä', 'ISO-8859-1', 'UTF-8'));
        self::assertSame('ä', PHPExcel_Shared_String::ConvertEncoding("\xE4", 'UTF-8', 'ISO-8859-1'));
        self::assertSame(['ab', 'ab'], [PHPExcel_Shared_String::utf16_decode("\xFF\xFEa\0b\0"), PHPExcel_Shared_String::utf16_decode("\xFE\xFF\0a\0b")]);
        self::assertSame(["a\x01b", 'a_x0001_b'], [PHPExcel_Shared_String::ControlCharacterOOXML2PHP('a_x0001_b'), PHPExcel_Shared_String::ControlCharacterPHP2OOXML("a\x01b")]);
        self::assertSame(['1.5', '12', 'x'], [PHPExcel_Shared_String::FormatNumber(1.5), PHPExcel_Shared_String::FormatNumber(12), PHPExcel_Shared_String::FormatNumber('x')]);
        self::assertSame('plain', PHPExcel_Shared_String::SYLKtoUTF8('plain'));
        self::assertSame([function_exists('mb_convert_encoding'), function_exists('iconv')], [PHPExcel_Shared_String::getIsMbstringEnabled(), PHPExcel_Shared_String::getIsIconvEnabled()]);
        foreach ([['1 1/2', 1.5], ['-2 3/4', -2.75]] as [$text, $number]) {
            self::assertTrue(PHPExcel_Shared_String::convertToNumberIfFraction($text));
            self::assertLike($number, $text);
        }
        $text = 'one half';
        self::assertFalse(PHPExcel_Shared_String::convertToNumberIfFraction($text));
        self::assertLike(['12', 'abc'], [PHPExcel_Shared_String::testStringAsNumeric('12'), PHPExcel_Shared_String::testStringAsNumeric('abc')]);
    }

    public function testSeparators(): void
    {
        self::assertSame(['.', ',', '$'], [PHPExcel_Shared_String::getDecimalSeparator(), PHPExcel_Shared_String::getThousandsSeparator(), PHPExcel_Shared_String::getCurrencyCode()]);
        PHPExcel_Shared_String::setDecimalSeparator(',');
        PHPExcel_Shared_String::setThousandsSeparator('.');
        PHPExcel_Shared_String::setCurrencyCode('€');
        try {
            self::assertSame([',', '.', '€'], [PHPExcel_Shared_String::getDecimalSeparator(), PHPExcel_Shared_String::getThousandsSeparator(), PHPExcel_Shared_String::getCurrencyCode()]);
            $sheet = (new PHPExcel())->getActiveSheet()->setCellValue('A1', 1234567.891);
            $sheet->getStyle('A1')->getNumberFormat()->setFormatCode('#,##0.00');
            self::assertSame('1.234.567,89', $sheet->getCell('A1')->getFormattedValue());
        } finally {
            PHPExcel_Shared_String::setDecimalSeparator('.');
            PHPExcel_Shared_String::setThousandsSeparator(',');
            PHPExcel_Shared_String::setCurrencyCode('$');
        }
    }

    public function testUnits(): void
    {
        self::assertLike([95250, 10, 0], [PHPExcel_Shared_Drawing::pixelsToEMU(10), PHPExcel_Shared_Drawing::EMUToPixels(95250), PHPExcel_Shared_Drawing::EMUToPixels(0)]);
        self::assertLike([54000000, 90, 0], [PHPExcel_Shared_Drawing::degreesToAngle(900), PHPExcel_Shared_Drawing::angleToDegrees(5400000), PHPExcel_Shared_Drawing::angleToDegrees(0)]);
        self::assertLike(0, PHPExcel_Shared_Drawing::pointsToPixels(0));
        self::assertLike([14, 96, 14], [PHPExcel_Shared_Font::fontSizeToPixels(11), PHPExcel_Shared_Font::inchSizeToPixels(1), PHPExcel_Shared_Font::fontSizeToPixels(10.5)]);
        self::assertEqualsWithDelta(75.59, PHPExcel_Shared_Font::centimeterSizeToPixels(2), 0.01);
    }

    public function testFonts(): void
    {
        self::assertSame('approx', PHPExcel_Shared_Font::getAutoSizeMethod());
        self::assertFalse(PHPExcel_Shared_Font::setAutoSizeMethod('guess'));
        self::assertTrue(PHPExcel_Shared_Font::setAutoSizeMethod(PHPExcel_Shared_Font::AUTOSIZE_METHOD_EXACT));
        self::assertTrue(PHPExcel_Shared_Font::setAutoSizeMethod(PHPExcel_Shared_Font::AUTOSIZE_METHOD_APPROX));
        PHPExcel_Shared_Font::setTrueTypeFontPath('/fonts/');
        self::assertSame('/fonts/', PHPExcel_Shared_Font::getTrueTypeFontPath());
        PHPExcel_Shared_Font::setTrueTypeFontPath('');
        self::assertLike([0, 2], [PHPExcel_Shared_Font::getCharsetFromFontName('Arial'), PHPExcel_Shared_Font::getCharsetFromFontName('Wingdings')]);
        $font = new PHPExcel_Style_Font();
        $font->setName('Calibri')->setSize(11);
        self::assertEqualsWithDelta(64, PHPExcel_Shared_Font::getDefaultColumnWidthByFont($font, true), 3);
        self::assertEqualsWithDelta(9.14, PHPExcel_Shared_Font::getDefaultColumnWidthByFont($font), 1);
        self::assertEqualsWithDelta(15, PHPExcel_Shared_Font::getDefaultRowHeightByFont($font), 0.5);
        self::assertGreaterThan(PHPExcel_Shared_Font::getTextWidthPixelsApprox('short', $font), PHPExcel_Shared_Font::getTextWidthPixelsApprox('a much longer text', $font));
        self::assertGreaterThan(PHPExcel_Shared_Font::calculateColumnWidth($font, 'x', 0, $font), PHPExcel_Shared_Font::calculateColumnWidth($font, "x\nmuch wider", 0, $font));
    }

    public function testFiles(): void
    {
        file_put_contents($file = $this->temporary('file.txt'), 'x');
        self::assertSame([true, false], [PHPExcel_Shared_File::file_exists($file), PHPExcel_Shared_File::file_exists($file . 'x')]);
        self::assertSame(realpath($file), PHPExcel_Shared_File::realpath(dirname($file) . '/./file.txt'));
        self::assertFalse(PHPExcel_Shared_File::getUseUploadTempDirectory());
        PHPExcel_Shared_File::setUseUploadTempDirectory(true);
        self::assertTrue(PHPExcel_Shared_File::getUseUploadTempDirectory());
        self::assertDirectoryExists(PHPExcel_Shared_File::sys_get_temp_dir());
        PHPExcel_Shared_File::setUseUploadTempDirectory(false);
        self::assertSame(realpath(sys_get_temp_dir()), PHPExcel_Shared_File::sys_get_temp_dir());
    }

    public function testCodePagesAndPasswords(): void
    {
        self::assertSame(['CP1252', 'CP1251', 'ASCII', 'UTF-16LE', 'UTF-8', 'CP932', 'CP949'], array_map([PHPExcel_Shared_CodePage::class, 'NumberToName'], [1252, 1251, 367, 1200, 65001, 932, 949]));
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Shared_CodePage::NumberToName(720);
        }, 'Code page 720 not supported.');
        self::assertThrows(PHPExcel_Exception::class, static function () {
            PHPExcel_Shared_CodePage::NumberToName(12345);
        });
        self::assertSame(['DAA7', 'CE4B'], [PHPExcel_Shared_PasswordHasher::hashPassword('secret'), PHPExcel_Shared_PasswordHasher::hashPassword('')]);
    }

    public function testSettings(): void
    {
        self::assertSame(PHPExcel_Settings::ZIPARCHIVE, PHPExcel_Settings::getZipClass());
        self::assertTrue(PHPExcel_Settings::setZipClass(PHPExcel_Settings::PCLZIP));
        self::assertSame(PHPExcel_Settings::PCLZIP, PHPExcel_Settings::getZipClass());
        self::assertFalse(PHPExcel_Settings::setZipClass('Unzip'));
        PHPExcel_Settings::setZipClass(PHPExcel_Settings::ZIPARCHIVE);

        self::assertFalse(PHPExcel_Settings::setChartRendererName('crayons'));
        self::assertTrue(PHPExcel_Settings::setChartRenderer(PHPExcel_Settings::CHART_RENDERER_JPGRAPH, $this->directory()));
        self::assertSame([PHPExcel_Settings::CHART_RENDERER_JPGRAPH, $this->directory()], [PHPExcel_Settings::getChartRendererName(), PHPExcel_Settings::getChartRendererPath()]);
        self::assertFalse(PHPExcel_Settings::setChartRendererPath('/nowhere'));

        self::assertFalse(PHPExcel_Settings::setPdfRendererName('pen'));
        self::assertTrue(PHPExcel_Settings::setPdfRenderer(PHPExcel_Settings::PDF_RENDERER_MPDF, $this->directory()));
        self::assertSame([PHPExcel_Settings::PDF_RENDERER_MPDF, $this->directory()], [PHPExcel_Settings::getPdfRendererName(), PHPExcel_Settings::getPdfRendererPath()]);

        self::assertNotNull(PHPExcel_Settings::getLibXmlLoaderOptions());
        PHPExcel_Settings::setLibXmlLoaderOptions(LIBXML_NOCDATA);
        self::assertSame(LIBXML_NOCDATA, PHPExcel_Settings::getLibXmlLoaderOptions());
        PHPExcel_Settings::setLibXmlLoaderOptions(null);
        self::assertTrue(PHPExcel_Settings::setLocale('en_us'));
    }

    public function testCacheSettingsAreAccepted(): void
    {
        PHPExcel_CachedObjectStorageFactory::finalize();
        self::assertTrue(PHPExcel_Settings::setCacheStorageMethod(PHPExcel_CachedObjectStorageFactory::cache_in_memory_gzip));
        self::assertSame('MemoryGZip', PHPExcel_Settings::getCacheStorageMethod());
        self::assertSame('PHPExcel_CachedObjectStorage_MemoryGZip', PHPExcel_Settings::getCacheStorageClass());
        self::assertFalse(PHPExcel_CachedObjectStorageFactory::initialize('Cloud'));
        self::assertContains('Memory', PHPExcel_CachedObjectStorageFactory::getAllCacheStorageMethods());
        self::assertContains('Memory', PHPExcel_CachedObjectStorageFactory::getCacheStorageMethods());
        $sheet = (new PHPExcel())->getActiveSheet()->setCellValue('A1', 5);
        self::assertLike(5, $sheet->getCell('A1')->getValue());
        PHPExcel_CachedObjectStorageFactory::finalize();
        self::assertNull(PHPExcel_CachedObjectStorageFactory::getCacheStorageMethod());
    }
}
