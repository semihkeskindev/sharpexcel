#include "core/text_width.hpp"

#include <algorithm>
#include <cmath>

#include "util/text.hpp"

namespace sharpexcel::detail {

namespace {

/// Character width as a percentage of the font size (for a narrow sans-serif).
double characterWidth(char32_t c) noexcept {
    // Accented Latin letters are as wide as their base letters.
    switch (c) {
        case U'ı':
        case U'İ':
        case U'í':
        case U'ì':
        case U'î':
        case U'ï': return 24;
        case U'ğ': return 47;
        case U'ş': return 39;
        case U'ç': return 42;
        case U'Ş': return 46;
        case U'Ğ': return 63;
        default: break;
    }
    if (c >= 0x1100 &&
        (c <= 0x11FF || (c >= 0x2E80 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFF60) ||
            c >= 0x1F300))
        return 100;  // East Asian characters and emoji
    if (c >= 0x80) return c >= 0xC0 && c <= 0xDE ? 60 : 52;
    if (c >= '0' && c <= '9') return 51;
    static constexpr char narrow[] = " .,:;'|!il()[]{}jI";
    if (c < 0x80 && std::string_view(narrow).find(static_cast<char>(c)) != std::string_view::npos) return 27;
    static constexpr char slim[] = "tfr-/\\\"`*J";
    if (std::string_view(slim).find(static_cast<char>(c)) != std::string_view::npos) return 35;
    if (c == 'm' || c == 'M') return 83;
    if (c == 'W' || c == '@') return 89;
    if (c == 'w' || c == '%') return 72;
    if (c == 's' || c == 'c' || c == 'z' || c == 'x' || c == 'k' || c == 'v' || c == 'y') return 44;
    if (c >= 'a' && c <= 'z') return 52;
    if (std::string_view("EFLPSTYZ").find(static_cast<char>(c)) != std::string_view::npos) return 50;
    if (std::string_view("DGHNOQU").find(static_cast<char>(c)) != std::string_view::npos) return 65;
    return 56;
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
            line += metrics.fixed ? pixels * metrics.scale : pixels * metrics.scale * characterWidth(c) / 100;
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
