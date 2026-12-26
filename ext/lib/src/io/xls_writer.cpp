// Writer for Excel 97-2003 (.xls, BIFF8).
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "core/palette.hpp"
#include "io/biff.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "io/ooxml.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/deflate.hpp"
#include "util/gif.hpp"
#include "util/guard.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"

namespace sharpexcel {

using namespace biff;

namespace {

// Record numbers in use
enum : unsigned {
    kFormula = 0x0006,
    kEof = 0x000A,
    kCalcCount = 0x000C,
    kCalcMode = 0x000D,
    kPrecision = 0x000E,
    kRefMode = 0x000F,
    kDelta = 0x0010,
    kIteration = 0x0011,
    kProtect = 0x0012,
    kPassword = 0x0013,
    kHeader = 0x0014,
    kFooter = 0x0015,
    kExternSheet = 0x0017,
    kName = 0x0018,
    kWindowProtect = 0x0019,
    kVerticalBreaks = 0x001A,
    kHorizontalBreaks = 0x001B,
    kNote = 0x001C,
    kSelection = 0x001D,
    kDateMode = 0x0022,
    kExternName = 0x0023,
    kLeftMargin = 0x0026,
    kRightMargin = 0x0027,
    kTopMargin = 0x0028,
    kBottomMargin = 0x0029,
    kPrintHeaders = 0x002A,
    kPrintGridlines = 0x002B,
    kFont = 0x0031,
    kContinue = 0x003C,
    kWindow1 = 0x003D,
    kPane = 0x0041,
    kCodePage = 0x0042,
    kDefaultColumnWidth = 0x0055,
    kObj = 0x005D,
    kSaveRecalc = 0x005F,
    kObjectProtect = 0x0063,
    kColumnInfo = 0x007D,
    kGuts = 0x0080,
    kWsBool = 0x0081,
    kGridSet = 0x0082,
    kHCenter = 0x0083,
    kVCenter = 0x0084,
    kBoundSheet = 0x0085,
    kCountry = 0x008C,
    kPalette = 0x0092,
    kStandardWidth = 0x0099,
    kAutoFilterInfo = 0x009D,
    kScale = 0x00A0,
    kSetup = 0x00A1,
    kScenarioProtect = 0x00DD,
    kXf = 0x00E0,
    kMergedCells = 0x00E5,
    kDrawingGroup = 0x00EB,
    kDrawing = 0x00EC,
    kSst = 0x00FC,
    kLabelSst = 0x00FD,
    kSupBook = 0x01AE,
    kConditionalFormat = 0x01B0,
    kConditionalRule = 0x01B1,
    kValidations = 0x01B2,
    kTextObject = 0x01B6,
    kHyperlink = 0x01B8,
    kValidation = 0x01BE,
    kDimensions = 0x0200,
    kBlank = 0x0201,
    kNumber = 0x0203,
    kBoolError = 0x0205,
    kString = 0x0207,
    kRow = 0x0208,
    kArray = 0x0221,
    kDefaultRowHeight = 0x0225,
    kWindow2 = 0x023E,
    kStyle = 0x0293,
    kFormat = 0x041E,
    kHyperlinkTip = 0x0800,
    kBof = 0x0809,
    kSheetExt = 0x0862
};

class Stream {
public:
    void record(unsigned id, std::string_view data) {
        const std::size_t first = std::min(data.size(), kMaxRecord);
        header(id, first);
        out_ += data.substr(0, first);
        for (std::size_t at = first; at < data.size(); at += kMaxRecord) {
            const std::string_view part = data.substr(at, kMaxRecord);
            header(kContinue, part.size());
            out_ += part;
        }
    }
    void record(unsigned id, const Bytes& data) { record(id, data.str()); }
    void word(unsigned id, unsigned value) { record(id, Bytes().u16(value)); }
    std::size_t size() const noexcept { return out_.size(); }
    std::string& str() noexcept { return out_; }

private:
    void header(unsigned id, std::size_t length) { out_ += Bytes().u16(id).u16(static_cast<unsigned>(length)).str(); }
    std::string out_;
};

/// Palette of 56 colors: looks among the standard colors first, otherwise replaces an unused slot.
class Palette {
public:
    explicit Palette(const Theme& theme) : theme_(theme) {
        std::copy(std::begin(detail::kIndexedColors) + 8, std::end(detail::kIndexedColors), colors_);
    }
    /// Color number; returns automatic for the automatic color.
    unsigned index(const Color& color, unsigned automatic) {
        if (color.isAuto() || (color.kind == Color::Kind::Indexed && color.value >= 64)) return automatic;
        const std::uint32_t argb = color.resolve(theme_.colors.data()) | 0xFF000000u;
        const auto known = map_.find(argb);
        if (known != map_.end()) return known->second;
        for (unsigned i = 0; i < 56; ++i) {
            if (colors_[i] == argb) return use(argb, i);
        }
        for (unsigned i = 56; i-- > 0;) {
            if (!used_[i]) {
                colors_[i] = argb;
                return use(argb, i);
            }
        }
        unsigned best = 0;
        long bestDistance = 1L << 30;
        for (unsigned i = 0; i < 56; ++i) {
            const auto channel = [&](int shift) {
                return static_cast<long>((argb >> shift) & 0xFF) - static_cast<long>((colors_[i] >> shift) & 0xFF);
            };
            const long distance = channel(16) * channel(16) * 3 + channel(8) * channel(8) * 6 + channel(0) * channel(0);
            if (distance < bestDistance) bestDistance = distance, best = i;
        }
        return map_[argb] = best + 8;
    }
    Bytes record() const {
        Bytes b;
        b.u16(56);
        for (std::uint32_t c : colors_) b.u8(c >> 16).u8(c >> 8).u8(c).u8(0);
        return b;
    }

private:
    unsigned use(std::uint32_t argb, unsigned i) {
        used_[i] = true;
        return map_[argb] = i + 8;
    }
    const Theme& theme_;
    std::uint32_t colors_[56];
    bool used_[56] = {};
    std::map<std::uint32_t, unsigned> map_;
};

/// Office Art (Escher) record: 4-bit version, 12-bit instance, type, length
std::string escher(
    unsigned version, unsigned instance, unsigned type, std::string_view body, std::size_t declared = 0) {
    Bytes b;
    b.u16(version | instance << 4)
        .u16(type)
        .u32(static_cast<std::uint32_t>(declared ? declared : body.size()))
        .raw(body);
    return std::move(b.str());
}

struct Property {
    unsigned id;
    std::uint32_t value;
};
std::string properties(const std::vector<Property>& list) {
    Bytes b;
    for (const Property& p : list) b.u16(p.id).u32(p.value);
    return escher(3, static_cast<unsigned>(list.size()), 0xF00B, b.str());
}

class XlsPackage {
public:
    XlsPackage(Workbook& workbook, const std::function<CellValue(const Cell&)>& result)
        : workbook_(workbook), result_(result), palette_(workbook.theme) {}

    std::string build() {
        const std::size_t count = workbook_.getSheetCount();
        checkLimits();
        style(0);
        prepareNames();
        // The sheets are produced first; the style, string, name and palette tables fill up along the way.
        std::vector<std::string> sheets;
        for (std::size_t i = 0; i < count; ++i) sheets.push_back(sheet(workbook_.getSheet(i), i));

        std::vector<std::size_t> positions;
        std::string globals = globalStream(positions);
        std::size_t offset = globals.size();
        for (std::size_t i = 0; i < count; ++i) {
            const std::string at = Bytes().u32(static_cast<std::uint32_t>(offset)).str();
            globals.replace(positions[i], 4, at);
            offset += sheets[i].size();
        }
        for (const std::string& s : sheets) globals += s;
        // Not an initializer list: GCC before 12 leaks the finished elements if a later one throws.
        std::vector<std::pair<std::string, std::string>> streams;
        streams.emplace_back("Workbook", std::move(globals));
        streams.emplace_back("\x05SummaryInformation", summary());
        streams.emplace_back(std::string(1, '\x05') + "DocumentSummaryInformation", documentSummary());
        return ole::write(std::move(streams));
    }

private:
    // --- Workbook level ---

    static bool fits(const Cell& cell) noexcept { return cell.getRow() <= kXlsRows && cell.getColumn() <= kXlsColumns; }

    void checkLimits() const {
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_.getSheet(i);
            for (const auto& row : sheet.rows()) {
                for (const Cell& cell : row) {
                    // If an empty cell that only has formatting is lost, no data is lost.
                    if (fits(cell) || cell.getValue().isNull()) continue;
                    throw WriterException("Sheet '" + sheet.getTitle() +
                        "' exceeds the XLS limit of 65536 rows and 256 columns; save as XLSX instead");
                }
            }
        }
    }

