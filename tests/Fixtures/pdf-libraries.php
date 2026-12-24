<?php

// Stand-ins for the PDF libraries that are not installed: the "PDF" they produce is a list of the calls they received.

namespace Mpdf {
    if (!class_exists(Mpdf::class)) {
        class Mpdf
        {
            /** @var array */
            private $calls;

            public function __construct(array $config = [])
            {
                $this->calls = ['config' => $config];
            }

            public function SetTitle(string $title): void
            {
                $this->calls['title'] = $title;
            }

            public function WriteHTML(string $html): void
            {
                $this->calls['html'] = $html;
            }

            public function Output(string $name, string $destination): string
            {
                return '%PDF-' . json_encode($this->calls + ['destination' => $destination]);
            }
        }
    }
}

namespace Dompdf {
    if (!class_exists(Dompdf::class)) {
        class Dompdf
        {
            /** @var array */
            private $calls;

            public function __construct(array $options = [])
            {
                $this->calls = ['config' => $options];
            }

            public function getFontMetrics(): self
            {
                return $this;
            }

            public function getFamily(string $family): ?array
            {
                return in_array(strtolower($family), ['dejavu sans', 'helvetica', 'installed'], true) ? ['normal' => 'file'] : null;
            }

            public function loadHtml(string $html, string $encoding): void
            {
                $this->calls += ['html' => $html, 'encoding' => $encoding];
            }

            public function setPaper(array $paper): void
            {
                $this->calls['paper'] = $paper;
            }

            public function render(): void
            {
                $this->calls['rendered'] = true;
            }

            public function output(): string
            {
                return '%PDF-' . json_encode($this->calls);
            }
        }
    }
}

namespace {
    if (!class_exists(TCPDF::class)) {
        class TCPDF
        {
            /** @var array */
            private $calls;

            public function __construct(string $orientation, string $unit, array $format)
            {
                $this->calls = ['config' => [$orientation, $unit, $format], 'fonts' => []];
            }

            public function setPrintHeader(bool $on): void
            {
                $this->calls['header'] = $on;
            }

            public function setPrintFooter(bool $on): void
            {
                $this->calls['footer'] = $on;
            }

            public function SetFont(string $family): void
            {
                $this->calls['fonts'][] = $family;
            }

            public function getFontFamilyName(string $family): string
            {
                return $family === 'Installed' ? 'installed' : 'helvetica';
            }

            public function SetTitle(string $title): void
            {
                $this->calls['title'] = $title;
            }

            public function AddPage(): void
            {
                $this->calls['pages'] = ($this->calls['pages'] ?? 0) + 1;
            }

            public function writeHTML(string $html): void
            {
                $this->calls['html'] = $html;
            }

            public function Output(string $name, string $destination): string
            {
                return '%PDF-' . json_encode($this->calls + ['destination' => $destination]);
            }
        }
    }
}
