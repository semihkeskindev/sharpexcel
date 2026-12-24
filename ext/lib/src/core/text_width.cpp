#include "core/text_width.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "util/text.hpp"

namespace sharpexcel::detail {

namespace {

/// Widths of the characters from U+0020 to U+007E in Calibri, in thousandths of the font size.
constexpr std::uint16_t kWidths[] = {226, 326, 401, 498, 507, 715, 682, 221, 303, 303, 498, 498, 250, 306, 252, 386,
    507, 507, 507, 507, 507, 507, 507, 507, 507, 507, 268, 268, 498, 498, 498, 463, 894, 579, 544, 533, 615, 488, 459,
    631, 623, 252, 319, 520, 420, 855, 646, 662, 517, 673, 543, 459, 487, 642, 567, 890, 519, 487, 468, 307, 386, 307,
    498, 498, 291, 479, 525, 423, 525, 498, 305, 471, 525, 229, 239, 455, 229, 799, 525, 527, 525, 525, 349, 391, 335,
    525, 452, 715, 433, 453, 395, 314, 460, 314, 498};

/// Other letters are as wide as these: accented Latin (from U+00C0), Greek (U+0391) and Cyrillic (U+0400).
constexpr std::string_view kLatin =
    "AAAAAAmCEEEEIIIIHNOOOOOeOUUUUYPoaaaaaamceeeeiiiibnoooooeouuuuyby"
    "AaAaAaCcCcCcCcDVHBEeEeEeEeEeGgGgGgGgHhOCIiIiIiIiIiVZJjKkkLlLlLIB"
    "sxINnNnNnAGbOoOoOoMMRrRrRrSsSsSsSsTtTtTrUuUuUuUuUuUuWwYyYZzZzZzj";
constexpr std::string_view kGreek = "ABLVEZHOIKAMNEOHPoFTTmXwOITVkCIRVCvbkrCCIkFBvsoBPLCsRNcwwIRoRw";
constexpr std::string_view kCyrillic =
    "EEHxBFIIJMWDRUoHACBxNEmgUURDMHOHPCTowXUVMWDmCBWB"
    "aCarVeQcRRZPQCoKbcsyHxRZwwCOgvwgeeRrvsiijwmCZRyb";

static_assert(kLatin.size() == 0x180 - 0xC0 && kGreek.size() == 0x3CF - 0x391 && kCyrillic.size() == 0x60);

/// Character width in thousandths of the font size
int characterWidth(char32_t c) noexcept {
    for (const auto& [first, letters] :
        {std::pair(U'\u00C0', kLatin), std::pair(U'\u0391', kGreek), std::pair(U'\u0400', kCyrillic)})
        if (c >= first && c - first < letters.size()) c = static_cast<char32_t>(letters[c - first]);
    if (c == 0xA0) c = ' ';
    if (c >= 0x20 && c < 0x7F) return kWidths[c - 0x20];
    if (c < 0x20 || (c >= 0x300 && c <= 0x36F) || (c >= 0x200B && c <= 0x200F)) return 0;  // marks without a width
    if (c >= 0x1100 &&
        (c <= 0x11FF || (c >= 0x2E80 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFF60) ||
            c >= 0x1F300))
        return 1000;  // East Asian characters and emoji
    return 520;
}

struct Metrics {
    double scale;
    bool fixed;
};

/// Width of well-known fonts relative to Calibri.
Metrics metricsOf(const Font& font) {
    const std::string name = text::lower(font.name);
    const auto has = [&](std::string_view part) { return name.find(part) != std::string::npos; };
    if (has("courier") || has("consolas") || has("mono")) return {has("consolas") ? 0.55 : 0.6, true};
    if (has("verdana")) return {1.24, false};
    if (has("arial narrow")) return {0.91, false};
    if (has("arial") || has("helvetica") || has("liberation sans") || has("roboto") || has("aptos"))
        return {1.1, false};
    if (has("tahoma") || has("segoe")) return {1.08, false};
    if (has("cambria") || has("georgia")) return {1.09, false};
    return {1.0, false};
}

}  // namespace

double textWidth(std::string_view value, const Font& font) {
    const Metrics metrics = metricsOf(font);
    const double pixels = font.size * 96 / 72;
    double widest = 0;
    double line = 0;
    for (std::size_t i = 0; i < value.size();) {
        const char32_t c = text::decodeUtf8(value, i);
        if (c == '\n') {
            widest = std::max(widest, line);
            line = 0;
        } else {
            line += metrics.fixed ? pixels * metrics.scale : pixels * metrics.scale * characterWidth(c) / 1000;
        }
    }
    widest = std::max(widest, line);
    if (font.bold && !metrics.fixed) widest *= 1.06;
    if (font.superscript || font.subscript) widest *= 0.7;
    return std::ceil(widest);
}

double richTextWidth(const RichText& value, const Font& base) {
    double widest = 0;
    double line = 0;
    for (const RichText::Run& run : value.runs()) {
        const Font& font = run.font ? *run.font : base;
        const auto lines = text::split(run.text, '\n');
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) {
                widest = std::max(widest, line);
                line = 0;
            }
            line += textWidth(lines[i], font);
        }
    }
    return std::max(widest, line);
}

double maxDigitWidth(const Font& font) {
    const Metrics metrics = metricsOf(font);
    const double em = metrics.fixed ? metrics.scale : 0.507 * metrics.scale;
    return std::max(1.0, std::round(font.size * 96 / 72 * em));
}

}  // namespace sharpexcel::detail