    unsigned style(std::uint32_t pool) {
        const auto [it, added] = xfs_.try_emplace(pool, static_cast<unsigned>(order_.size()) + 15);
        if (added) {
            order_.push_back(pool);
            if (order_.size() > 4000) throw WriterException("XLS files support at most 4000 different cell styles");
        }
        return it->second;
    }

    /// Font index 4 is skipped by the format.
    unsigned font(const Font& f) {
        Bytes key;
        key.f64(f.size)
            .f64(f.color.tint)
            .u32(f.color.value)
            .u8(static_cast<unsigned>(f.color.kind))
            .u8(static_cast<unsigned>(f.underline));
        const int flags = f.bold | f.italic << 1 | f.strikethrough << 2 | f.superscript << 3 | f.subscript << 4;
        key.u8(static_cast<unsigned>(flags)).raw(f.name);
        const auto [it, added] = fontIndex_.try_emplace(std::move(key.str()), static_cast<unsigned>(fonts_.size()));
        if (added) {
            if (fonts_.size() >= 60000) throw WriterException("XLS files support at most 60000 different fonts");
            fonts_.push_back(f);
        }
        const unsigned index = it->second;
        return index >= 4 ? index + 1 : index;
    }

    unsigned format(const std::string& code) {
        const int builtin = NumberFormat::builtinId(code);
        if (builtin >= 0) return static_cast<unsigned>(builtin);
        if (text::utf16Length(code) > io::kMaxFormatCode) return 0;  // it cannot be cut: "General"
        return formats_.try_emplace(code, 164 + static_cast<unsigned>(formats_.size())).first->second;
    }

    static Bytes bof(unsigned type) {
        return Bytes().u16(0x0600).u16(type).u16(0x0DBB).u16(0x07CC).u32(0x000000C1).u32(0x00000006);
    }

    Bytes xf(const Style& s, bool isStyle) {
        const Alignment& a = s.alignment;
        const auto line = [](const Border& b) { return static_cast<unsigned>(b.style); };
        const auto tone = [&](const Border& b) {
            return b.style == BorderStyle::None ? 0u : palette_.index(b.color, 0x40);
        };
        Bytes b;
        b.u16(font(s.font)).u16(format(s.numberFormat));
        b.u16((s.protection.locked ? 1 : 0) | (s.protection.hidden ? 2 : 0) | (isStyle ? 4 : 0) |
            (s.quotePrefix ? 8 : 0) | (isStyle ? 0xFFF0 : 0));
        b.u8(static_cast<unsigned>(a.horizontal) | (a.wrapText ? 8 : 0) | static_cast<unsigned>(a.vertical) << 4);
        b.u8(a.textRotation == 255 ? 255
                                   : static_cast<unsigned>(a.textRotation < 0 ? 90 - a.textRotation : a.textRotation));
        b.u8(static_cast<unsigned>(std::min(a.indent, 15)) | (a.shrinkToFit ? 0x10 : 0) |
            static_cast<unsigned>(a.readingOrder) << 6);
        b.u8(isStyle ? 0xF4 : 0xFC);
        const Borders& e = s.borders;
        std::uint32_t first = line(e.left) | line(e.right) << 4 | line(e.top) << 8 | line(e.bottom) << 12 |
            tone(e.left) << 16 | tone(e.right) << 23;
        if (e.diagonalDown) first |= 1u << 30;
        if (e.diagonalUp) first |= 1u << 31;
        const Fill& f = s.fill;
        // xls has no gradient fills; a solid fill with the start color is written.
        const bool gradient = f.type == FillType::GradientLinear || f.type == FillType::GradientPath;
        const unsigned pattern = gradient ? 1 : static_cast<unsigned>(f.type);
        const bool diagonal = e.diagonalDown || e.diagonalUp;
        b.u32(first).u32(tone(e.top) | tone(e.bottom) << 7 |
            (diagonal ? tone(e.diagonal) << 14 | line(e.diagonal) << 21 : 0) | pattern << 26);
        const unsigned fore = pattern == 0 ? 0x40 : palette_.index(f.startColor, 0x40);
        const unsigned back = pattern <= 1 ? 0x41 : palette_.index(f.endColor, 0x41);
        return b.u16(fore | back << 7);
    }

    std::string globalStream(std::vector<std::size_t>& positions) {
        // The palette and the fonts fill up while the XFs are produced; prepare those first.
        std::vector<Bytes> xfs;
        for (int i = 0; i < 15; ++i) xfs.push_back(xf(workbook_.getStyleByIndex(0), true));
        for (std::size_t i = 0; i < order_.size(); ++i) xfs.push_back(xf(workbook_.getStyleByIndex(order_[i]), false));
        while (fonts_.size() < 4) fonts_.push_back(fonts_.front());
        std::vector<Bytes> fonts;
        for (const Font& f : fonts_) {
            Bytes b;
            const unsigned underline = static_cast<unsigned>(f.underline);
            b.u16(static_cast<unsigned>(std::lround(f.size * 20)));
            b.u16((f.bold ? 1 : 0) | (f.italic ? 2 : 0) | (underline > 0 ? 4 : 0) | (f.strikethrough ? 8 : 0));
            b.u16(palette_.index(f.color, 0x7FFF)).u16(f.bold ? 700 : 400).u16(f.superscript ? 1 : f.subscript ? 2 : 0);
            b.u8(underline >= 3 ? 0x21 + underline - 3 : underline).u8(0).u8(0).u8(0);
            b.string(io::limited(f.name, io::kMaxFontName), 1);
            fonts.push_back(std::move(b));
        }

        Stream s;
        s.record(kBof, bof(0x0005));
        s.word(kCodePage, 0x04B0);
        s.word(kWindowProtect, workbook_.getSecurity().lockWindows ? 1 : 0);
        s.word(kProtect, workbook_.getSecurity().lockStructure ? 1 : 0);
        s.word(kPassword, passwordWord(workbook_.getSecurity().passwordHash));
        s.record(kWindow1,
            Bytes()
                .u16(0)
                .u16(0)
                .u16(24000)
                .u16(12000)
                .u16(0x0038)
                .u16(static_cast<unsigned>(workbook_.getActiveSheetIndex()))
                .u16(0)
                .u16(1)
                .u16(600));
        s.word(kDateMode, workbook_.isDate1904() ? 1 : 0);
        s.word(kPrecision, 1);
        for (const Bytes& b : fonts) s.record(kFont, b);
        std::map<unsigned, std::string> formats;
        for (const auto& [code, id] : formats_) formats.emplace(id, code);
        for (const auto& [id, code] : formats) s.record(kFormat, Bytes().u16(id).string(code, 2));
        for (const Bytes& b : xfs) s.record(kXf, b);
        s.record(kStyle, Bytes().u16(0x8000).u8(0).u8(0xFF));
        s.record(kPalette, palette_.record());
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_.getSheet(i);
            positions.push_back(s.size() + 4);
            s.record(kBoundSheet,
                Bytes().u32(0).u8(static_cast<unsigned>(sheet.getSheetState())).u8(0).string(sheet.getTitle(), 1));
        }
        s.record(kCountry, Bytes().u16(1).u16(1));

        // External reference table: 0 = this workbook, 1 = add-in functions
        s.record(kSupBook, Bytes().u16(static_cast<unsigned>(workbook_.getSheetCount())).u16(0x0401));
        if (!addIns_.empty()) {
            s.record(kSupBook, Bytes().u16(1).u16(0x3A01));
            for (const std::string& name : addIns_)
                s.record(kExternName, Bytes().zeros(6).string(name, 1).u16(2).u8(0x1C).u8(0x17));
        }
        Bytes links;
        links.u16(static_cast<unsigned>(links_.size()));
        for (const auto& [book, first, last] : links_)
            links.u16(static_cast<unsigned>(book)).u16(static_cast<unsigned>(first)).u16(static_cast<unsigned>(last));
        s.record(kExternSheet, links);
        for (const NameRecord& n : names_) {
            Bytes b;
            Bytes text;
            if (n.builtin >= 0) text.u8(0).u8(static_cast<unsigned>(n.builtin));
            else text.stringBody(n.name);
            const std::size_t characters = n.builtin >= 0 ? 1 : text::toUtf16(n.name).size();
            b.u16(n.flags)
                .u8(0)
                .u8(static_cast<unsigned>(characters))
                .u16(static_cast<unsigned>(n.formula.tokens.size()))
                .u16(0);
            b.u16(static_cast<unsigned>(n.scope + 1)).u32(0).raw(text.str()).raw(n.formula.tokens).raw(n.formula.extra);
            s.record(kName, b);
        }
        if (drawingCount_ > 0) s.record(kDrawingGroup, drawingGroup());
        sharedStrings(s);
        s.record(kEof, "");
        return std::move(s.str());
    }

