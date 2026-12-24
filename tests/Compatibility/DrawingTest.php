<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Exception;
use PHPExcel_IOFactory;
use PHPExcel_Style_Color;
use PHPExcel_Worksheet_Drawing;
use PHPExcel_Worksheet_Drawing_Shadow;
use PHPExcel_Worksheet_MemoryDrawing;
use SharpExcel\Tests\TestCase;

final class DrawingTest extends TestCase
{
    /** Pictures of 3 × 2 pixels */
    private const PICTURES = [
        'png' => 'iVBORw0KGgoAAAANSUhEUgAAAAMAAAACCAIAAAASFvFNAAAADklEQVR4nGP4DwYMEAoAU7oL9QLfCWAAAAAASUVORK5CYII=',
        'gif' => 'R0lGODlhAwACAIAAAP8AAAAAACwAAAAAAwACAAACAoRRADs=',
        'jpg' => '/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAMCAgICAgMCAgIDAwMDBAYEBAQEBAgGBgUGCQgKCgkICQkKDA8MCgsOCwkJDRENDg8QEBEQCgwSExIQEw8QEBD/wAALCAACAAMBAREA/8QAFAABAAAAAAAAAAAAAAAAAAAACP/EABQQAQAAAAAAAAAAAAAAAAAAAAD/2gAIAQEAAD8AVN//2Q==',
    ];

    private function picture(string $type = 'png'): string
    {
        $file = $this->temporary("picture.$type");
        file_put_contents($file, base64_decode(self::PICTURES[$type]));

        return $file;
    }

