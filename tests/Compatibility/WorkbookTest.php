<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_DocumentProperties;
use PHPExcel_DocumentSecurity;
use PHPExcel_Exception;
use PHPExcel_NamedRange;
use PHPExcel_Style;
use PHPExcel_Worksheet;
use SharpExcel\Tests\TestCase;

final class WorkbookTest extends TestCase
{
    private static function workbook(string ...$titles): PHPExcel
    {
        $workbook = new PHPExcel();
        foreach ($titles as $i => $title) {
            ($i === 0 ? $workbook->getActiveSheet() : $workbook->createSheet())->setTitle($title)->setCellValue('A1', $title);
        }

        return $workbook;
    }

    public function testAddingMovingAndRemovingSheets(): void
    {
        $workbook = self::workbook('One', 'Two', 'Three');
        self::assertLike(3, $workbook->getSheetCount());
        self::assertLike(0, $workbook->getActiveSheetIndex());
        $workbook->createSheet(0)->setTitle('First');
        self::assertSame(['First', 'One', 'Two', 'Three'], $workbook->getSheetNames());
        self::assertLike(1, $workbook->getActiveSheetIndex(), 'the active sheet stays the same one');

        self::assertSame('Three', $workbook->setActiveSheetIndex(3)->getTitle());
        self::assertSame('Two', $workbook->setActiveSheetIndexByName('Two')->getTitle());
        self::assertLike(2, $workbook->getActiveSheetIndex());
        self::assertLike(0, $workbook->setIndexByName('Three', 0));
        self::assertSame(['Three', 'First', 'One', 'Two'], $workbook->getSheetNames());
        self::assertSame('Three', $workbook->getSheet()->getTitle());
        self::assertLike(2, $workbook->getIndex($workbook->getSheetByName('One')));
        self::assertCount(4, $workbook->getAllSheets());

        $workbook->setActiveSheetIndex(3);
        $workbook->removeSheetByIndex(3);
        self::assertSame(['Three', 'First', 'One'], $workbook->getSheetNames());
        self::assertSame('One', $workbook->getActiveSheet()->getTitle());
        $workbook->removeSheetByIndex(0);
        $workbook->removeSheetByIndex(0);
        self::assertSame('One', $workbook->getSheet(0)->getCell('A1')->getValue());
    }

    public function testRemovingEverySheetAndStartingAgain(): void
    {
        $workbook = self::workbook('Old');
        $workbook->removeSheetByIndex(0);
        self::assertLike(0, $workbook->getSheetCount());
        self::assertSame([], $workbook->getSheetNames());
        $workbook->createSheet()->setTitle('New')->setCellValue('B2', 5);
        self::assertSame(['New'], $workbook->getSheetNames());
        self::assertSame('New', $workbook->setActiveSheetIndex(0)->getTitle());
        self::assertLike(5, $workbook->getActiveSheet()->getCell('B2')->getValue());
    }