    static unsigned passwordWord(const std::string& hash) {
        return hash.empty() ? 0 : static_cast<unsigned>(std::strtoul(hash.c_str(), nullptr, 16)) & 0xFFFF;
    }

    // --- Names and formula context ---

    struct NameRecord {
        std::string name;
        int builtin = -1;
        int scope = -1;
        unsigned flags = 0;
        Compiled formula;
        std::string text;
    };

    void prepareNames() {
        // Names can refer to each other, so room is reserved for all of them first.
        for (const DefinedName& n : workbook_.getDefinedNames()) {
            NameRecord r;
            r.name = n.name;
            r.scope = n.scope ? static_cast<int>(workbook_.getIndex(*n.scope)) : -1;
            r.flags = n.hidden ? 1 : 0;
            r.text = n.formula;
            names_.push_back(std::move(r));
        }
        for (std::size_t i = 0; i < workbook_.getSheetCount(); ++i) {
            const Worksheet& sheet = workbook_.getSheet(i);
            const std::string prefix = quoteSheetName(sheet.getTitle()) + "!";
            const auto builtin = [&](int code, std::string text, bool hidden) {
                NameRecord r;
                r.builtin = code;
                r.scope = static_cast<int>(i);
                r.flags = 0x20 | (hidden ? 1 : 0);
                r.text = std::move(text);
                names_.push_back(std::move(r));
            };
            const PageSetup& p = sheet.getPageSetup();
            if (!p.printArea.empty()) {
                std::string areas;
                for (const CellRange& range : p.printArea)
                    areas += (areas.empty() ? "" : ",") + prefix + range.toAbsolute();
                builtin(0x06, p.printArea.size() > 1 ? "(" + areas + ")" : areas, false);
            }
            if (p.repeatRows || p.repeatColumns) {
                std::string titles;
                if (p.repeatColumns)
                    titles =
                        prefix + CellRange(p.repeatColumns->first, 1, p.repeatColumns->second, kMaxRow).toAbsolute();
                if (p.repeatRows)
                    titles += (titles.empty() ? "" : ",") + prefix +
                        CellRange(1, p.repeatRows->first, kMaxColumn, p.repeatRows->second).toAbsolute();
                builtin(0x07, p.repeatRows && p.repeatColumns ? "(" + titles + ")" : titles, false);
            }
            if (sheet.getAutoFilter()) builtin(0x0D, prefix + sheet.getAutoFilter()->range.toAbsolute(), true);
        }
        const std::size_t count = names_.size();
        for (std::size_t i = 0; i < count; ++i) {
            Compiled compiled;
            try {
                compiled = compile(names_[i].text, context(), FormulaKind::Name, {1, 1});
            } catch (const Exception&) {
                compiled.tokens = Bytes().u8(0x1C).u8(0x17).str();  // a name xls cannot express: #REF!
            }
            names_[i].formula = std::move(compiled);
        }
    }

    int link(int book, int first, int last) {
        const std::array<int, 3> key{book, first, last};
        const auto [it, added] = linkIndex_.try_emplace(key, static_cast<int>(links_.size()));
        if (added) links_.push_back(key);
        return it->second;
    }

    CompileContext context(int ownSheet = -1) {
        CompileContext c;
        c.sheetIndex = [this](const std::string& first, const std::string& last) {
            const Worksheet* a = workbook_.getSheetByName(first);
            const Worksheet* b = workbook_.getSheetByName(last);
            if (!a || !b) return -1;
            return link(0, static_cast<int>(workbook_.getIndex(*a)), static_cast<int>(workbook_.getIndex(*b)));
        };
        c.nameIndex = [this, ownSheet](const std::string& name, const std::string& sheet) {
            const Worksheet* scope = sheet.empty()
                ? (ownSheet >= 0 ? &workbook_.getSheet(static_cast<std::size_t>(ownSheet)) : nullptr)
                : workbook_.getSheetByName(sheet);
            const DefinedName* found = workbook_.getDefinedName(name, scope);
            if (!found) return -1;
            return static_cast<int>(found - workbook_.getDefinedNames().data()) + 1;
        };
        c.futureName = [this](const std::string& function) {
            const std::string name = "_xlfn." + function;
            const auto [it, added] = futureNames_.try_emplace(name, static_cast<int>(names_.size()) + 1);
            if (!added) return it->second;
            NameRecord r;
            r.name = name;
            r.flags = 0x000F;  // hidden, function, macro
            r.formula.tokens = Bytes().u8(0x1C).u8(0x1D).str();
            names_.push_back(std::move(r));
            return static_cast<int>(names_.size());
        };
        c.addIn = [this](const std::string& function) {
            auto it = std::find(addIns_.begin(), addIns_.end(), function);
            if (it == addIns_.end()) it = addIns_.insert(addIns_.end(), function);
            return std::pair<int, int>(link(1, 0xFFFE, 0xFFFE), static_cast<int>(it - addIns_.begin()) + 1);
        };
        return c;
    }

    // --- Shared strings --------

    unsigned sharedString(const std::string& s) {
        ++stringUses_;
        const auto [it, added] = stringIndex_.try_emplace(s, static_cast<unsigned>(strings_.size()));
        if (added) strings_.push_back({text::toUtf16(s), {}});
        return it->second;
    }

    unsigned sharedString(const RichText& rich, const Font& base) {
        ++stringUses_;
        SharedString s;
        for (const RichText::Run& run : rich.runs()) {
            if (run.text.empty()) continue;
            const unsigned index = font(run.font.value_or(base));
            if (!s.text.empty() || run.font) s.runs.emplace_back(static_cast<unsigned>(s.text.size()), index);
            s.text += text::toUtf16(run.text);
        }
        strings_.push_back(std::move(s));
        return static_cast<unsigned>(strings_.size()) - 1;
    }

    /// Strings are split into parts of 8224 bytes; the continuation of a split string starts with a new flag
    /// byte.
    void sharedStrings(Stream& out) const {
        Bytes current;
        current.u32(static_cast<std::uint32_t>(stringUses_)).u32(static_cast<std::uint32_t>(strings_.size()));
        unsigned id = kSst;
        const auto flush = [&] {
            out.record(id, current);
            current = Bytes();
            id = kContinue;
        };
        for (const SharedString& s : strings_) {
            const std::size_t length = std::min<std::size_t>(s.text.size(), 32767);
            const bool wide = std::any_of(s.text.begin(), s.text.end(), [](char16_t c) { return c > 0xFF; });
            const std::size_t width = wide ? 2 : 1;
            // The header and at least one character have to stay in the same record.
            if (current.size() + 5 + width > kMaxRecord) flush();
            current.u16(static_cast<unsigned>(length)).u8((wide ? 1 : 0) | (s.runs.empty() ? 0 : 8));
            if (!s.runs.empty()) current.u16(static_cast<unsigned>(s.runs.size()));
            std::size_t at = 0;
            while (at < length) {
                const std::size_t n = std::min(length - at, (kMaxRecord - current.size()) / width);
                for (std::size_t i = 0; i < n; ++i) {
                    if (wide) current.u16(s.text[at + i]);
                    else current.u8(s.text[at + i]);
                }
                at += n;
                if (at < length) {
                    flush();
                    current.u8(wide ? 1 : 0);
                }
            }
            for (const auto& [position, fontIndex] : s.runs) {
                if (current.size() + 4 > kMaxRecord) flush();
                current.u16(position).u16(fontIndex);
            }
        }
        flush();
    }

    // --- Sheet ---