    public function testNamesAndPosition(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet();
        $drawing = new PHPExcel_Worksheet_Drawing();
        self::assertLike(['', '', 'A1', 0, 0, 0, null], [
            $drawing->getName(), $drawing->getDescription(), $drawing->getCoordinates(), $drawing->getOffsetX(), $drawing->getOffsetY(), $drawing->getRotation(), $drawing->getWorksheet(),
        ]);
        $drawing->setName('Logo')->setDescription('our logo')->setPath($path = $this->picture())->setCoordinates('B5')->setOffsetX(4)->setOffsetY(6)->setRotation(30)->setWorksheet($sheet);
        self::assertLike(['Logo', 'our logo', 'B5', 4, 6, 30, 3, 2], [
            $drawing->getName(), $drawing->getDescription(), $drawing->getCoordinates(), $drawing->getOffsetX(), $drawing->getOffsetY(), $drawing->getRotation(),
            $drawing->getWidth(), $drawing->getHeight(),
        ]);
        self::assertSame([$path, 'picture.png', 'png'], [$drawing->getPath(), $drawing->getFilename(), $drawing->getExtension()]);
        self::assertStringEndsWith('.png', $drawing->getIndexedFilename());
        self::assertSame([$drawing], $sheet->getDrawingCollection()->getArrayCopy());
        self::assertGreaterThan(0, $drawing->getImageIndex());
        self::assertSame($drawing->getHashCode(), $drawing->getHashCode());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($drawing) {
            $drawing->setPath('/nowhere/missing.png');
        }, 'File /nowhere/missing.png not found!');
        self::assertSame('/nowhere/missing.png', $drawing->setPath('/nowhere/missing.png', false)->getPath());
    }

    public function testSize(): void
    {
        $drawing = (new PHPExcel_Worksheet_Drawing())->setPath($this->picture());
        self::assertTrue($drawing->getResizeProportional());
        self::assertLike([30, 20], [$drawing->setWidth(30)->getWidth(), $drawing->getHeight()]);
        self::assertLike([60, 40], [$drawing->setHeight(40)->getWidth(), $drawing->getHeight()]);
        $drawing->setWidthAndHeight(90, 300);
        self::assertLike([90, 60], [$drawing->getWidth(), $drawing->getHeight()], 'fits into the box');
        $drawing->setWidthAndHeight(500, 20);
        self::assertLike([30, 20], [$drawing->getWidth(), $drawing->getHeight()]);
        $drawing->setResizeProportional(false)->setWidth(100)->setHeight(10);
        self::assertLike([100, 10], [$drawing->getWidth(), $drawing->getHeight()]);
    }

    public function testMovingToAnotherSheet(): void
    {
        $workbook = new PHPExcel();
        $one = $workbook->getActiveSheet();
        $two = $workbook->createSheet();
        $drawing = (new PHPExcel_Worksheet_Drawing())->setPath($this->picture())->setWorksheet($one);
        self::assertThrows(PHPExcel_Exception::class, static function () use ($drawing, $two) {
            $drawing->setWorksheet($two);
        }, 'A PHPExcel_Worksheet has already been assigned. Drawings can only exist on one PHPExcel_Worksheet.');
        $drawing->setWorksheet($two, true);
        self::assertSame($two, $drawing->getWorksheet());
        self::assertSame([0, 1], [count($one->getDrawingCollection()), count($two->getDrawingCollection())]);
    }

    public function testShadow(): void
    {
        $drawing = new PHPExcel_Worksheet_Drawing();
        $shadow = $drawing->getShadow();
        self::assertLike([false, 6, 2, 0, 'br', 50, 'FF000000'], [
            $shadow->getVisible(), $shadow->getBlurRadius(), $shadow->getDistance(), $shadow->getDirection(), $shadow->getAlignment(), $shadow->getAlpha(), $shadow->getColor()->getARGB(),
        ]);
        $shadow->setVisible(true)->setBlurRadius(1)->setDistance(3)->setDirection(45)->setAlignment(PHPExcel_Worksheet_Drawing_Shadow::SHADOW_TOP_LEFT)->setAlpha(70)
            ->setColor(new PHPExcel_Style_Color('FF112233'));
        self::assertLike([true, 1, 3, 45, 'tl', 70, 'FF112233'], [
            $shadow->getVisible(), $shadow->getBlurRadius(), $shadow->getDistance(), $shadow->getDirection(), $shadow->getAlignment(), $shadow->getAlpha(), $shadow->getColor()->getARGB(),
        ]);
        self::assertNotSame($shadow->getHashCode(), (new PHPExcel_Worksheet_Drawing_Shadow())->getHashCode());
        $drawing->setShadow($other = new PHPExcel_Worksheet_Drawing_Shadow());
        self::assertSame($other, $drawing->getShadow());
    }

    public function testPicturesDrawnInMemory(): void
    {
        $image = imagecreatetruecolor(12, 8);
        $drawing = new PHPExcel_Worksheet_MemoryDrawing();
        self::assertSame(['imagepng', 'image/png', null], [$drawing->getRenderingFunction(), $drawing->getMimeType(), $drawing->getImageResource()]);
        $drawing->setImageResource($image)->setRenderingFunction(PHPExcel_Worksheet_MemoryDrawing::RENDERING_JPEG)->setMimeType(PHPExcel_Worksheet_MemoryDrawing::MIMETYPE_JPEG);
        self::assertSame([$image, 'imagejpeg', 'image/jpeg', 12, 8], [
            $drawing->getImageResource(), $drawing->getRenderingFunction(), $drawing->getMimeType(), $drawing->getWidth(), $drawing->getHeight(),
        ]);
        self::assertStringEndsWith('.jpeg', $drawing->getIndexedFilename());
        $drawing->setWorksheet((new PHPExcel())->getActiveSheet());
        self::assertSame($drawing->getHashCode(), $drawing->getHashCode());
    }

    public function testPicturesInFiles(): void
    {
        $workbook = new PHPExcel();
        $sheet = $workbook->getActiveSheet()->setCellValue('A1', 'x');
        foreach (array_keys(self::PICTURES) as $i => $type) {
            (new PHPExcel_Worksheet_Drawing())->setName("a $type")->setPath($this->picture($type))->setCoordinates('B' . (2 + 10 * $i))->setWidth(60)->setWorksheet($sheet);
        }
        (new PHPExcel_Worksheet_MemoryDrawing())->setName('drawn')->setImageResource(imagecreatetruecolor(12, 8))->setCoordinates('H3')->setWorksheet($sheet);
        foreach (['Excel2007' => 'xlsx', 'Excel5' => 'xls'] as $format => $extension) {
            $file = $this->temporary("pictures.$extension");
            PHPExcel_IOFactory::createWriter($workbook, $format)->save($file);
            $drawings = PHPExcel_IOFactory::load($file)->getActiveSheet()->getDrawingCollection()->getArrayCopy();
            self::assertCount(4, $drawings, $format);
            $found = [];
            foreach ($drawings as $drawing) {
                $found[$drawing->getCoordinates()] = [(int) round($drawing->getWidth()), (int) round($drawing->getHeight())];
            }
            ksort($found);
            self::assertSame(['B12', 'B2', 'B22', 'H3'], array_keys($found), $format);
            self::assertEqualsWithDelta([60, 40], $found['B2'], 6, $format);  // PHPExcel loses a few pixels in xls
            self::assertEqualsWithDelta([12, 8], $found['H3'], 2, $format);
        }
    }

    public function testDrawingsMoveWithTheCells(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet()->setCellValue('C9', 1);
        $drawing = (new PHPExcel_Worksheet_Drawing())->setPath($this->picture())->setCoordinates('B5')->setWorksheet($sheet);
        $sheet->insertNewRowBefore(2, 3);
        self::assertSame('B8', $drawing->getCoordinates());
    }
}