    public function testSheetErrors(): void
    {
        $workbook = self::workbook('One', 'Two');
        $other = self::workbook('Other');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook) {
            $workbook->getSheet(2);
        }, 'Your requested sheet index: 2 is out of bounds. The actual number of sheets is 2.');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook) {
            $workbook->removeSheetByIndex(5);
        }, 'You tried to remove a sheet by the out of bounds index: 5. The actual number of sheets is 2.');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook) {
            $workbook->setActiveSheetIndex(7);
        }, 'You tried to set a sheet active by the out of bounds index: 7. The actual number of sheets is 2.');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook) {
            $workbook->setActiveSheetIndexByName('Three');
        }, 'Workbook does not contain sheet:Three');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook, $other) {
            $workbook->getIndex($other->getActiveSheet());
        }, 'Sheet does not exist');
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook) {
            $workbook->addSheet(new PHPExcel_Worksheet(null, 'Two'));
        }, "Workbook already contains a worksheet named 'Two'. Rename this worksheet first.");
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook, $other) {
            $workbook->addExternalSheet($other->getActiveSheet()->setTitle('One'));
        }, "Workbook already contains a worksheet named 'One'. Rename the external sheet first.");
        self::assertNull($workbook->getSheetByName('Three'));
    }

    public function testSheetsAreFoundByCodeName(): void
    {
        $workbook = self::workbook('One', 'Two');
        self::assertFalse($workbook->sheetCodeNameExists('Report'));
        $workbook->getSheet(1)->setCodeName('Report');
        self::assertTrue($workbook->sheetCodeNameExists('Report'));
        self::assertSame('Two', $workbook->getSheetByCodeName('Report')->getTitle());
        self::assertNull($workbook->getSheetByCodeName('Nothing'));
        self::assertTrue($workbook->getSheet(1)->hasCodeName());
        self::assertSame('Report', $workbook->getSheet(1)->getCodeName());
    }

    public function testNamedRanges(): void
    {
        $workbook = self::workbook('One', 'Two');
        [$one, $two] = $workbook->getAllSheets();
        self::assertTrue($workbook->addNamedRange(new PHPExcel_NamedRange('Both', $one, 'A1:A2')));
        $workbook->addNamedRange(new PHPExcel_NamedRange('Local', $two, 'B1', true, $two));
        self::assertCount(2, $workbook->getNamedRanges());
        self::assertSame('A1:A2', $workbook->getNamedRange('Both')->getRange());
        self::assertSame('A1:A2', $workbook->getNamedRange('Both', $two)->getRange());
        self::assertNull($workbook->getNamedRange('Local'));
        $local = $workbook->getNamedRange('Local', $two);
        self::assertSame(['Local', 'B1', true, 'Two', 'Two'], [
            $local->getName(), $local->getRange(), $local->getLocalOnly(), $local->getWorksheet()->getTitle(), $local->getScope()->getTitle(),
        ]);
        $workbook->removeNamedRange('Local', $two);
        self::assertNull($workbook->getNamedRange('Local', $two));
        $workbook->removeNamedRange('Both');
        self::assertCount(0, $workbook->getNamedRanges());

        self::assertThrows(PHPExcel_Exception::class, static function () use ($one) {
            new PHPExcel_NamedRange(null, $one, null);
        }, 'Parameters can not be null.');
    }

    public function testChangingANamedRange(): void
    {
        $workbook = self::workbook('One', 'Two');
        [$one, $two] = $workbook->getAllSheets();
        $one->fromArray([[1], [2], [3]], null, 'B1');
        $two->fromArray([[10], [20]], null, 'B1');
        $workbook->addNamedRange($name = new PHPExcel_NamedRange('Numbers', $one, 'B1:B2'));
        $one->setCellValue('D1', '=SUM(Numbers)');
        self::assertLike(3, $one->getCell('D1')->getCalculatedValue());
        $name->setRange('B1:B3');
        self::assertSame('B1:B3', $workbook->getNamedRange('Numbers')->getRange());
        $name->setWorksheet($two)->setRange('B1:B2')->setName('Others');
        self::assertSame(['Others', 'Two'], [$name->getName(), $name->getWorksheet()->getTitle()]);
        self::assertSame('B1:B2', PHPExcel_NamedRange::resolveRange('Others', $one)->getRange());
        self::assertFalse($name->getLocalOnly());
        $name->setLocalOnly(true)->setScope($one);
        self::assertSame([true, 'One'], [$name->getLocalOnly(), $name->getScope()->getTitle()]);
    }

    public function testMovingASheetToAnotherWorkbook(): void
    {
        $from = self::workbook('One', 'Two');
        $from->getSheet(0)->getStyle('A1')->getFont()->setItalic(true)->setSize(20);
        $from->getSheet(0)->setCellValue('A2', '=LEN(A1)');
        $to = self::workbook('Target');
        $sheet = $to->addExternalSheet($from->getSheet(0), 0);
        self::assertLike(1, $to->getActiveSheetIndex(), 'the active sheet stays the same one');
        self::assertSame('One', $sheet->getTitle());
        self::assertSame(['One', 'Target'], $to->getSheetNames());
        self::assertSame(['Two'], $from->getSheetNames());
        self::assertTrue($to->getSheet(0)->getStyle('A1')->getFont()->getItalic());
        self::assertLike(20, $to->getSheet(0)->getStyle('A1')->getFont()->getSize());
        self::assertLike(3, $to->getSheet(0)->getCell('A2')->getCalculatedValue());
        self::assertSame($to, $sheet->getParent());
    }

    public function testStyleTables(): void
    {
        $workbook = self::workbook('One');
        $workbook->getActiveSheet()->getStyle('A1')->getFont()->setBold(true);
        $styles = $workbook->getCellXfCollection();
        self::assertGreaterThanOrEqual(2, count($styles));
        $index = $workbook->getActiveSheet()->getCell('A1')->getXfIndex();
        $style = $workbook->getCellXfByIndex($index);
        self::assertTrue($style->getFont()->getBold());
        self::assertTrue($workbook->getCellXfByHashCode($style->getHashCode())->getFont()->getBold());
        self::assertFalse($workbook->getCellXfByHashCode('nothing'));
        self::assertTrue($workbook->cellXfExists($style));

        $added = new PHPExcel_Style();
        $added->getFont()->setSize(33);
        $workbook->addCellXf($added);
        $workbook->getActiveSheet()->getCell('B1')->setXfIndex($added->getIndex());
        self::assertLike(33, $workbook->getActiveSheet()->getStyle('B1')->getFont()->getSize());

        self::assertInstanceOf(PHPExcel_Style::class, $workbook->getCellXfSupervisor());
        self::assertGreaterThanOrEqual(1, count($workbook->getCellStyleXfCollection()));
        self::assertInstanceOf(PHPExcel_Style::class, $first = $workbook->getCellStyleXfByIndex(0));
        self::assertNotFalse($workbook->getCellStyleXfByHashCode($first->getHashCode()));
        self::assertFalse($workbook->getCellStyleXfByHashCode('nothing'));
        $workbook->addCellStyleXf(new PHPExcel_Style());
        $workbook->garbageCollect();
        self::assertTrue($workbook->getActiveSheet()->getStyle('A1')->getFont()->getBold());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($workbook) {
            $workbook->removeCellXfByIndex(5000);
        });
    }

    public function testDefaultStyle(): void
    {
        $workbook = self::workbook('One');
        $workbook->getDefaultStyle()->getFont()->setName('Arial')->setSize(9);
        self::assertSame('Arial', $workbook->getActiveSheet()->getStyle('C3')->getFont()->getName());
        self::assertLike(9, $workbook->createSheet()->getStyle('A1')->getFont()->getSize());
        self::assertSame('Arial', $workbook->getActiveSheet()->getDefaultStyle()->getFont()->getName());
        $style = new PHPExcel_Style();
        $style->getFont()->setName('Verdana');
        $workbook->getActiveSheet()->setDefaultStyle($style);
        self::assertSame('Verdana', $workbook->getDefaultStyle()->getFont()->getName());
    }

    public function testMacrosAndRibbonAreKept(): void
    {
        $workbook = self::workbook('One');
        self::assertFalse($workbook->hasMacros());
        self::assertFalse($workbook->hasMacrosCertificate());
        $workbook->setMacrosCode('code');
        $workbook->setMacrosCertificate('certificate');
        self::assertSame([true, 'code', true, 'certificate'], [
            $workbook->hasMacros(), $workbook->getMacrosCode(), $workbook->hasMacrosCertificate(), $workbook->getMacrosCertificate(),
        ]);
        $workbook->discardMacros();
        self::assertSame([false, null, null], [$workbook->hasMacros(), $workbook->getMacrosCode(), $workbook->getMacrosCertificate()]);
        $workbook->setHasMacros(true);
        self::assertTrue($workbook->hasMacros());

        self::assertFalse($workbook->hasRibbon());
        $workbook->setRibbonXMLData('customUI/customUI.xml', '<customUI/>');
        self::assertTrue($workbook->hasRibbon());
        self::assertSame(['target' => 'customUI/customUI.xml', 'data' => '<customUI/>'], $workbook->getRibbonXMLData());
        self::assertSame('<customUI/>', $workbook->getRibbonXMLData('data'));
        self::assertSame('customUI/customUI.xml', $workbook->getRibbonXMLData('target'));
        $workbook->setRibbonXMLData();
        self::assertFalse($workbook->hasRibbon());

        self::assertFalse($workbook->hasRibbonBinObjects());
        $workbook->setRibbonBinObjects(['a' => 'images/a.png'], ['images/a.png' => 'bytes']);
        self::assertTrue($workbook->hasRibbonBinObjects());
        self::assertSame(['names' => ['a' => 'images/a.png'], 'data' => ['images/a.png' => 'bytes']], $workbook->getRibbonBinObjects());
        self::assertSame(['a' => 'images/a.png'], $workbook->getRibbonBinObjects('names'));
        self::assertSame(['images/a.png' => 'bytes'], $workbook->getRibbonBinObjects('data'));
        $workbook->setRibbonBinObjects();
        self::assertNull($workbook->getRibbonBinObjects());
    }

    public function testPropertiesAndSecurityCanBeReplaced(): void
    {
        $workbook = self::workbook('One');
        $properties = new PHPExcel_DocumentProperties();
        $properties->setTitle('Replaced');
        $workbook->setProperties($properties);
        self::assertSame('Replaced', $workbook->getProperties()->getTitle());
        $security = new PHPExcel_DocumentSecurity();
        self::assertFalse($security->isSecurityEnabled());
        $security->setLockWindows(true)->setLockRevision(true)->setWorkbookPassword('secret');
        $workbook->setSecurity($security);
        self::assertSame([true, false, true, true], [
            $workbook->getSecurity()->getLockWindows(), $workbook->getSecurity()->getLockStructure(),
            $workbook->getSecurity()->getLockRevision(), $workbook->getSecurity()->isSecurityEnabled(),
        ]);
        self::assertSame('DAA7', $security->getWorkbookPassword());
        self::assertSame('ABCD', $security->setWorkbookPassword('ABCD', true)->getWorkbookPassword());
        self::assertSame('DAA7', $security->setRevisionsPassword('secret')->getRevisionsPassword());
        self::assertSame('1234', $security->setRevisionsPassword('1234', true)->getRevisionsPassword());
        self::assertNotNull($workbook->getCalculationEngine());
    }

    public function testDocumentProperties(): void
    {
        $properties = (new PHPExcel())->getProperties();
        foreach (['Creator', 'LastModifiedBy', 'Title', 'Description', 'Subject', 'Keywords', 'Category', 'Company', 'Manager'] as $name) {
            self::assertSame("a $name", $properties->{"set$name"}("a $name")->{"get$name"}());
        }
        $properties->setCreated('2020-05-17T10:00:00Z')->setModified(1600000000);
        self::assertSame('2020-05-17', gmdate('Y-m-d', $properties->getCreated()));
        self::assertLike(1600000000, $properties->getModified());
        self::assertEqualsWithDelta(time(), $properties->setCreated(null)->getCreated(), 5);

        foreach ([['text', 'x', 's'], ['whole', 7, 'i'], ['decimal', 1.5, 'f'], ['yes', true, 'b']] as [$name, $value, $type]) {
            $properties->setCustomProperty($name, $value);
            self::assertTrue($properties->isCustomPropertySet($name));
            self::assertLike($value, $properties->getCustomPropertyValue($name));
            self::assertSame($type, $properties->getCustomPropertyType($name));
        }
        $properties->setCustomProperty('day', 1600000000, 'd');
        self::assertSame('d', $properties->getCustomPropertyType('day'));
        self::assertSame(['text', 'whole', 'decimal', 'yes', 'day'], $properties->getCustomProperties());
        self::assertFalse($properties->isCustomPropertySet('missing'));
        self::assertNull($properties->getCustomPropertyValue('missing'));

        foreach ([['12', 'i4', 12, 'i'], ['1.5', 'r8', 1.5, 'f'], ['true', 'bool', true, 'b'], ['x', 'lpwstr', 'x', 's'], ['', 'empty', '', 's'], ['5', 'null', null, 's'], ['-5', 'ui4', 5, 'i'], ['x', 'blob', 'x', 'u']] as [$text, $type, $value, $kind]) {
            self::assertLike($value, PHPExcel_DocumentProperties::convertProperty($text, $type), $type);
            self::assertSame($kind, PHPExcel_DocumentProperties::convertPropertyType($type), $type);
        }
        self::assertSame('2020-05-17', gmdate('Y-m-d', PHPExcel_DocumentProperties::convertProperty('2020-05-17T10:00:00Z', 'filetime')));
        self::assertSame('d', PHPExcel_DocumentProperties::convertPropertyType('date'));
    }
}