    std::string sheet(Worksheet& sheet, std::size_t index) {
        sheet.calculateColumnWidths();
        Stream s;
        s.record(kBof, bof(0x0010));
        s.word(kCalcMode, 1);
        s.word(kCalcCount, 100);
        s.word(kRefMode, 1);
        s.word(kIteration, 0);
        s.record(kDelta, Bytes().f64(0.001));
        s.word(kSaveRecalc, 1);
        const PageSetup& page = sheet.getPageSetup();
        s.word(kPrintHeaders, page.printHeadings ? 1 : 0);
        s.word(kPrintGridlines, page.printGridlines ? 1 : 0);
        s.word(kGridSet, 1);
        outline(s, sheet);
        s.record(kDefaultRowHeight,
            Bytes()
                .u16(sheet.defaultRowHeight > 0 ? 1 : 0)
                .u16(static_cast<unsigned>(std::lround(io::defaultRowPoints(sheet) * 20))));
        s.word(kWsBool,
            0x0401u | (sheet.summaryBelow ? 0x40 : 0) | (sheet.summaryRight ? 0x80 : 0) | (page.fitToPage ? 0x100 : 0));
        breaks(s, kHorizontalBreaks, sheet.rowBreaks, 255);
        breaks(s, kVerticalBreaks, sheet.columnBreaks, 65535);
        pageSettings(s, sheet);
        protection(s, sheet);
        const double characters =
            sheet.defaultColumnWidth > 0 ? std::max(sheet.defaultColumnWidth - 0.7109375, 0.0) : 8;
        s.word(kDefaultColumnWidth, static_cast<unsigned>(std::lround(characters)));
        columns(s, sheet);
        const auto& filter = std::as_const(sheet).getAutoFilter();
        const bool hasFilter = filter && filter->range.last.column <= kXlsColumns;
        if (hasFilter) s.word(kAutoFilterInfo, filter->range.columnCount());
        cells(s, sheet, static_cast<int>(index));
        drawings(s, sheet, hasFilter);
        window(s, sheet, index);
        if (sheet.defaultColumnWidth > 0)
            s.word(kStandardWidth, static_cast<unsigned>(std::lround(std::min(sheet.defaultColumnWidth, 255.0) * 256)));
        merges(s, sheet);
        conditionalFormats(s, sheet, static_cast<int>(index));
        hyperlinks(s, sheet);
        validations(s, sheet, static_cast<int>(index));
        if (sheet.tabColor)
            s.record(kSheetExt, Bytes().u16(kSheetExt).zeros(10).u32(0x14).u32(palette_.index(*sheet.tabColor, 0x7F)));
        s.record(kEof, "");
        return std::move(s.str());
    }

    static void outline(Stream& s, const Worksheet& sheet) {
        int rows = 0, columns = 0;
        for (const auto& [i, d] : sheet.getRowDimensions()) rows = std::max(rows, d.outlineLevel);
        for (const auto& [i, d] : sheet.getColumnDimensions()) columns = std::max(columns, d.outlineLevel);
        const auto gutter = [](int level) { return static_cast<unsigned>(level > 0 ? 12 * (level + 1) + 5 : 0); };
        const auto levels = [](int level) { return static_cast<unsigned>(level > 0 ? level + 1 : 0); };
        s.record(kGuts, Bytes().u16(gutter(rows)).u16(gutter(columns)).u16(levels(rows)).u16(levels(columns)));
    }

    static void breaks(Stream& s, unsigned id, std::vector<std::uint32_t> positions, unsigned extent) {
        if (positions.empty()) return;
        std::sort(positions.begin(), positions.end());
        positions.erase(std::unique(positions.begin(), positions.end()), positions.end());
        if (positions.size() > 1026) positions.resize(1026);
        Bytes b;
        b.u16(static_cast<unsigned>(positions.size()));
        for (std::uint32_t p : positions) b.u16(p).u16(0).u16(extent);
        s.record(id, b);
    }

    static void pageSettings(Stream& s, const Worksheet& sheet) {
        const HeaderFooter& h = sheet.getHeaderFooter();
        const auto text = [&](unsigned id, const std::string& value) {
            Bytes b;
            if (!value.empty()) b.string(io::limitedHeader(value), 2);
            s.record(id, b);
        };
        text(kHeader, h.oddHeader);
        text(kFooter, h.oddFooter);
        const PageSetup& p = sheet.getPageSetup();
        s.word(kHCenter, p.horizontalCentered ? 1 : 0);
        s.word(kVCenter, p.verticalCentered ? 1 : 0);
        const PageMargins& m = sheet.getPageMargins();
        s.record(kLeftMargin, Bytes().f64(m.left));
        s.record(kRightMargin, Bytes().f64(m.right));
        s.record(kTopMargin, Bytes().f64(m.top));
        s.record(kBottomMargin, Bytes().f64(m.bottom));
        Bytes b;
        // 4: paper, scale and orientation are all invalid; must not be set if even one of them was given
        const bool unset = p.paperSize == 0 && p.scale == 100 && p.orientation == Orientation::Default;
        const unsigned flags = (p.orientation != Orientation::Landscape ? 2 : 0) | (unset ? 4 : 0) |
            (p.orientation == Orientation::Default ? 0x40 : 0) | (p.firstPageNumber >= 0 ? 0x80 : 0);
        b.u16(static_cast<unsigned>(p.paperSize))
            .u16(static_cast<unsigned>(p.scale))
            .u16(static_cast<unsigned>(std::max(p.firstPageNumber, 1)));
        b.u16(static_cast<unsigned>(p.fitToWidth))
            .u16(static_cast<unsigned>(p.fitToHeight))
            .u16(flags)
            .u16(600)
            .u16(600);
        s.record(kSetup, b.f64(m.header).f64(m.footer).u16(1));
    }

    static void protection(Stream& s, const Worksheet& sheet) {
        const SheetProtection& p = sheet.getProtection();
        if (!p.enabled) return;
        s.word(kProtect, 1);
        if (p.protectScenarios) s.word(kScenarioProtect, 1);
        if (p.protectObjects) s.word(kObjectProtect, 1);
        s.word(kPassword, passwordWord(p.passwordHash));
    }

    void columns(Stream& s, const Worksheet& sheet) {
        for (const auto& [column, d] : sheet.getColumnDimensions()) {
            if (column > kXlsColumns) break;
            if (d.width < 0 && d.visible && d.outlineLevel == 0 && !d.collapsed && d.styleIndex == 0) continue;
            const double fallback = sheet.defaultColumnWidth > 0 ? sheet.defaultColumnWidth : 9.140625;
            const auto width =
                static_cast<unsigned>(std::lround(std::min(d.width >= 0 ? d.width : fallback, 255.0) * 256));
            const unsigned flags = (d.visible ? 0 : 1) | (d.width >= 0 ? 2 : 0) |
                static_cast<unsigned>(d.outlineLevel) << 8 | (d.collapsed ? 0x1000 : 0);
            s.record(kColumnInfo,
                Bytes().u16(column - 1).u16(column - 1).u16(width).u16(style(d.styleIndex)).u16(flags).u16(0));
        }
    }

    // --- Cells ------

    void cells(Stream& s, const Worksheet& sheet, int index) {
        CellRange used = sheet.calculateWorksheetDimension();
        const bool empty = sheet.getCellCount() == 0 || used.first.row > kXlsRows || used.first.column > kXlsColumns;
        used.last = {std::min(used.last.column, kXlsColumns), std::min(used.last.row, kXlsRows)};
        s.record(kDimensions,
            Bytes()
                .u32(empty ? 0 : used.first.row - 1)
                .u32(empty ? 0 : used.last.row)
                .u16(empty ? 0 : used.first.column - 1)
                .u16(empty ? 0 : used.last.column)
                .u16(0));

        std::map<std::uint32_t, std::pair<unsigned, unsigned>> extents;
        for (const auto& row : sheet.rows(1, kXlsRows)) {
            const unsigned first = row.begin()->getColumn() - 1;
            if (first < kXlsColumns)
                extents[row.getRowIndex()] = {first, std::min<unsigned>(sheetLast(row), kXlsColumns)};
        }
        for (const auto& [row, d] : sheet.getRowDimensions()) {
            if (row <= kXlsRows) extents.try_emplace(row, 0, 0);
        }
        for (const auto& [row, extent] : extents) {
            const auto it = sheet.getRowDimensions().find(row);
            const RowDimension* d = it == sheet.getRowDimensions().end() ? nullptr : &it->second;
            const bool custom = d && d->height >= 0;
            const double points = std::min(custom ? d->height : io::defaultRowPoints(sheet), io::kMaxRowPoints);
            std::uint32_t flags = 0x100;
            if (d) {
                flags |=
                    static_cast<std::uint32_t>(d->outlineLevel) | (d->collapsed ? 0x10 : 0) | (d->visible ? 0 : 0x20);
                if (d->styleIndex != 0) flags |= 0x80 | style(d->styleIndex) << 16;
            }
            if (custom) flags |= 0x40;
            if (!d || d->styleIndex == 0) flags |= 15u << 16;
            const auto height = static_cast<unsigned>(std::lround(points * 20)) & 0x7FFF;
            s.record(kRow, Bytes().u16(row - 1).u16(extent.first).u16(extent.second).u16(height).u32(0).u32(flags));
        }
        const CompileContext compileContext = context(index);
        for (const auto& row : sheet.rows(1, kXlsRows)) {
            for (const Cell& cell : row) {
                if (!fits(cell)) break;
                poll_();
                this->cell(s, sheet, cell, compileContext);
            }
        }
    }

