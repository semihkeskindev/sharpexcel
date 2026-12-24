<?php

namespace SharpExcel\Tests\Compatibility;

use PHPExcel;
use PHPExcel_Comment;
use PHPExcel_Exception;
use PHPExcel_IOFactory;
use PHPExcel_RichText;
use PHPExcel_RichText_Run;
use PHPExcel_RichText_TextElement;
use PHPExcel_Style_Alignment;
use PHPExcel_Style_Color;
use SharpExcel\Tests\TestCase;

/** Rich text and comments */
final class TextTest extends TestCase
{
    public function testRichText(): void
    {
        $text = new PHPExcel_RichText();
        $text->createText('plain ');
        $bold = $text->createTextRun('bold');
        $bold->getFont()->setBold(true)->setColor(new PHPExcel_Style_Color('FFFF0000'));
        self::assertSame(['plain bold', 'plain bold'], [$text->getPlainText(), (string) $text]);
        [$first, $second] = $text->getRichTextElements();
        self::assertInstanceOf(PHPExcel_RichText_TextElement::class, $first);
        self::assertNull($first->getFont());
        self::assertSame([$bold, true], [$second, $second->getFont()->getBold()]);
        self::assertSame($text->getHashCode(), $text->getHashCode());
        $text->addText(new PHPExcel_RichText_Run('!'));
        self::assertSame('plain bold!', $text->getPlainText());
        $text->setRichTextElements([$first]);
        self::assertSame('plain ', $text->getPlainText());
        self::assertThrows(PHPExcel_Exception::class, static function () use ($text) {
            $text->setRichTextElements('text');
        }, 'Invalid PHPExcel_RichText_ITextElement[] array passed.');
        $run = new PHPExcel_RichText_Run('x');
        self::assertSame($run->getHashCode(), (new PHPExcel_RichText_Run('x'))->getHashCode());
        $run->setFont($bold->getFont());
        self::assertTrue($run->getFont()->getBold());
        self::assertNotSame($run->getHashCode(), (new PHPExcel_RichText_Run('x'))->getHashCode());
        self::assertSame($first->getHashCode(), (new PHPExcel_RichText_TextElement('plain '))->getHashCode());
    }

    public function testRichTextInACell(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet();
        $text = new PHPExcel_RichText();
        $text->createText('one ');
        $text->createTextRun('two')->getFont()->setItalic(true);
        $sheet->setCellValue('A1', $text);
        self::assertSame(['inlineStr', 'one two'], [$sheet->getCell('A1')->getDataType(), $sheet->getCell('A1')->getValue()->getPlainText()]);
        self::assertSame('one two', $sheet->getCell('A1')->getFormattedValue());

        foreach (['Excel2007' => 'xlsx', 'Excel5' => 'xls'] as $format => $extension) {
            $file = $this->temporary("text.$extension");
            PHPExcel_IOFactory::createWriter($sheet->getParent(), $format)->save($file);
            $read = PHPExcel_IOFactory::load($file)->getActiveSheet()->getCell('A1')->getValue();
            self::assertInstanceOf(PHPExcel_RichText::class, $read, $format);
            self::assertSame('one two', $read->getPlainText(), $format);
            self::assertTrue($read->getRichTextElements()[1]->getFont()->getItalic(), $format);
        }
    }

    public function testComments(): void
    {
        $sheet = (new PHPExcel())->getActiveSheet();
        $comment = $sheet->getComment('B2');
        self::assertSame(['Author', '', '96pt', '55.5pt', '59.25pt', '1.5pt', false, 'FFFFFFE1', 'general'], [
            $comment->getAuthor(), $comment->getText()->getPlainText(), $comment->getWidth(), $comment->getHeight(), $comment->getMarginLeft(), $comment->getMarginTop(),
            $comment->getVisible(), $comment->getFillColor()->getARGB(), $comment->getAlignment(),
        ]);
        $comment->setAuthor('Ann')->setWidth('200pt')->setHeight('80pt')->setMarginLeft('10pt')->setMarginTop('20pt')->setVisible(true)->setAlignment(PHPExcel_Style_Alignment::HORIZONTAL_CENTER);
        $comment->getFillColor()->setRGB('CCFFCC');
        $comment->getText()->createTextRun('first ')->getFont()->setBold(true);
        $comment->getText()->createTextRun('second');
        self::assertSame(['Ann', 'first second', '200pt', '80pt', '10pt', '20pt', true, 'FFCCFFCC', 'center'], [
            $comment->getAuthor(), (string) $comment, $comment->getWidth(), $comment->getHeight(), $comment->getMarginLeft(), $comment->getMarginTop(),
            $comment->getVisible(), $comment->getFillColor()->getARGB(), $comment->getAlignment(),
        ]);
        self::assertSame($comment->getHashCode(), $comment->getHashCode());
        self::assertNotSame($comment->getHashCode(), (new PHPExcel_Comment())->getHashCode());
        $file = $this->temporary('comment.xlsx');
        PHPExcel_IOFactory::createWriter($sheet->getParent(), 'Excel2007')->save($file);
        self::assertSame('first second', PHPExcel_IOFactory::load($file)->getActiveSheet()->getComment('B2')->getText()->getPlainText());

        $copy = clone $comment;
        $text = new PHPExcel_RichText();
        $text->createText('replaced');
        self::assertSame(['replaced', 'first second'], [$copy->setText($text)->getText()->getPlainText(), $comment->getText()->getPlainText()]);
    }
}