    static unsigned sheetLast(const Worksheet::RowView& row) {
        unsigned last = 0;
        for (const Cell& cell : row) last = cell.getColumn();
        return last;
    }

    void cell(Stream& s, const Worksheet& sheet, const Cell& cell, const CompileContext& compileContext) {
        Bytes b;
        b.u16(cell.getRow() - 1).u16(cell.getColumn() - 1).u16(style(cell.getStyleIndex()));
        const CellValue& stored = cell.getValue();
        const CellValue value = result_(cell);
        // Cells an array formula spills into carry a tExp token that points to the main cell.
        const CellRange* spill = sheet.getArrayFormulaRange(cell.getAddress());
        if (stored.isFormula()) io::requireBalanced(cell);
        if (stored.isFormula() || spill) {
            const bool array = spill || (stored.isFormula() && stored.formula().arrayRange);
            const CellRange range = spill ? *spill : CellRange(cell.getAddress(), cell.getAddress());
            Compiled compiled;
            try {
                if (stored.isFormula())
                    compiled =
                        compile(stored.formula().text, compileContext, array ? FormulaKind::Array : FormulaKind::Cell);
            } catch (const Exception&) {
                // Only the result is written for a formula that xls cannot express.
                constant(s, b, cell, value);
                return;
            }
            Bytes f = b;
            std::string text;
            bool hasText = false;
            switch (value.type()) {
                case DataType::Number: f.f64(value.number()); break;
                case DataType::Boolean: f.u8(1).u8(0).u8(value.boolean() ? 1 : 0).zeros(3).u16(0xFFFF); break;
                case DataType::Error: f.u8(2).u8(0).u8(errorToByte(value.error())).zeros(3).u16(0xFFFF); break;
                case DataType::String:
                case DataType::RichText:
                    text = value.toString();
                    hasText = !text.empty();
                    f.u8(hasText ? 0 : 3).zeros(5).u16(0xFFFF);
                    break;
                default: f.f64(0); break;
            }
            f.u16(0x0002).u32(0);
            if (array) {
                f.u16(5).u8(0x01).u16(range.first.row - 1).u16(range.first.column - 1);
                s.record(kFormula, f);
                if (cell.getAddress() == range.first) {
                    Bytes a;
                    a.u16(range.first.row - 1)
                        .u16(range.last.row - 1)
                        .u8(range.first.column - 1)
                        .u8(range.last.column - 1)
                        .u16(2)
                        .u32(0);
                    s.record(kArray,
                        a.u16(static_cast<unsigned>(compiled.tokens.size())).raw(compiled.tokens).raw(compiled.extra));
                }
            } else {
                s.record(kFormula,
                    f.u16(static_cast<unsigned>(compiled.tokens.size())).raw(compiled.tokens).raw(compiled.extra));
            }
            if (hasText) s.record(kString, Bytes().string(text, 2));
            return;
        }
        constant(s, b, cell, value);
    }

    void constant(Stream& s, Bytes& b, const Cell& cell, const CellValue& value) {
        switch (value.type()) {
            case DataType::Number: s.record(kNumber, b.f64(value.number())); break;
            case DataType::Boolean: s.record(kBoolError, b.u8(value.boolean() ? 1 : 0).u8(0)); break;
            case DataType::Error: s.record(kBoolError, b.u8(errorToByte(value.error())).u8(1)); break;
            case DataType::String: s.record(kLabelSst, b.u32(sharedString(value.string()))); break;
            case DataType::RichText:
                s.record(kLabelSst, b.u32(sharedString(value.richText(), cell.getStyle().font)));
                break;
            default: s.record(kBlank, b); break;
        }
    }

    // --- View and merges ----------

    void window(Stream& s, const Worksheet& sheet, std::size_t index) const {
        const auto& frozen = sheet.getFreezePane();
        const bool active = index == workbook_.getActiveSheetIndex();
        const bool preview = sheet.viewMode == SheetViewMode::PageBreakPreview;
        const unsigned flags = (sheet.showGridlines ? 2 : 0) | (sheet.showHeadings ? 4 : 0) | (frozen ? 0x108 : 0) |
            (sheet.showZeros ? 0x10 : 0) | 0x20 | (sheet.rightToLeft ? 0x40 : 0) | 0x80 | (active ? 0x600 : 0) |
            (preview ? 0x800 : 0);
        s.record(kWindow2, Bytes().u16(flags).u16(0).u16(0).u16(0x40).u16(0).u16(0).u16(0).u32(0));
        if (sheet.zoomScale != 100) s.record(kScale, Bytes().u16(static_cast<unsigned>(sheet.zoomScale)).u16(100));
        unsigned pane = 3;
        if (frozen) {
            const unsigned x = frozen->column - 1, y = frozen->row - 1;
            pane = x > 0 && y > 0 ? 0 : x > 0 ? 1 : 2;
            s.record(kPane, Bytes().u16(x).u16(y).u16(y).u16(x).u16(pane));
        }
        const CellRange& r = sheet.selection;
        if (r.last.row <= kXlsRows && r.last.column <= kXlsColumns)
            s.record(kSelection,
                Bytes()
                    .u8(pane)
                    .u16(r.first.row - 1)
                    .u16(r.first.column - 1)
                    .u16(0)
                    .u16(1)
                    .u16(r.first.row - 1)
                    .u16(r.last.row - 1)
                    .u8(r.first.column - 1)
                    .u8(r.last.column - 1));
    }

    static bool fits(const CellRange& r) noexcept { return r.first.row <= kXlsRows && r.first.column <= kXlsColumns; }
    /// Clips the end that exceeds the limit: areas such as A:A end at row 65536.
    static void putRange(Bytes& b, const CellRange& r) {
        b.u16(r.first.row - 1)
            .u16(std::min(r.last.row, kXlsRows) - 1)
            .u16(r.first.column - 1)
            .u16(std::min(r.last.column, kXlsColumns) - 1);
    }
    static Bytes rangeList(const std::vector<CellRange>& ranges) {
        std::vector<CellRange> valid;
        for (const CellRange& r : ranges) {
            if (fits(r)) valid.push_back(r);
        }
        Bytes b;
        b.u16(static_cast<unsigned>(valid.size()));
        for (const CellRange& r : valid) putRange(b, r);
        return b;
    }

    static void merges(Stream& s, const Worksheet& sheet) {
        const auto& all = sheet.getMergedCells();
        for (std::size_t at = 0; at < all.size(); at += 1000) {
            const std::vector<CellRange> part(all.begin() + static_cast<std::ptrdiff_t>(at),
                all.begin() + static_cast<std::ptrdiff_t>(std::min(at + 1000, all.size())));
            s.record(kMergedCells, rangeList(part));
        }
    }

    // --- Hyperlinks ---

    static void hyperlinks(Stream& s, const Worksheet& sheet) {
        static constexpr char kLinkId[] = "\xD0\xC9\xEA\x79\xF9\xBA\xCE\x11\x8C\x82\x00\xAA\x00\x4B\xA9\x0B";
        static constexpr char kUrlId[] = "\xE0\xC9\xEA\x79\xF9\xBA\xCE\x11\x8C\x82\x00\xAA\x00\x4B\xA9\x0B";
        for (const auto& [cell, link] : sheet.getHyperlinks()) {
            const CellRange range(cell, cell);
            if (!fits(range) || text::utf16Length(link.url) > io::kMaxUrl) continue;
            Bytes b;
            putRange(b, range);
            b.raw({kLinkId, 16}).u32(2);
            if (link.isInternal()) {
                const std::string target = link.url.substr(8);
                b.u32(8)
                    .u32(static_cast<std::uint32_t>(text::toUtf16(target).size() + 1))
                    .raw(text::encode(target, 1200))
                    .u16(0);
            } else {
                const std::string url = text::encode(link.url, 1200);
                b.u32(3).raw({kUrlId, 16}).u32(static_cast<std::uint32_t>(url.size() + 2)).raw(url).u16(0);
            }
            s.record(kHyperlink, b);
            if (!link.tooltip.empty()) {
                Bytes tip;
                tip.u16(kHyperlinkTip);
                putRange(tip, range);
                s.record(kHyperlinkTip, tip.raw(text::encode(io::limited(link.tooltip, io::kMaxMessage), 1200)).u16(0));
            }
        }
    }

    // --- Validation and conditional formatting ---

    void validations(Stream& s, const Worksheet& sheet, int index) {
        const CompileContext compileContext = context(index);
        std::vector<Bytes> records;
        for (const auto& [ranges, v] : sheet.getDataValidations()) {
            if (ranges.empty() || !fits(ranges.front())) continue;
            Compiled first, second;
            bool inlineList = false;
            try {
                const CellAddress base = ranges.front().first;
                std::string formula1 = v.formula1;
                if (v.type == DataValidation::Type::List && formula1.size() > 1 && formula1.front() == '"') {
                    inlineList = true;  // items of an inline list are separated by NUL
                    std::replace(formula1.begin(), formula1.end(), ',', '\0');
                }
                if (!formula1.empty()) first = compile(formula1, compileContext, FormulaKind::Rule, base);
                if (!v.formula2.empty()) second = compile(v.formula2, compileContext, FormulaKind::Rule, base);
            } catch (const Exception&) {
                continue;
            }
            // The operator numbers are in the same order as ours, with 6 (>=) and 7 (<=) in Excel.
            const std::uint32_t flags = static_cast<std::uint32_t>(v.type) |
                static_cast<std::uint32_t>(v.errorStyle) << 4 | (inlineList ? 0x80u : 0) | (v.allowBlank ? 0x100u : 0) |
                (v.showDropDown ? 0 : 0x200u) | (v.showInputMessage ? 0x40000u : 0) |
                (v.showErrorMessage ? 0x80000u : 0) | static_cast<std::uint32_t>(v.op) << 20;
            Bytes b;
            b.u32(flags);
            const auto message = [&](const std::string& text, std::size_t size) {
                if (text.empty()) b.u16(1).u8(0).u8(0);
                else b.string(io::limited(text, size), 2);
            };
            message(v.promptTitle, io::kMaxMessageTitle);
            message(v.errorTitle, io::kMaxMessageTitle);
            message(v.prompt, io::kMaxMessage);
            message(v.error, io::kMaxMessage);
            b.u16(static_cast<unsigned>(first.tokens.size())).u16(0).raw(first.tokens);
            b.u16(static_cast<unsigned>(second.tokens.size())).u16(0).raw(second.tokens);
            records.push_back(b.raw(rangeList(ranges).str()));
        }
        if (records.empty()) return;
        s.record(
            kValidations, Bytes().u16(0).u32(0).u32(0).u32(0xFFFFFFFF).u32(static_cast<std::uint32_t>(records.size())));
        for (const Bytes& b : records) s.record(kValidation, b);
    }

    void conditionalFormats(Stream& s, const Worksheet& sheet, int index) {
        using Type = ConditionalRule::Type;
        const CompileContext compileContext = context(index);
        for (const ConditionalFormat& format : sheet.getConditionalFormats()) {
            if (format.ranges.empty() || !fits(format.ranges.front())) continue;
            const CellAddress base = format.ranges.front().first;
            std::vector<Bytes> rules;
            for (const ConditionalRule& rule : format.rules) {
                if (rules.size() == 3) break;  // xls keeps at most three rules per area
                std::vector<std::string> formulas = rule.formulas;
                const std::string generated = ooxml::ruleFormula(rule, base);
                const bool compares = rule.type == Type::CellIs;
                if (!compares && !generated.empty()) formulas = {generated};
                if (!compares && rule.type != Type::Expression && generated.empty()) continue;  // color scale, icons...
                if (formulas.empty()) continue;
                Compiled first, second;
                try {
                    first = compile(formulas[0], compileContext, FormulaKind::Rule, base);
                    if (compares && formulas.size() > 1)
                        second = compile(formulas[1], compileContext, FormulaKind::Rule, base);
                } catch (const Exception&) {
                    continue;
                }
                Bytes b;
                b.u8(compares ? 1 : 2).u8(compares ? static_cast<unsigned>(rule.op) + 1 : 0);
                b.u16(static_cast<unsigned>(first.tokens.size())).u16(static_cast<unsigned>(second.tokens.size()));
                differential(b, rule.style);
                rules.push_back(b.raw(first.tokens).raw(second.tokens));
            }
            if (rules.empty()) continue;
            CellRange bound = format.ranges.front();
            for (const CellRange& r : format.ranges) {
                bound.first = {std::min(bound.first.column, r.first.column), std::min(bound.first.row, r.first.row)};
                bound.last = {std::max(bound.last.column, r.last.column), std::max(bound.last.row, r.last.row)};
            }
            Bytes b;
            b.u16(static_cast<unsigned>(rules.size())).u16(0);
            putRange(b, bound);
            s.record(kConditionalFormat, b.raw(rangeList(format.ranges).str()));
            for (const Bytes& rule : rules) s.record(kConditionalRule, rule);
        }
    }

    void differential(Bytes& b, const DifferentialStyle& d) {
        const bool hasFont = d.bold || d.italic || d.strikethrough || d.underline || d.fontColor;
        // Bits set to 1 mean "not changed".
        std::uint32_t flags = 0x003FFFFF;
        if (hasFont) flags |= 0x04000000;
        if (d.borders) flags = (flags | 0x10000000) & ~0x00003C00u;
        if (d.fill) flags = (flags | 0x20000000) & ~0x00070000u;
        b.u32(flags).u16(0x8002);
        if (hasFont) {
            const bool weight = d.bold || d.italic;
            const std::uint32_t options =
                (d.italic.value_or(false) ? 2u : 0u) | (d.strikethrough.value_or(false) ? 0x80u : 0u);
            b.zeros(64).u32(0xFFFFFFFF).u32(options).u16(d.bold.value_or(false) ? 700 : 400).u16(0);
            const unsigned underline = static_cast<unsigned>(d.underline.value_or(Underline::None));
            b.u8(underline >= 3 ? 0x21 + underline - 3 : underline).zeros(3);
            b.u32(d.fontColor ? palette_.index(*d.fontColor, 0x7FFF) : 0xFFFFFFFF).zeros(4);
            b.u32((weight ? 0 : 2) | (d.strikethrough ? 0 : 0x80) | 0x18)
                .u32(1)
                .u32(d.underline ? 0 : 1)
                .zeros(16)
                .u16(1);
        }
        if (d.borders) {
            const Borders& e = *d.borders;
            const auto line = [](const Border& x) { return static_cast<unsigned>(x.style); };
            const auto tone = [&](const Border& x) {
                return x.style == BorderStyle::None ? 0u : palette_.index(x.color, 0x40);
            };
            b.u16(line(e.left) | line(e.right) << 4 | line(e.top) << 8 | line(e.bottom) << 12);
            b.u32(tone(e.left) | tone(e.right) << 7 | tone(e.top) << 16 | tone(e.bottom) << 23).u16(0);
        }
        if (d.fill) {
            // The color of a solid fill is read from the "background" field.
            const bool solid = d.fill->type == FillType::Solid;
            const unsigned color = palette_.index(d.fill->startColor, 0x40),
                           other = palette_.index(d.fill->endColor, 0x41);
            b.u16(static_cast<unsigned>(d.fill->type) << 10).u16(solid ? color | color << 7 : color | other << 7);
        }
    }

    // --- Drawing layer: pictures, comments and filter arrows ---

    struct Picture {
        std::string blip;
        unsigned type = 0;  ///< 5 JPEG, 6 PNG, 7 DIB
        unsigned references = 1;
        std::string id;
    };

    /// Adds the picture to the workbook-level store; returns 0 for a type xls does not support.
    unsigned picture(const Drawing& d) {
        const std::string id = digest(d.data);
        if (const auto known = pictureIndex_.find(id); known != pictureIndex_.end()) {
            ++pictures_[known->second].references;
            return static_cast<unsigned>(known->second) + 1;
        }
        unsigned type = 0, instance = 0, record = 0;
        std::string_view data = d.data;
        std::string extension = io::imageExtension(d.data, ""), converted;
        if (extension == "gif" && !(converted = detail::gifToPng(d.data)).empty()) {
            extension = "png";
            data = converted;
        }
        if (extension == "png") type = 6, instance = 0x6E0, record = 0xF01E;
        else if (extension == "jpeg") type = 5, instance = 0x46A, record = 0xF01D;
        else if (extension == "bmp" && data.size() > 14) {
            type = 7, instance = 0x7A8, record = 0xF01F;
            data.remove_prefix(14);  // DIB without the file header
        } else {
            return 0;
        }
        pictureIndex_.emplace(id, pictures_.size());
        Picture& added = pictures_.emplace_back();
        added.blip = escher(0, instance, record, id + "\xFF" + std::string(data));
        added.type = type;
        added.id = id;
        return static_cast<unsigned>(pictures_.size());
    }

    /// The format asks for a unique 16-byte identifier; it has no cryptographic purpose.
    static std::string digest(const std::string& data) {
        Bytes b;
        std::uint32_t seed = 0x9E3779B9u;
        for (int i = 0; i < 4; ++i) {
            seed = zip::crc32(data, seed);
            b.u32(seed);
            seed = seed * 0x01000193u + static_cast<std::uint32_t>(data.size());
        }
        return std::move(b.str());
    }

    static std::string anchor(
        unsigned flags, const io::Grid& grid, const io::GridPoint& from, const io::GridPoint& to) {
        // Distances are in 1/1024 (horizontal) and 1/256 (vertical) of the cell size.
        const auto dx = [&](const io::GridPoint& p) {
            const int width = grid.columnWidth(p.column);
            return static_cast<unsigned>(width > 0 ? std::min(1023, p.x * 1024 / width) : 0);
        };
        const auto dy = [&](const io::GridPoint& p) {
            const int height = grid.rowHeight(p.row);
            return static_cast<unsigned>(height > 0 ? std::min(255, p.y * 256 / height) : 0);
        };
        const auto column = [](const io::GridPoint& p) { return std::min(p.column, kXlsColumns) - 1; };
        const auto row = [](const io::GridPoint& p) { return std::min(p.row, kXlsRows) - 1; };
        Bytes b;
        b.u16(flags)
            .u16(column(from))
            .u16(dx(from))
            .u16(row(from))
            .u16(dy(from))
            .u16(column(to))
            .u16(dx(to))
            .u16(row(to))
            .u16(dy(to));
        return escher(0, 0, 0xF010, b.str());
    }

    void drawings(Stream& s, const Worksheet& sheet, bool hasFilter) {
        struct Shape {
            std::string container;  ///< up to ClientData
            Bytes object;
            const Comment* comment = nullptr;
            CellAddress cell;
        };
        std::vector<Shape> shapes;
        const std::uint32_t base = (nextCluster_) * 1024;
        const auto shapeId = [&] { return base + static_cast<std::uint32_t>(shapes.size()) + 1; };
        const auto head = [&](unsigned type, std::uint32_t flags) {
            return escher(2, type, 0xF00A, Bytes().u32(shapeId()).u32(flags).str());
        };
        const auto common = [&](unsigned type, unsigned options) {
            return Bytes()
                .u16(0x15)
                .u16(0x12)
                .u16(type)
                .u16(static_cast<unsigned>(shapes.size()) + 1)
                .u16(options)
                .zeros(12);
        };
        const std::string clientData = escher(0, 0, 0xF011, "");
        const io::Grid grid(sheet);

        for (const Drawing& d : sheet.getDrawings()) {
            if (d.anchor.row > kXlsRows || d.anchor.column > kXlsColumns) continue;
            const unsigned blip = picture(d);
            if (blip == 0) continue;
            const io::GridPoint from{d.anchor.column, d.anchor.row, d.offsetX, d.offsetY};
            const io::GridPoint to = grid.advance(from, d.width, d.height);
            std::vector<Property> options;
            if (d.rotation % 360 != 0)
                options.push_back({0x0004, static_cast<std::uint32_t>((d.rotation % 360 + 360) % 360) << 16});
            options.push_back({0x4104, blip});
            options.push_back({0x01BF, 0x00100000});
            options.push_back({0x01FF, 0x00080000});
            Shape shape;
            shape.container =
                head(75, 0xA00) + properties(options) + anchor(2, grid, grid.advance(from, 0, 0), to) + clientData;
            shape.object = common(8, 0x6011).u16(7).u16(2).u16(0xFFFF).u16(8).u16(2).u16(1).u32(0);
            shapes.push_back(std::move(shape));
        }
        if (hasFilter) {
            const CellRange& r = sheet.getAutoFilter()->range;
            for (std::uint32_t c = r.first.column; c <= r.last.column; ++c) {
                Shape shape;
                const io::GridPoint from{c, r.first.row, 0, 0}, to{c + 1, r.first.row + 1, 0, 0};
                shape.container = head(201, 0xA00) +
                    properties({{0x007F, 0x01040104}, {0x00BF, 0x00080008}, {0x01BF, 0x00010000}, {0x01FF, 0x00080000},
                        {0x03BF, 0x000A0000}}) +
                    anchor(1, grid, from, to) + clientData;
                shape.object = common(0x14, 0x2101)
                                   .u16(0x0C)
                                   .u16(0x14)
                                   .raw(std::string_view("\0\0\0\0\0\0\0\0\x64\0\x01\0\x0A\0\0\0\x10\0\x01\0", 20));
                shape.object.u16(0x13)
                    .u16(0x1FEE)
                    .raw(std::string_view("\0\0\0\0\x01\0\x01\x03\0\0\x02\0\x08\0\x57\0", 16))
                    .u32(0);
                shapes.push_back(std::move(shape));
            }
        }
        for (const auto& [cell, comment] : sheet.getComments()) {
            if (cell.row > kXlsRows || cell.column > kXlsColumns) continue;
            const io::GridPoint from{
                std::min(cell.column + 1, kXlsColumns), cell.row > 1 ? cell.row - 1 : 1, 15, cell.row > 1 ? 10 : 2};
            const io::GridPoint to = grid.advance(from, comment.width, comment.height);
            const std::uint32_t argb = comment.fillColor.resolve(workbook_.theme.colors.data());
            const std::uint32_t bgr = (argb & 0xFF) << 16 | (argb & 0xFF00) | (argb >> 16 & 0xFF);
            Shape shape;
            shape.container = head(202, 0xA00) +
                properties({{0x0080, static_cast<std::uint32_t>(shapes.size() + 1) << 16}, {0x00BF, 0x00080008},
                    {0x0158, 0}, {0x0181, bgr}, {0x0183, bgr}, {0x01BF, 0x00110010}, {0x023F, 0x00030003},
                    {0x03BF, comment.visible ? 0x00020000u : 0x00020002u}}) +
                anchor(3, grid, from, to) + clientData;
            shape.object = common(0x19, 0x4011).u16(0x0D).u16(0x16).zeros(22).u32(0);
            shape.comment = &comment;
            shape.cell = cell;
            shapes.push_back(std::move(shape));
        }
        if (shapes.empty()) return;

        const auto drawingId = static_cast<std::uint32_t>(++drawingCount_);
        const std::string textbox = escher(0, 0, 0xF00D, "");
        // The size of the containers covers all shapes, while the content is written split into records.
        std::vector<std::string> containers;
        std::size_t total = 0;
        for (const Shape& shape : shapes) {
            const std::size_t body = shape.container.size() + (shape.comment ? textbox.size() : 0);
            containers.push_back(escher(15, 0, 0xF004, shape.container, body));
            total += 8 + body;
        }
        const std::string root = escher(15, 0, 0xF004,
            escher(1, 0, 0xF009, std::string(16, '\0')) + escher(2, 0, 0xF00A, Bytes().u32(base).u32(5).str()));
        const auto lastId = base + static_cast<std::uint32_t>(shapes.size());
        const std::string info =
            escher(0, drawingId, 0xF008, Bytes().u32(static_cast<std::uint32_t>(shapes.size()) + 1).u32(lastId).str());
        const std::string group = escher(15, 0, 0xF003, root, root.size() + total);
        std::string first = escher(15, 0, 0xF002, info + group, info.size() + group.size() + total);
        for (std::uint32_t used = static_cast<std::uint32_t>(shapes.size()) + 1; used > 0;) {
            const std::uint32_t part = std::min<std::uint32_t>(used, 1024);
            clusters_.push_back({drawingId, part});
            ++nextCluster_;
            used -= part;
        }
        shapeCount_ += shapes.size() + 1;

        for (std::size_t i = 0; i < shapes.size(); ++i) {
            s.record(kDrawing, first + containers[i]);
            first.clear();
            s.record(kObj, shapes[i].object);
            if (shapes[i].comment) {
                s.record(kDrawing, textbox);
                commentText(s, *shapes[i].comment);
            }
        }
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            if (!shapes[i].comment) continue;
            const Comment& c = *shapes[i].comment;
            s.record(kNote,
                Bytes()
                    .u16(shapes[i].cell.row - 1)
                    .u16(shapes[i].cell.column - 1)
                    .u16(c.visible ? 2 : 0)
                    .u16(static_cast<unsigned>(i) + 1)
                    .string(c.author.empty() ? " " : c.author, 2)
                    .u8(0));
        }
    }

    void commentText(Stream& s, const Comment& comment) {
        Font small;
        small.name = "Tahoma";
        small.size = 9;
        std::u16string text;
        std::vector<std::pair<unsigned, unsigned>> runs;
        for (const RichText::Run& run : comment.text.runs()) {
            runs.emplace_back(static_cast<unsigned>(text.size()), font(run.font.value_or(small)));
            text += text::toUtf16(run.text);
        }
        if (text.size() > 4000) text.resize(4000);
        runs.erase(std::remove_if(runs.begin(), runs.end(), [&](const auto& r) { return r.first >= text.size(); }),
            runs.end());
        const bool empty = text.empty();
        s.record(kTextObject,
            Bytes()
                .u16(0x0212)
                .u16(0)
                .zeros(6)
                .u16(static_cast<unsigned>(text.size()))
                .u16(empty ? 0 : static_cast<unsigned>(runs.size() + 1) * 8)
                .zeros(4));
        if (empty) return;
        s.record(kContinue, Bytes().stringBody(text::fromUtf16(text)));
        Bytes b;
        for (const auto& [position, index] : runs) b.u16(position).u16(index).u32(0);
        s.record(kContinue, b.u16(static_cast<unsigned>(text.size())).u16(0).u32(0));
    }

    std::string drawingGroup() const {
        Bytes info;
        info.u32(nextCluster_ * 1024)
            .u32(static_cast<std::uint32_t>(clusters_.size()) + 1)
            .u32(static_cast<std::uint32_t>(shapeCount_))
            .u32(static_cast<std::uint32_t>(drawingCount_));
        for (const auto& [drawing, used] : clusters_) info.u32(drawing).u32(used);
        std::string body = escher(0, 0, 0xF006, info.str());
        if (!pictures_.empty()) {
            std::string store;
            for (const Picture& p : pictures_) {
                Bytes entry;
                entry.u8(p.type)
                    .u8(p.type)
                    .raw(p.id)
                    .u16(0xFF)
                    .u32(static_cast<std::uint32_t>(p.blip.size()))
                    .u32(p.references)
                    .u32(0)
                    .u32(0)
                    .raw(p.blip);
                store += escher(2, p.type, 0xF007, entry.str());
            }
            body += escher(15, static_cast<unsigned>(pictures_.size()), 0xF001, store);
        }
        body += properties({{0x00BF, 0x00080008}, {0x0181, 0x08000041}, {0x01C0, 0x08000040}});
        body += escher(0, 4, 0xF11E, Bytes().u32(0x0800000D).u32(0x0800000C).u32(0x08000017).u32(0x100000F7).str());
        return escher(15, 0, 0xF000, body);
    }

    // --- Document properties ---

    /// A section of the property stream; values are padded to a multiple of 4 bytes.
    class PropertySection {
    public:
        explicit PropertySection(const char (&format)[17]) : format_(format, 16) {
            items_.emplace_back(1, Bytes().u32(2).u16(65001).u16(0).str());
        }
        void text(unsigned id, const std::string& value, bool evenEmpty = false) {
            if (value.empty() && !evenEmpty) return;
            Bytes b;
            b.u32(0x1E).u32(static_cast<std::uint32_t>(value.size()) + 1).raw(value).u8(0);
            while (b.size() % 4 != 0) b.u8(0);
            items_.emplace_back(id, b.str());
        }
        void time(unsigned id, std::time_t t) {
            const std::uint64_t ticks =
                (static_cast<std::uint64_t>(t) + 11644473600ULL) * 10000000ULL;  // 100 ns since 1601
            items_.emplace_back(id,
                Bytes()
                    .u32(0x40)
                    .u32(static_cast<std::uint32_t>(ticks))
                    .u32(static_cast<std::uint32_t>(ticks >> 32))
                    .str());
        }
        void raw(unsigned id, std::string value) { items_.emplace_back(id, std::move(value)); }
        const std::string& format() const noexcept { return format_; }
        std::string str() const {
            Bytes directory, values;
            const std::size_t start = 8 + items_.size() * 8;
            for (const auto& [id, value] : items_) {
                directory.u32(id).u32(static_cast<std::uint32_t>(start + values.size()));
                values.raw(value);
            }
            Bytes b;
            b.u32(static_cast<std::uint32_t>(start + values.size())).u32(static_cast<std::uint32_t>(items_.size()));
            return b.raw(directory.str()).raw(values.str()).str();
        }

    private:
        std::string format_;
        std::vector<std::pair<unsigned, std::string>> items_;
    };

    static std::string propertyStream(const std::vector<PropertySection>& sections) {
        Bytes b;
        b.u16(0xFFFE).u16(0).u32(0x00020006).zeros(16).u32(static_cast<std::uint32_t>(sections.size()));
        std::size_t at = 28 + sections.size() * 20;
        std::string body;
        for (const PropertySection& s : sections) {
            b.raw(s.format()).u32(static_cast<std::uint32_t>(at + body.size()));
            body += s.str();
        }
        return b.raw(body).str();
    }

    std::string summary() const {
        const DocumentProperties& p = workbook_.getProperties();
        PropertySection s("\xE0\x85\x9F\xF2\xF9\x4F\x68\x10\xAB\x91\x08\x00\x2B\x27\xB3\xD9");
        s.text(2, p.title);
        s.text(3, p.subject);
        s.text(4, p.creator);
        s.text(5, p.keywords);
        s.text(6, p.description);
        s.text(8, p.lastModifiedBy);
        s.time(12, p.created);
        s.time(13, p.modified);
        s.text(18, "SharpExcel");
        return propertyStream({s});
    }

    std::string documentSummary() const {
        const DocumentProperties& p = workbook_.getProperties();
        PropertySection s("\x02\xD5\xCD\xD5\x9C\x2E\x1B\x10\x93\x97\x08\x00\x2B\x2C\xF9\xAE");
        s.text(2, p.category);
        s.text(14, p.manager);
        s.text(15, p.company);
        if (p.custom.empty()) return propertyStream({s});
        PropertySection own("\x05\xD5\xCD\xD5\x9C\x2E\x1B\x10\x93\x97\x08\x00\x2B\x2C\xF9\xAE");
        Bytes names;
        names.u32(static_cast<std::uint32_t>(p.custom.size()));
        unsigned id = 2;
        for (const auto& [name, value] : p.custom) {
            names.u32(id++).u32(static_cast<std::uint32_t>(name.size()) + 1).raw(name).u8(0);
        }
        while (names.size() % 4 != 0) names.u8(0);
        own.raw(0, names.str());
        id = 2;
        for (const auto& [name, value] : p.custom) {
            if (const auto* v = std::get_if<std::string>(&value)) own.text(id, *v, true);
            else if (const auto* b = std::get_if<bool>(&value))
                own.raw(id, Bytes().u32(0x0B).u16(*b ? 0xFFFF : 0).u16(0).str());
            else if (const auto* d = std::get_if<DateProperty>(&value)) own.time(id, d->timestamp);
            else if (const double n = std::get<double>(value); n == std::floor(n) && std::fabs(n) < 2147483648.0)
                own.raw(id, Bytes().u32(3).u32(static_cast<std::uint32_t>(static_cast<std::int32_t>(n))).str());
            else own.raw(id, Bytes().u32(5).f64(n).str());
            ++id;
        }
        return propertyStream({s, own});
    }

    struct SharedString {
        std::u16string text;
        std::vector<std::pair<unsigned, unsigned>> runs;
    };

    Workbook& workbook_;
    const std::function<CellValue(const Cell&)>& result_;
    Palette palette_;
    std::unordered_map<std::uint32_t, unsigned> xfs_;
    std::vector<std::uint32_t> order_;
    std::vector<Font> fonts_;
    std::unordered_map<std::string, unsigned, detail::TextHash> formats_;
    std::map<std::string, unsigned> fontIndex_;
    std::map<std::array<int, 3>, int> linkIndex_;
    std::map<std::string, int> futureNames_;
    std::map<std::string, std::size_t> pictureIndex_;
    detail::Poll poll_;
    std::vector<NameRecord> names_;
    std::vector<std::string> addIns_;
    std::vector<std::array<int, 3>> links_;
    std::vector<SharedString> strings_;
    std::unordered_map<std::string, unsigned, detail::TextHash> stringIndex_;
    std::size_t stringUses_ = 0;
    std::vector<Picture> pictures_;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> clusters_;
    std::uint32_t nextCluster_ = 1;
    std::size_t shapeCount_ = 0;
    int drawingCount_ = 0;
};

}  // namespace

std::string XlsWriter::saveToMemory() {
    const std::function<CellValue(const Cell&)> result = [this](const Cell& cell) { return resultOf(cell); };
    return XlsPackage(workbook_, result).build();
}

}  // namespace sharpexcel
