// Reader for Excel 97-2003 (.xls). Reads nearly all of BIFF8 and the values of BIFF5/7.
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

#include "core/palette.hpp"
#include "io/biff.hpp"
#include "io/common.hpp"
#include "io/layout.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/io.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"

namespace sharpexcel {

using namespace biff;

namespace {

struct Record {
    unsigned id = 0;
    std::string data;
    std::vector<std::size_t> breaks;  ///< where the CONTINUE parts start
};

/// Returns the records in order, appending the CONTINUE records that follow to the main record.
class RecordStream {
public:
    explicit RecordStream(std::string_view data, std::size_t at = 0) : data_(data), at_(at) {}
    bool next(Record& r) {
        if (at_ + 4 > data_.size()) return false;
        r.id = word(at_);
        r.breaks.clear();
        r.data = std::string(take());
        while (at_ + 4 <= data_.size() && word(at_) == 0x003C) {
            r.breaks.push_back(r.data.size());
            r.data += take();
        }
        return true;
    }

private:
    unsigned word(std::size_t at) const {
        return static_cast<unsigned char>(data_[at]) |
            static_cast<unsigned>(static_cast<unsigned char>(data_[at + 1])) << 8;
    }
    std::string_view take() {
        const std::size_t length = word(at_ + 2);
        const std::string_view body = data_.substr(at_ + 4, length);  // may be shorter in a truncated file
        at_ += 4 + length;
        if (at_ > data_.size()) at_ = data_.size();
        return body;
    }
    std::string_view data_;
    std::size_t at_;
};

struct SheetInfo {
    std::string name;
    std::size_t offset = 0;
    SheetState state = SheetState::Visible;
    bool worksheet = true;
};

struct NameInfo {
    std::string name;
    int builtin = -1;
    int scope = -1;
    bool hidden = false;
    bool function = false;
    std::string tokens, extra;
};

struct Book {
    enum class Kind { Internal, AddIn, External };
    Kind kind = Kind::Internal;
    std::vector<std::string> sheets;
    std::vector<std::string> names;
};

struct Picture {
    std::string data;
    std::string extension;
};

/// Header of an Office Art record.
struct ArtHeader {
    unsigned version, instance, type;
    std::size_t length;
};
bool readArt(Cursor& c, ArtHeader& h) {
    if (c.left() < 8) return false;
    const unsigned first = c.u16();
    h = {first & 15, first >> 4, c.u16(), 0};
    h.length = std::min<std::size_t>(c.u32(), c.left());
    return true;
}

class XlsParser {
public:
    using WantsSheet = std::function<bool(const std::string&)>;
    using WantsCell = std::function<bool(std::uint32_t, std::uint32_t, const std::string&)>;

    XlsParser(std::string stream, std::uint64_t maxExpandedSize, bool dataOnly)
        : stream_(std::move(stream)), budget_(maxExpandedSize), dataOnly_(dataOnly) {
        std::copy(std::begin(detail::kIndexedColors), std::end(detail::kIndexedColors), palette_);
    }

    std::vector<std::string> names() {
        globals();
        std::vector<std::string> out;
        for (const SheetInfo& s : sheets_) {
            if (s.worksheet) out.push_back(s.name);
        }
        return out;
    }

    std::unique_ptr<Workbook> load(const WantsSheet& wantsSheet, const WantsCell& wantsCell) {
        globals();
        try {
            pictureStore(pictureData_);
        } catch (const LimitException&) {
            throw;
        } catch (const Exception&) {
            // A damaged picture store must not prevent the cells from being read; keep what was decoded.
        }
        pictureData_ = std::string();
        auto workbook = std::make_unique<Workbook>();
        workbook->setDate1904(date1904_);
        if (!xfs_.empty() && !dataOnly_) {
            const std::size_t base = xfs_.size() > 15 ? 15 : 0;  // the first 15 records are style templates
            workbook->getDefaultStyle().apply(styleOf(xfs_[base]));
        }
        for (const Xf& xf : xfs_) styles_.push_back(dataOnly_ ? 0 : workbook->addStyle(styleOf(xf)));

        io::SheetSet set(*workbook, budget_);
        std::vector<Worksheet*> loaded;
        for (const SheetInfo& s : sheets_)
            loaded.push_back(s.worksheet && wantsSheet(s.name) ? &set.add(s.name) : nullptr);
        if (set.empty()) throw ReaderException("Workbook contains no matching worksheets");
        names(*workbook, loaded);
        for (std::size_t i = 0; i < loaded.size(); ++i) {
            if (!loaded[i]) continue;
            sheet_ = loaded[i];
            const std::string& name = sheets_[i].name;
            sheetStream(sheets_[i].offset, [&](std::uint32_t c, std::uint32_t r) { return wantsCell(c, r, name); });
        }
        for (std::size_t i = 0; i < loaded.size(); ++i) {
            if (loaded[i] && sheets_[i].state != SheetState::Visible) io::setState(*loaded[i], sheets_[i].state);
        }
        if (activeTab_ < loaded.size() && loaded[activeTab_])
            workbook->setActiveSheetIndex(workbook->getIndex(*loaded[activeTab_]));
        workbook->getSecurity().lockStructure = lockStructure_;
        workbook->touch();
        return workbook;
    }

private:
    struct Xf {
        unsigned font = 0, format = 0, flags = 0, align = 0, rotation = 0, indent = 0;
        std::uint32_t border1 = 0, border2 = 0;
        unsigned fill = 0;
    };

    // --- Workbook level -----------------------------------------------------------------

    std::string bytes(std::string_view raw) const { return text::decode(raw, codepage_ == 1200 ? 1252 : codepage_); }

    void globals() {
        RecordStream records(stream_);
        Record r;
        if (!records.next(r) || (r.id & 0xFF) != 0x09) throw ReaderException("Not a BIFF workbook stream");
        const unsigned version = r.data.size() >= 2 ? Cursor(r.data).u16() : 0;
        if (r.id != 0x0809 || (version != 0x0600 && version != 0x0500))
            throw ReaderException("Excel 4.0 and older files are not supported");
        biff8_ = version == 0x0600;
        while (records.next(r) && r.id != 0x000A) {
            Cursor c(r.data, &r.breaks);
            try {
                globalRecord(r, c);
            } catch (const LimitException&) {
                throw;
            } catch (const ReaderException&) {
                if (r.id == 0x002F || r.id == 0x0085 || r.id == 0x00FC) throw;  // the file cannot be read without these
            }
        }
    }

    void globalRecord(const Record& r, Cursor& c) {
        switch (r.id) {
            case 0x002F: throw ReaderException("The workbook is password protected; decrypt it before reading");
            case 0x0042: codepage_ = static_cast<int>(c.u16()); break;
            case 0x0022: date1904_ = c.u16() != 0; break;
            case 0x0012: lockStructure_ = c.u16() != 0; break;
            case 0x003D:
                c.skip(10);
                activeTab_ = c.u16();
                break;
            case 0x0085: {
                SheetInfo s;
                s.offset = c.u32();
                const unsigned state = c.u8() & 3;
                s.state = state == 1 ? SheetState::Hidden : state == 2 ? SheetState::VeryHidden : SheetState::Visible;
                s.worksheet = c.u8() == 0;
                if (biff8_) {
                    s.name = c.string(1);
                } else {
                    const std::size_t n = c.u8();
                    s.name = bytes(c.raw(n));
                }
                sheets_.push_back(std::move(s));
                break;
            }
            case 0x0031: {
                Font f;
                f.size = std::clamp(c.u16() / 20.0, 1.0, 409.0);
                const unsigned flags = c.u16();
                f.italic = flags & 2;
                f.strikethrough = flags & 8;
                fontColors_.push_back(c.u16());
                f.bold = c.u16() >= 600;
                const unsigned escapement = c.u16();
                f.superscript = escapement == 1;
                f.subscript = escapement == 2;
                f.underline = underlineOf(c.u8());
                c.skip(3);
                if (biff8_) {
                    f.name = c.string(1);
                } else {
                    const std::size_t n = c.u8();
                    f.name = bytes(c.raw(n));
                }
                f.name = io::usableFontName(std::move(f.name));
                fonts_.push_back(std::move(f));
                break;
            }
            case 0x041E: {
                const unsigned id = c.u16();
                if (biff8_) {
                    formats_[id] = io::usableFormat(c.string(2));
                } else {
                    const std::size_t n = c.u8();
                    formats_[id] = bytes(c.raw(n));
                }
                break;
            }
            case 0x00E0: {
                Xf x;
                x.font = c.u16();
                x.format = c.u16();
                x.flags = c.u16();
                x.align = c.u8();
                if (biff8_) {
                    x.rotation = c.u8();
                    x.indent = c.u8();
                    c.skip(1);
                    x.border1 = c.u32();
                    x.border2 = c.u32();
                    x.fill = c.u16();
                }
                xfs_.push_back(x);
                break;
            }
            case 0x0092: {
                const unsigned n = std::min(c.u16(), 56u);
                for (unsigned i = 0; i < n; ++i) {
                    const unsigned red = c.u8(), green = c.u8(), blue = c.u8();
                    c.skip(1);
                    palette_[i + 8] = 0xFF000000u | red << 16 | green << 8 | blue;
                }
                break;
            }
            case 0x00FC: {
                c.skip(4);
                const std::uint32_t n = c.u32();
                strings_.reserve(std::min<std::size_t>(n, r.data.size() / 3 + 1));
                for (std::uint32_t i = 0; i < n && c.left() > 0; ++i) {
                    std::vector<std::pair<unsigned, unsigned>> runs;
                    std::string s = c.string(2, &runs);
                    strings_.push_back({std::move(s), std::move(runs)});
                }
                break;
            }
            case 0x01AE: {
                Book b;
                const unsigned count = c.u16();
                const unsigned kind = c.u16();
                if (kind == 0x3A01) b.kind = Book::Kind::AddIn;
                else if (kind != 0x0401) {
                    b.kind = Book::Kind::External;
                    c.seek(2);
                    c.string(2);
                    for (unsigned i = 0; i < count && c.left() > 2; ++i) b.sheets.push_back(c.string(2));
                }
                books_.push_back(std::move(b));
                break;
            }
            case 0x0023:
                c.skip(6);
                if (books_.empty()) books_.emplace_back();
                if (biff8_) books_.back().names.push_back(c.string(1));
                break;
            case 0x0017:
                if (!biff8_) break;
                for (unsigned n = c.u16(); n > 0 && c.left() >= 6; --n) {
                    const unsigned book = c.u16(), first = c.u16(), last = c.u16();
                    links_.push_back({book, first, last});
                }
                break;
            case 0x0018: {
                NameInfo n;
                const unsigned flags = c.u16();
                c.skip(1);
                const std::size_t length = c.u8();
                const std::size_t size = c.u16();
                c.skip(2);
                n.scope = static_cast<int>(c.u16()) - 1;
                c.skip(4);
                n.name = biff8_ ? c.stringBody(length) : bytes(c.raw(length));
                n.hidden = flags & 1;
                n.function = flags & 0x0A;
                if (flags & 0x20 && !n.name.empty()) n.builtin = static_cast<unsigned char>(n.name[0]);
                n.tokens = std::string(c.raw(size));
                n.extra = std::string(c.raw(c.left()));
                names_.push_back(std::move(n));
                break;
            }
            case 0x00EB:
                // With large pictures Excel splits the store into several records (apart from CONTINUE).
                if (!dataOnly_) pictureData_ += r.data;
                break;
            default: break;
        }
    }

    static Underline underlineOf(unsigned v) noexcept {
        return v == 1   ? Underline::Single
            : v == 2    ? Underline::Double
            : v == 0x21 ? Underline::SingleAccounting
            : v == 0x22 ? Underline::DoubleAccounting
                        : Underline::None;
    }

    Color color(unsigned index) const {
        if (index >= 64) return {};
        return Color::argb(palette_[index]);
    }

    Font fontAt(unsigned index) const {
        if (index > 4) --index;  // index 4 does not exist in the file
        if (index >= fonts_.size()) return {};
        Font f = fonts_[index];
        f.color = color(fontColors_[index]);
        return f;
    }

    Style styleOf(const Xf& x) const {
        Style s;
        s.font = fontAt(x.font);
        const auto format = formats_.find(x.format);
        const char* builtin = NumberFormat::builtinCode(static_cast<int>(x.format));
        s.numberFormat = format != formats_.end() ? format->second : builtin ? builtin : "General";
        if (s.numberFormat.empty()) s.numberFormat = "General";
        s.protection.locked = x.flags & 1;
        s.protection.hidden = x.flags & 2;
        s.alignment.horizontal = static_cast<HorizontalAlignment>(x.align & 7);
        s.alignment.vertical = static_cast<VerticalAlignment>(std::min(x.align >> 4 & 7, 4u));
        s.alignment.wrapText = x.align & 8;
        if (!biff8_) return s;
        s.quotePrefix = x.flags & 8;
        s.alignment.textRotation = x.rotation == 255 ? 255
            : x.rotation > 90 && x.rotation <= 180   ? 90 - static_cast<int>(x.rotation)
                                                     : static_cast<int>(std::min(x.rotation, 90u));
        s.alignment.indent = static_cast<int>(x.indent & 15);
        s.alignment.shrinkToFit = x.indent & 0x10;
        s.alignment.readingOrder = static_cast<int>(std::min(x.indent >> 6, 2u));
        const auto border = [&](std::uint32_t style, std::uint32_t tone) {
            Border b;
            b.style = static_cast<BorderStyle>(std::min(style & 15, 13u));
            if (b.style != BorderStyle::None) b.color = color(tone & 0x7F);
            return b;
        };
        s.borders.left = border(x.border1, x.border1 >> 16);
        s.borders.right = border(x.border1 >> 4, x.border1 >> 23);
        s.borders.top = border(x.border1 >> 8, x.border2);
        s.borders.bottom = border(x.border1 >> 12, x.border2 >> 7);
        s.borders.diagonalDown = x.border1 >> 30 & 1;
        s.borders.diagonalUp = x.border1 >> 31;
        if (s.borders.diagonalDown || s.borders.diagonalUp)
            s.borders.diagonal = border(x.border2 >> 21, x.border2 >> 14);
        const unsigned pattern = x.border2 >> 26;
        if (pattern > 0 && pattern <= 18) {
            s.fill.type = static_cast<FillType>(pattern);
            s.fill.startColor = color(x.fill & 0x7F);
            if (pattern > 1) s.fill.endColor = color(x.fill >> 7 & 0x7F);
        }
        return s;
    }

    // --- Formula context --------------------------------------------------------------------

    std::string sheetName(int index) const {
        return index >= 0 && static_cast<std::size_t>(index) < sheets_.size()
            ? sheets_[static_cast<std::size_t>(index)].name
            : "";
    }

    DecompileContext context() const {
        DecompileContext c;
        c.sheetPrefix = [this](unsigned index) -> std::string {
            if (index >= links_.size()) return "#REF!";
            const auto& [book, first, last] = links_[index];
            if (book >= books_.size()) return "#REF!";
            const Book& b = books_[book];
            if (b.kind == Book::Kind::External) {
                const std::string sheet = first < b.sheets.size() ? b.sheets[first] : "Sheet1";
                return "'[" + std::to_string(book) + "]" + text::replaceAll(sheet, "'", "''") + "'!";
            }
            const std::string a = sheetName(static_cast<std::int16_t>(first)),
                              z = sheetName(static_cast<std::int16_t>(last));
            if (a.empty() || z.empty()) return "#REF!";
            if (first == last) return quoteSheetName(a) + "!";
            return "'" + text::replaceAll(a, "'", "''") + ":" + text::replaceAll(z, "'", "''") + "'!";
        };
        c.name = [this](unsigned index) -> std::string {
            if (index == 0 || index > names_.size()) return "#NAME?";
            const NameInfo& n = names_[index - 1];
            return n.builtin == 0x06 ? "Print_Area" : n.name;
        };
        c.externName = [this](unsigned link, unsigned index) -> std::string {
            if (link >= links_.size() || links_[link][0] >= books_.size()) return "#NAME?";
            const Book& b = books_[links_[link][0]];
            if (b.kind == Book::Kind::Internal)
                return index > 0 && index <= names_.size() ? names_[index - 1].name : "#NAME?";
            if (index == 0 || index > b.names.size()) return "#NAME?";
            const std::string& name = b.names[index - 1];
            return b.kind == Book::Kind::External ? "[" + std::to_string(links_[link][0]) + "]!" + name : name;
        };
        return c;
    }

    void names(Workbook& workbook, const std::vector<Worksheet*>& loaded) const {
        static constexpr std::string_view kBuiltins[] = {"", "", "", "", "", "", "Print_Area", "Print_Titles"};
        for (const NameInfo& n : names_) {
            if (n.function || text::startsWith(n.name, "_xlfn") || !biff8_) continue;
            Worksheet* scope = nullptr;
            if (n.scope >= 0) {
                if (static_cast<std::size_t>(n.scope) >= loaded.size() || !loaded[static_cast<std::size_t>(n.scope)])
                    continue;
                scope = loaded[static_cast<std::size_t>(n.scope)];
            }
            try {
                const std::string formula = decompile(n.tokens, n.extra, context(), {1, 1});
                if (n.builtin == 0x0D && scope) {
                    const auto [sheet, range] = splitSheetReference(formula);
                    if (const auto parsed = CellRange::tryParse(range); parsed && !dataOnly_)
                        scope->setAutoFilter(parsed->toString());
                } else if (n.builtin >= 0) {
                    if (scope && static_cast<std::size_t>(n.builtin) < std::size(kBuiltins) && !dataOnly_)
                        io::applyBuiltinName(kBuiltins[n.builtin], formula, *scope);
                } else {
                    workbook.addDefinedName({n.name, formula, scope, n.hidden});
                }
            } catch (const Exception&) {
                // A name that cannot be decoded does not prevent the rest of the file from being read.
            }
        }
    }

    // --- Sheet ------------------------------------------------------------------------------------

    struct SharedFormula {
        std::string tokens, extra;
        CellRange range;
        bool array = false;
    };
    struct PendingFormula {
        CellAddress cell;
        std::pair<unsigned, unsigned> key;
        CellValue result;
    };
    struct Object {
        unsigned type = 0, id = 0;
        RichText text;
    };
    struct Shape {
        unsigned type = 0, blip = 0;
        int rotation = 0;
        std::uint32_t fill = 0xFFFFE1;
        io::GridPoint from, to;
        bool anchored = false;
    };

    static CellRange readRange(Cursor& c) {
        const unsigned r1 = c.u16(), r2 = c.u16(), c1 = c.u16(), c2 = c.u16();
        return CellRange((c1 & 0xFF) + 1, r1 + 1, (c2 & 0xFF) + 1, r2 + 1);
    }
    static CellRange widen(CellRange r) {
        // In xls, 65536 rows / 256 columns mean "all of them".
        if (r.first.row == 1 && r.last.row == kXlsRows) r.last.row = kMaxRow;
        if (r.first.column == 1 && r.last.column == kXlsColumns) r.last.column = kMaxColumn;
        return r;
    }
    static std::vector<CellRange> readRangeList(Cursor& c) {
        std::vector<CellRange> out;
        for (unsigned n = c.u16(); n > 0; --n) out.push_back(widen(readRange(c)));
        return out;
    }

    Cell* target(
        unsigned row, unsigned column, unsigned xf, const std::function<bool(std::uint32_t, std::uint32_t)>& wants) {
        if (column > 255 || !wants(column + 1, row + 1)) return nullptr;
        Cell& cell = sheet_->getCell(column + 1, row + 1);
        if (xf < styles_.size()) cell.setStyleIndex(styles_[xf]);
        return &cell;
    }

    static double decodeRk(std::uint32_t rk) {
        double v = 0;
        if (rk & 2) {
            v = static_cast<double>(static_cast<std::int32_t>(rk) >> 2);
        } else {
            const std::uint64_t bits = static_cast<std::uint64_t>(rk & 0xFFFFFFFC) << 32;
            std::memcpy(&v, &bits, sizeof v);
        }
        return rk & 1 ? v / 100 : v;
    }

    CellValue sharedString(std::size_t index, const Font& base) const {
        if (index >= strings_.size()) return CellValue();
        const auto& [s, runs] = strings_[index];
        return runs.empty() || dataOnly_ ? CellValue(s) : CellValue(richText(s, runs, base));
    }

    RichText richText(const std::string& s, const std::vector<std::pair<unsigned, unsigned>>& runs,
        const std::optional<Font>& base) const {
        const std::u16string wide = text::toUtf16(s);
        RichText rich;
        const std::size_t start = runs.empty() ? wide.size() : std::min<std::size_t>(runs[0].first, wide.size());
        if (start > 0) {
            if (base) rich.addRun(text::fromUtf16(std::u16string_view(wide).substr(0, start)), *base);
            else rich.addText(text::fromUtf16(std::u16string_view(wide).substr(0, start)));
        }
        for (std::size_t i = 0; i < runs.size(); ++i) {
            const std::size_t from = std::min<std::size_t>(runs[i].first, wide.size());
            const std::size_t to =
                i + 1 < runs.size() ? std::min<std::size_t>(runs[i + 1].first, wide.size()) : wide.size();
            if (to > from)
                rich.addRun(text::fromUtf16(std::u16string_view(wide).substr(from, to - from)), fontAt(runs[i].second));
        }
        return rich;
    }

    void sheetStream(std::size_t offset, const std::function<bool(std::uint32_t, std::uint32_t)>& wants) {
        if (offset >= stream_.size()) throw ReaderException("Corrupt XLS file: sheet offset out of range");
        RecordStream records(stream_, offset);
        Record r;
        if (!records.next(r) || r.id != 0x0809) throw ReaderException("Corrupt XLS file: sheet stream not found");
        merges_.clear();
        arrays_.clear();
        shared_.clear();
        pending_.clear();
        objects_.clear();
        notes_.clear();
        art_.clear();
        automaticHeights_.clear();
        lastFormula_ = nullptr;
        rules_ = nullptr;
        frozen_ = false;
        int depth = 1;
        while (depth > 0 && records.next(r)) {
            if (r.id == 0x0809) ++depth;  // embedded chart substream
            else if (r.id == 0x000A) --depth;
            if (depth != 1 || r.id == 0x000A) continue;
            // Thousands of sheet records may point to the same stream; every read is deducted from the budget.
            budget_.spend(r.data.size() + 4);
            detail::checkInterrupt();
            Cursor c(r.data, &r.breaks);
            try {
                if (!cellRecord(r, c, wants) && !dataOnly_) settingRecord(r, c);
                else if (r.id == 0x00E5) merges(c);
            } catch (const LimitException&) {
                throw;
            } catch (const ReaderException&) {
                // A single damaged record must not lose the rest of the sheet.
            }
        }
        resolvePending();
        io::setMerges(*sheet_, std::move(merges_));
        io::setArrays(*sheet_, std::move(arrays_));
        if (!dataOnly_) placeObjects();
    }

    void merges(Cursor& c) {
        for (unsigned n = c.u16(); n > 0; --n) merges_.push_back(readRange(c));
    }

    bool cellRecord(const Record& r, Cursor& c, const std::function<bool(std::uint32_t, std::uint32_t)>& wants) {
        const auto position = [&](auto&& f) {
            const unsigned row = c.u16(), column = c.u16(), xf = c.u16();
            if (Cell* cell = target(row, column, xf, wants)) f(*cell);
            return true;
        };
        const auto store = [](Cell& cell, const CellValue& v) { cell.setValueExplicit(v, v.type()); };
        switch (r.id) {
            case 0x0203: return position([&](Cell& cell) { store(cell, c.f64()); });
            case 0x027E: return position([&](Cell& cell) { store(cell, decodeRk(c.u32())); });
            case 0x00FD: return position([&](Cell& cell) { store(cell, sharedString(c.u32(), cell.getStyle().font)); });
            case 0x0205:
                return position([&](Cell& cell) {
                    const unsigned value = c.u8();
                    if (c.u8()) store(cell, errorFromByte(value));
                    else store(cell, value != 0);
                });
            case 0x0204:
            case 0x00D6:
                return position([&](Cell& cell) {
                    if (biff8_) {
                        store(cell, c.string(2));
                    } else {
                        const std::size_t n = c.u16();
                        store(cell, bytes(c.raw(n)));
                    }
                });
            case 0x0201: return position([](Cell&) {});
            case 0x00BE:
            case 0x00BD: {
                const unsigned row = c.u16();
                unsigned column = c.u16();
                const std::size_t width = r.id == 0x00BD ? 6 : 2;
                while (c.left() >= width + 2) {
                    const unsigned xf = c.u16();
                    const double v = r.id == 0x00BD ? decodeRk(c.u32()) : 0;
                    Cell* cell = target(row, column++, xf, wants);
                    if (cell && r.id == 0x00BD) store(*cell, v);
                }
                return true;
            }
            case 0x0006: formula(c, wants); return true;
            case 0x0207:
                if (lastFormula_) {
                    std::string s;
                    if (biff8_) {
                        s = c.string(2);
                    } else {
                        const std::size_t n = c.u16();
                        s = bytes(c.raw(n));
                    }
                    setResult(s);
                }
                return true;
            case 0x04BC:
            case 0x0221: {
                const bool array = r.id == 0x0221;
                const unsigned r1 = c.u16(), r2 = c.u16(), c1 = c.u8(), c2 = c.u8();
                c.skip(array ? 6 : 2);
                SharedFormula f;
                f.array = array;
                f.range = CellRange(c1 + 1, r1 + 1, c2 + 1, r2 + 1);
                const std::size_t size = c.u16();
                f.tokens = std::string(c.raw(size));
                f.extra = std::string(c.raw(c.left()));
                shared_[array ? std::pair(r1, c1) : lastKey_] = std::move(f);
                return true;
            }
            default: return false;
        }
    }

    void setResult(CellValue v) {
        if (!pending_.empty() && pending_.back().cell == lastFormula_->getAddress()) pending_.back().result = v;
        if (lastFormula_->isFormula()) {
            Formula f = lastFormula_->getValue().formula();
            f.cached = v.isString() ? Formula::Result(v.string()) : Formula::Result();
            lastFormula_->setValueExplicit(CellValue(std::move(f)), DataType::Formula);
        } else {
            lastFormula_->setValueExplicit(v, v.type());
        }
    }

    void formula(Cursor& c, const std::function<bool(std::uint32_t, std::uint32_t)>& wants) {
        lastFormula_ = nullptr;
        const unsigned row = c.u16(), column = c.u16(), xf = c.u16();
        const std::string_view raw = c.raw(8);
        c.skip(6);
        const std::size_t size = c.u16();
        const std::string tokens(c.raw(std::min(size, c.left())));
        const std::string extra(c.raw(c.left()));
        Cell* cell = target(row, column, xf, wants);
        CellValue result;
        if (static_cast<unsigned char>(raw[6]) == 0xFF && static_cast<unsigned char>(raw[7]) == 0xFF) {
            const auto value = static_cast<unsigned char>(raw[2]);
            if (raw[0] == 1) result = value != 0;
            else if (raw[0] == 2) result = errorFromByte(value);
            else result = "";  // a STRING record follows if it is text
        } else {
            result = Cursor(raw).f64();
        }
        const unsigned first = tokens.empty() ? 0 : static_cast<unsigned char>(tokens[0]);
        if (first == 0x01 && tokens.size() >= 5) {
            Cursor t(tokens);
            t.skip(1);
            const unsigned masterRow = t.u16();
            lastKey_ = {masterRow, t.u16()};
        }
        if (!cell) return;
        lastFormula_ = cell;
        cell->setValueExplicit(result, result.type());
        if (!biff8_ || tokens.empty() || first == 0x02) return;
        if (first == 0x01) {
            pending_.push_back({cell->getAddress(), lastKey_, result});
            return;
        }
        assign(*cell, tokens, extra, result, std::nullopt);
    }

    void assign(Cell& cell, const std::string& tokens, const std::string& extra, const CellValue& result,
        const std::optional<CellRange>& array) {
        Formula f;
        try {
            f = Formula(decompile(tokens, extra, context(), array ? array->first : cell.getAddress()));
        } catch (const ReaderException&) {
            return;  // the result of a formula that cannot be decoded is kept as a value
        }
        budget_.spend(f.text.size());
        switch (result.type()) {
            case DataType::Number: f.cached = result.number(); break;
            case DataType::Boolean: f.cached = result.boolean(); break;
            case DataType::Error: f.cached = result.error(); break;
            case DataType::String: f.cached = result.string(); break;
            default: break;
        }
        f.arrayRange = array;
        cell.setValueExplicit(CellValue(std::move(f)), DataType::Formula);
    }

    /// Shared and array formulas are resolved last, because their definitions come after the cells.
    void resolvePending() {
        for (const PendingFormula& p : pending_) {
            const auto it = shared_.find(p.key);
            if (it == shared_.end()) continue;
            const SharedFormula& f = it->second;
            if (f.array) {
                if (p.cell != f.range.first) continue;
                assign(sheet_->getCell(p.cell), f.tokens, f.extra, p.result, f.range);
                arrays_.push_back(f.range);
            } else {
                assign(sheet_->getCell(p.cell), f.tokens, f.extra, p.result, std::nullopt);
            }
        }
    }

    void settingRecord(const Record& r, Cursor& c) {
        Worksheet& s = *sheet_;
        PageSetup& page = s.getPageSetup();
        SheetProtection& protection = s.getProtection();
        const auto text = [&]() -> std::string {
            if (c.left() < 2) return "";
            if (biff8_) return c.string(2);
            const std::size_t n = c.u8();
            return bytes(c.raw(n));
        };
        switch (r.id) {
            case 0x0208: {
                const unsigned row = c.u16();
                c.skip(4);
                const unsigned height = c.u16();
                c.skip(4);
                const std::uint32_t flags = c.u32();
                const unsigned xf = flags >> 16 & 0xFFF;
                const bool custom = flags & 0x40, hidden = flags & 0x20, styled = flags & 0x80;
                if (!custom && height > 0 && height < 0x8000) automaticHeights_[row + 1] = height / 20.0;
                if (!custom && !hidden && !(flags & 0x17) && !styled) break;
                RowDimension& d = s.getRowDimension(row + 1);
                if (custom) d.height = (height & 0x7FFF) / 20.0;
                d.visible = !hidden;
                d.outlineLevel = static_cast<int>(flags & 7);
                d.collapsed = flags & 0x10;
                if (styled && xf < styles_.size()) d.styleIndex = styles_[xf];
                break;
            }
            case 0x007D: {
                const unsigned first = c.u16();
                const unsigned last = std::min(c.u16(), 255u);
                const unsigned width = c.u16(), xf = c.u16(), flags = c.u16();
                for (unsigned i = first; i <= last; ++i) {
                    ColumnDimension& d = s.getColumnDimension(i + 1);
                    d.width = width / 256.0;
                    d.visible = !(flags & 1);
                    d.outlineLevel = static_cast<int>(flags >> 8 & 7);
                    d.collapsed = flags & 0x1000;
                    if (xf < styles_.size()) d.styleIndex = styles_[xf];
                }
                break;
            }
            case 0x0055:
                // A number of characters, while the width in the model includes the inner padding of 5 pixels.
                if (const unsigned width = c.u16(); width != 8 && s.defaultColumnWidth < 0)
                    s.defaultColumnWidth = width + 0.7109375;
                break;
            case 0x0099: s.defaultColumnWidth = c.u16() / 256.0; break;
            case 0x0225:
                if (c.u16() & 1) s.defaultRowHeight = c.u16() / 20.0;
                break;
            case 0x0014: s.getHeaderFooter().oddHeader = text(); break;
            case 0x0015: s.getHeaderFooter().oddFooter = text(); break;
            case 0x0083: page.horizontalCentered = c.u16() != 0; break;
            case 0x0084: page.verticalCentered = c.u16() != 0; break;
            case 0x002A: page.printHeadings = c.u16() != 0; break;
            case 0x002B: page.printGridlines = c.u16() != 0; break;
            case 0x0026: s.getPageMargins().left = c.f64(); break;
            case 0x0027: s.getPageMargins().right = c.f64(); break;
            case 0x0028: s.getPageMargins().top = c.f64(); break;
            case 0x0029: s.getPageMargins().bottom = c.f64(); break;
            case 0x00A1: {
                const unsigned paper = c.u16(), scale = c.u16(), start = c.u16(), width = c.u16(), height = c.u16(),
                               flags = c.u16();
                c.skip(4);
                if (!(flags & 4)) {
                    page.paperSize = static_cast<int>(paper);
                    if (scale >= 10 && scale <= 400) page.scale = static_cast<int>(scale);
                    if (!(flags & 0x40)) page.orientation = flags & 2 ? Orientation::Portrait : Orientation::Landscape;
                }  // 4: paper, scale and orientation were never set; the values in the record are invalid
                page.fitToWidth = static_cast<int>(width);
                page.fitToHeight = static_cast<int>(height);
                if (flags & 0x80) page.firstPageNumber = static_cast<int>(start);
                s.getPageMargins().header = c.f64();
                s.getPageMargins().footer = c.f64();
                break;
            }
            case 0x0081: {
                const unsigned flags = c.u16();
                s.summaryBelow = flags & 0x40;
                s.summaryRight = flags & 0x80;
                page.fitToPage = flags & 0x100;
                break;
            }
            case 0x001B:
            case 0x001A:
                for (unsigned n = c.u16(); n > 0; --n) {
                    (r.id == 0x001B ? s.rowBreaks : s.columnBreaks).push_back(c.u16());
                    if (biff8_) c.skip(4);
                }
                break;
            case 0x0012: protection.enabled = c.u16() != 0; break;
            case 0x0063: protection.protectObjects = c.u16() != 0; break;
            case 0x00DD: protection.protectScenarios = c.u16() != 0; break;
            case 0x0013:
                if (const unsigned hash = c.u16(); hash != 0) protection.passwordHash = text::hex(hash, 4);
                break;
            case 0x023E: {
                const unsigned flags = c.u16();
                s.showGridlines = flags & 2;
                s.showHeadings = flags & 4;
                frozen_ = flags & 8;
                s.showZeros = flags & 0x10;
                s.rightToLeft = flags & 0x40;
                if (flags & 0x800) s.viewMode = SheetViewMode::PageBreakPreview;
                break;
            }
            case 0x00A0: {
                const unsigned top = c.u16(), bottom = c.u16();
                if (bottom > 0) s.zoomScale = std::clamp(static_cast<int>(std::lround(100.0 * top / bottom)), 10, 400);
                break;
            }
            case 0x0041:
                if (frozen_) {
                    const unsigned x = c.u16(), y = c.u16();
                    if (x < 256) s.freezePane(CellAddress{x + 1, y + 1}.toString());
                }
                break;
            case 0x001D: {
                c.skip(7);
                if (c.u16() > 0) {
                    const unsigned r1 = c.u16(), r2 = c.u16(), c1 = c.u8(), c2 = c.u8();
                    s.selection = widen(CellRange(c1 + 1, r1 + 1, c2 + 1, r2 + 1));
                }
                break;
            }
            case 0x00E5: merges(c); break;
            case 0x0862:
                c.skip(16);
                if (const unsigned index = c.u32() & 0x7F; index >= 8 && index < 64) s.tabColor = color(index);
                break;
            case 0x01B8: hyperlink(c); break;
            case 0x0800: {
                c.skip(2);
                const CellRange range = readRange(c);
                std::string tip = text::decode(c.raw(c.left()), 1200);
                while (!tip.empty() && tip.back() == '\0') tip.pop_back();
                const auto it = s.getHyperlinks().find(range.first);
                if (it != s.getHyperlinks().end()) s.setHyperlink(range.first.toString(), {it->second.url, tip});
                break;
            }
            case 0x01BE: validation(c); break;
            case 0x01B0: {
                c.skip(12);
                s.getConditionalFormats().push_back({readRangeList(c), {}});
                rules_ = &s.getConditionalFormats().back();
                break;
            }
            case 0x01B1: rule(c); break;
            case 0x00EC: art_ += r.data; break;
            case 0x005D: {
                Object o;
                if (c.u16() == 0x15) {
                    c.skip(2);
                    o.type = c.u16();
                    o.id = c.u16();
                }
                objects_.push_back(std::move(o));
                break;
            }
            case 0x01B6: textObject(r, c); break;
            case 0x001C: {
                const unsigned row = c.u16(), column = c.u16(), flags = c.u16(), id = c.u16();
                if (!biff8_ || column > 255) break;
                Note n;
                n.cell = {column + 1, row + 1};
                n.visible = flags & 2;
                n.object = id;
                n.author = c.string(2);
                notes_.push_back(std::move(n));
                break;
            }
            default: break;
        }
    }

    /// PHPExcel writes the UTF-8 bytes of an address as separate UTF-16 units ("é" → C3 A9).
    static std::string repairUtf8(const std::string& url) {
        std::string bytes;
        for (char32_t ch : text::toUtf32(url)) {
            if (ch > 0xFF) return url;
            bytes += static_cast<char>(ch);
        }
        return text::isValidUtf8(bytes) ? bytes : url;
    }

    void hyperlink(Cursor& c) {
        const CellRange range = readRange(c);
        c.skip(20);
        const std::uint32_t flags = c.u32();
        const auto wide = [&] {
            const std::size_t n = c.u32();
            std::string s = text::decode(c.raw(n * 2), 1200);
            while (!s.empty() && s.back() == '\0') s.pop_back();
            return s;
        };
        if (flags & 0x10) wide();  // display name
        if (flags & 0x80) wide();  // target frame
        std::string url;
        if (flags & 1) {
            const std::string_view id = c.raw(16);
            if (static_cast<unsigned char>(id[0]) == 0xE0) {
                const std::size_t n = c.u32();
                url = text::decode(c.raw(n), 1200);
                url = repairUtf8(url.substr(0, url.find('\0')));
            } else if (static_cast<unsigned char>(id[0]) == 0x03) {
                const unsigned up = c.u16();
                const std::size_t n = c.u32();
                url = bytes(c.raw(n));
                url = url.substr(0, url.find('\0'));
                for (unsigned i = 0; i < std::min(up, 32u); ++i) url.insert(0, "../");
                c.skip(24);
                if (const std::uint32_t extended = c.u32(); extended > 0) {
                    const std::size_t length = c.u32();
                    c.skip(2);
                    url = text::decode(c.raw(length), 1200);
                }
            }
        }
        if (flags & 8) {
            const std::string location = wide();
            url = url.empty() ? "sheet://" + location : url + "#" + location;
        }
        if (!url.empty()) sheet_->setHyperlink(range.first.toString(), {url});
    }

    void validation(Cursor& c) {
        const std::uint32_t flags = c.u32();
        DataValidation v;
        v.type = static_cast<DataValidation::Type>(std::min(flags & 15, 7u));
        v.errorStyle = static_cast<DataValidation::ErrorStyle>(std::min(flags >> 4 & 7, 2u));
        v.allowBlank = flags & 0x100;
        v.showDropDown = !(flags & 0x200);
        v.showInputMessage = flags & 0x40000;
        v.showErrorMessage = flags & 0x80000;
        v.op = static_cast<DataValidation::Operator>(std::min(flags >> 20 & 15, 7u));
        for (std::string* text : {&v.promptTitle, &v.errorTitle, &v.prompt, &v.error}) {
            *text = c.string(2);
            if (*text == std::string(1, '\0')) text->clear();
        }
        std::string tokens[2];
        for (std::string& t : tokens) {
            const std::size_t size = c.u16();
            c.skip(2);
            t = std::string(c.raw(size));
        }
        const std::vector<CellRange> ranges = readRangeList(c);
        if (ranges.empty()) return;
        const auto decode = [&](const std::string& t) {
            return t.empty() ? std::string() : decompile(t, "", context(), ranges.front().first);
        };
        v.formula1 = decode(tokens[0]);
        v.formula2 = decode(tokens[1]);
        if (flags & 0x80) std::replace(v.formula1.begin(), v.formula1.end(), '\0', ',');
        sheet_->getDataValidations().emplace_back(ranges, std::move(v));
    }

    void rule(Cursor& c) {
        if (!rules_ || rules_->ranges.empty()) return;
        ConditionalRule rule;
        const unsigned type = c.u8(), op = c.u8();
        const std::size_t size1 = c.u16(), size2 = c.u16();
        rule.type = type == 1 ? ConditionalRule::Type::CellIs : ConditionalRule::Type::Expression;
        rule.op = static_cast<DataValidation::Operator>(op >= 1 && op <= 8 ? op - 1 : 2);
        const std::uint32_t flags = c.u32();
        const bool customFormat = c.u16() & 1;
        DifferentialStyle& d = rule.style;
        if (flags & 0x02000000) {
            const unsigned value = c.u16();  // block size for a custom format, its number for a built-in one
            if (customFormat) {
                d.numberFormat = c.string(2);
            } else if (const char* builtin = NumberFormat::builtinCode(static_cast<int>(value >> 8))) {
                d.numberFormat = builtin;
            }
        }
        if (flags & 0x04000000) {
            c.skip(68);
            const std::uint32_t options = c.u32();
            const unsigned weight = c.u16();
            c.skip(2);
            const unsigned underline = c.u8();
            c.skip(3);
            const std::uint32_t tone = c.u32();
            c.skip(4);
            const std::uint32_t kept = c.u32();
            c.skip(4);
            const std::uint32_t underlineKept = c.u32();
            c.skip(18);
            if (!(kept & 2)) {
                if (weight >= 600) d.bold = true;
                if (options & 2) d.italic = true;
            }
            if (!(kept & 0x80)) d.strikethrough = (options & 0x80) != 0;
            if (underlineKept == 0) d.underline = underlineOf(underline);
            if (tone < 64) d.fontColor = color(tone);
        }
        if (flags & 0x10000000) {
            const unsigned lines = c.u16();
            const std::uint32_t tones = c.u32();
            c.skip(2);
            Borders b;
            const auto side = [&](unsigned line, std::uint32_t tone) {
                return Border{static_cast<BorderStyle>(std::min(line & 15, 13u)), color(tone & 0x7F)};
            };
            b.left = side(lines, tones);
            b.right = side(lines >> 4, tones >> 7);
            b.top = side(lines >> 8, tones >> 16);
            b.bottom = side(lines >> 12, tones >> 23);
            d.borders = b;
        }
        if (flags & 0x20000000) {
            const unsigned pattern = c.u16() >> 10, tones = c.u16();
            Fill f;
            f.type = static_cast<FillType>(std::min(pattern, 18u));
            if (f.type == FillType::None) f.type = FillType::Solid;
            f.startColor = color(f.type == FillType::Solid ? tones >> 7 & 0x7F : tones & 0x7F);
            if (f.type != FillType::Solid) f.endColor = color(tones >> 7 & 0x7F);
            d.fill = f;
        }
        const CellAddress base = rules_->ranges.front().first;
        const std::string first(c.raw(size1));
        const std::string second(c.raw(size2));
        if (!first.empty()) rule.formulas.push_back(decompile(first, "", context(), base));
        if (!second.empty()) rule.formulas.push_back(decompile(second, "", context(), base));
        rules_->rules.push_back(std::move(rule));
    }

    // --- Drawing layer ----------------------------------------------------------------------------

    void pictureStore(const std::string& data) {
        Cursor c(data);
        ArtHeader h{};
        while (readArt(c, h)) {
            if (h.type == 0xF000 || h.type == 0xF001) continue;  // container: go inside
            const std::size_t end = c.at() + h.length;
            if (h.type == 0xF007) {
                Picture p;
                if (h.length > 36 + 8) {
                    c.skip(33);
                    const std::size_t nameLength = c.u8();
                    c.skip(2 + nameLength);
                    ArtHeader blip{};
                    if (c.at() < end && readArt(c, blip)) {
                        const std::size_t ids = blip.instance & 1 ? 32 : 16;
                        const bool bitmap =
                            blip.type == 0xF01D || blip.type == 0xF01E || blip.type == 0xF01F || blip.type == 0xF02A;
                        if (bitmap && blip.length > ids + 1) {
                            c.skip(ids + 1);
                            p.data = std::string(c.raw(blip.length - ids - 1));
                            p.extension = blip.type == 0xF01E ? "png" : blip.type == 0xF01F ? "bmp" : "jpeg";
                            if (p.extension == "bmp") p.data = bitmapHeader(p.data) + p.data;
                        }
                    }
                }
                pictures_.push_back(std::move(p));
            }
            c.seek(end);
        }
    }

    /// Puts the 14-byte BMP file header in front of DIB data.
    static std::string bitmapHeader(const std::string& dib) {
        Cursor c(dib);
        const std::uint32_t header = c.u32();
        std::uint32_t colors = 0;
        if (dib.size() >= 40) {
            c.seek(14);
            const unsigned bits = c.u16();
            c.seek(32);
            colors = c.u32();
            if (colors == 0 && bits <= 8) colors = 1u << bits;
        }
        const std::uint32_t offset = 14 + header + std::min(colors, 256u) * 4;
        return "BM" + Bytes().u32(static_cast<std::uint32_t>(dib.size() + 14)).u32(0).u32(offset).str();
    }

    void textObject(const Record& r, Cursor& c) {
        if (objects_.empty() || r.breaks.empty()) return;
        c.skip(10);
        const std::size_t length = c.u16();
        const std::size_t runBytes = c.u16();
        c.seek(r.breaks[0]);
        const std::string s = c.stringBody(length);
        std::vector<std::pair<unsigned, unsigned>> runs;
        if (r.breaks.size() > 1 && runBytes >= 8) {
            c.seek(r.breaks.back());
            for (std::size_t i = 0; i + 1 < runBytes / 8; ++i) {
                const unsigned position = c.u16(), font = c.u16();
                c.skip(4);
                runs.emplace_back(position, font);
            }
        }
        objects_.back().text = richText(s, runs, std::nullopt);
    }

    void placeObjects() {
        std::vector<Shape> shapes;
        const io::Grid grid(*sheet_, &automaticHeights_);
        Cursor c(art_);
        ArtHeader h{};
        while (readArt(c, h)) {
            if (h.version == 15) {
                if (h.type == 0xF004) shapes.emplace_back();
                continue;
            }
            const std::size_t end = c.at() + h.length;
            if (!shapes.empty()) {
                Shape& s = shapes.back();
                if (h.type == 0xF00A) {
                    s.type = h.instance;
                } else if (h.type == 0xF00B) {
                    for (unsigned i = 0; i < h.instance && c.at() + 6 <= end; ++i) {
                        const unsigned id = c.u16();
                        const std::uint32_t value = c.u32();
                        if ((id & 0x3FFF) == 0x0104) s.blip = value;
                        else if ((id & 0x3FFF) == 0x0004)
                            s.rotation = static_cast<int>(static_cast<std::int32_t>(value) / 65536);
                        else if ((id & 0x3FFF) == 0x0181 && value >> 24 == 0)
                            s.fill = (value & 0xFF) << 16 | (value & 0xFF00) | (value >> 16 & 0xFF);
                    }
                } else if (h.type == 0xF010 && h.length >= 18) {
                    c.skip(2);
                    for (io::GridPoint* p : {&s.from, &s.to}) {
                        p->column = std::min(c.u16(), 255u) + 1;
                        const unsigned dx = c.u16();
                        p->row = c.u16() + 1;
                        const unsigned dy = c.u16();
                        p->x = static_cast<int>(dx) * grid.columnWidth(p->column) / 1024;
                        p->y = static_cast<int>(dy) * grid.rowHeight(p->row) / 256;
                    }
                    s.anchored = true;
                }
            }
            c.seek(end);
        }
        if (!shapes.empty()) shapes.erase(shapes.begin());  // root group

        for (const Shape& s : shapes) {
            if (s.blip == 0 || s.blip > pictures_.size() || !s.anchored) continue;
            const Picture& p = pictures_[s.blip - 1];
            if (p.data.empty()) continue;
            Drawing d;
            budget_.spend(p.data.size());
            d.data = p.data;
            d.extension = io::imageExtension(d.data, "." + p.extension);
            d.anchor = {s.from.column, s.from.row};
            d.offsetX = s.from.x;
            d.offsetY = s.from.y;
            d.rotation = s.rotation;
            grid.distance(s.from, s.to, d.width, d.height);
            sheet_->getDrawings().push_back(std::move(d));
        }
        std::map<unsigned, std::size_t> noteObjects;  // object number → position in objects_
        for (std::size_t i = 0; i < objects_.size(); ++i) {
            if (objects_[i].type == 0x19) noteObjects[objects_[i].id] = i;
        }
        for (const Note& n : notes_) {
            Comment comment;
            comment.author = n.author == " " ? "" : n.author;
            comment.visible = n.visible;
            if (const auto found = noteObjects.find(n.object); found != noteObjects.end()) {
                const std::size_t i = found->second;
                comment.text = objects_[i].text;
                if (i < shapes.size() && shapes[i].anchored) {
                    grid.distance(shapes[i].from, shapes[i].to, comment.width, comment.height);
                    comment.fillColor = Color::argb(0xFF000000u | shapes[i].fill);
                }
            }
            sheet_->getComments()[n.cell] = std::move(comment);
        }
    }

    struct Note {
        CellAddress cell;
        bool visible = false;
        unsigned object = 0;
        std::string author;
    };

    std::string stream_;
    detail::Budget budget_;
    bool dataOnly_;
    bool biff8_ = true;
    int codepage_ = 1252;
    bool date1904_ = false;
    bool lockStructure_ = false;
    std::size_t activeTab_ = 0;
    std::uint32_t palette_[64];
    std::vector<SheetInfo> sheets_;
    std::vector<Font> fonts_;
    std::vector<unsigned> fontColors_;
    std::map<unsigned, std::string> formats_;
    std::vector<Xf> xfs_;
    std::vector<std::uint32_t> styles_;
    std::vector<std::pair<std::string, std::vector<std::pair<unsigned, unsigned>>>> strings_;
    std::vector<Book> books_;
    std::vector<std::array<unsigned, 3>> links_;
    std::vector<NameInfo> names_;
    std::vector<Picture> pictures_;
    std::string pictureData_;  ///< parts of the picture store; decoded before the first sheet

    // The sheet being read
    Worksheet* sheet_ = nullptr;
    Cell* lastFormula_ = nullptr;
    std::pair<unsigned, unsigned> lastKey_{};
    std::map<std::pair<unsigned, unsigned>, SharedFormula> shared_;
    std::vector<PendingFormula> pending_;
    std::vector<CellRange> merges_;
    std::vector<CellRange> arrays_;
    ConditionalFormat* rules_ = nullptr;
    bool frozen_ = false;
    std::string art_;
    io::RowHeights automaticHeights_;
    std::vector<Object> objects_;
    std::vector<Note> notes_;
};

using PropertyValue = std::variant<std::monostate, std::string, double, bool, DateProperty>;

/// A section of an OLE property stream (SummaryInformation and DocumentSummaryInformation)
struct PropertySection {
    std::map<std::uint32_t, PropertyValue> values;
    std::map<std::uint32_t, std::string> names;  ///< names of the user-defined properties

    void copyText(std::uint32_t id, std::string& target) const {
        const auto it = values.find(id);
        if (it != values.end() && std::holds_alternative<std::string>(it->second))
            target = std::get<std::string>(it->second);
    }
    void copyTime(std::uint32_t id, std::time_t& target) const {
        const auto it = values.find(id);
        if (it != values.end() && std::holds_alternative<DateProperty>(it->second))
            target = std::get<DateProperty>(it->second).timestamp;
    }
};

std::string propertyText(std::string_view raw, int codepage) {
    // PHPExcel declares code page 1252 but writes UTF-8.
    std::string s = codepage != 1200 && text::isValidUtf8(raw) ? std::string(raw) : text::decode(raw, codepage);
    return s.substr(0, s.find('\0'));
}

PropertySection readSection(const std::string& data, std::size_t index) {
    PropertySection out;
    Cursor c(data);
    c.skip(24);
    if (index >= c.u32()) return out;
    c.seek(28 + index * 20 + 16);
    const std::size_t section = c.u32();
    c.seek(section + 4);
    const std::uint32_t count = std::min(c.u32(), 1000u);
    std::vector<std::pair<std::uint32_t, std::size_t>> items;
    int codepage = 1252;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t id = c.u32();
        items.emplace_back(id, section + c.u32());
    }
    for (const auto& [id, at] : items) {
        if (id != 1) continue;
        c.seek(at);
        if ((c.u32() & 0xFFFF) == 2) codepage = static_cast<int>(c.u16());
    }
    for (const auto& [id, at] : items) {
        c.seek(at);
        if (id == 0) {  // dictionary: number → name
            const std::uint32_t names = std::min(c.u32(), 1000u);
            for (std::uint32_t i = 0; i < names; ++i) {
                const std::uint32_t key = c.u32();
                const std::size_t length = std::min<std::size_t>(c.u32(), 1024);
                out.names[key] = propertyText(c.raw(codepage == 1200 ? length * 2 : length), codepage);
                if (codepage == 1200 && length % 2 != 0) c.skip(2);
            }
            continue;
        }
        switch (c.u32() & 0xFFFF) {
            case 0x02: out.values[id] = static_cast<double>(static_cast<std::int16_t>(c.u16())); break;
            case 0x03: out.values[id] = static_cast<double>(static_cast<std::int32_t>(c.u32())); break;
            case 0x05: out.values[id] = c.f64(); break;
            case 0x0B: out.values[id] = c.u16() != 0; break;
            case 0x1E: {
                const std::size_t size = c.u32();
                out.values[id] = propertyText(c.raw(std::min(size, c.left())), codepage);
                break;
            }
            case 0x1F: {
                const std::size_t size = c.u32();
                out.values[id] = propertyText(c.raw(std::min(size, c.left() / 2) * 2), 1200);
                break;
            }
            case 0x40: {
                const std::uint64_t low = c.u32();
                const std::uint64_t ticks = low | static_cast<std::uint64_t>(c.u32()) << 32;  // 100 ns since 1601
                if (ticks > 116444736000000000ULL)
                    out.values[id] = DateProperty{static_cast<std::time_t>(ticks / 10000000ULL - 11644473600ULL)};
                break;
            }
            default: break;
        }
    }
    return out;
}

void readProperties(const ole::Reader& container, DocumentProperties& p) {
    const auto section = [&](const char* stream, std::size_t index, const auto& use) {
        if (!container.contains(stream)) return;
        try {
            use(readSection(container.read(stream), index));
        } catch (const ReaderException&) {
            // Silently skip document properties if they are damaged.
        }
    };
    section("\x05SummaryInformation", 0, [&](const PropertySection& s) {
        s.copyText(2, p.title);
        s.copyText(3, p.subject);
        s.copyText(4, p.creator);
        s.copyText(5, p.keywords);
        s.copyText(6, p.description);
        s.copyText(8, p.lastModifiedBy);
        s.copyTime(12, p.created);
        s.copyTime(13, p.modified);
    });
    section(
        "\x05"
        "DocumentSummaryInformation",
        0, [&](const PropertySection& s) {
            s.copyText(2, p.category);
            s.copyText(14, p.manager);
            s.copyText(15, p.company);
        });
    section(
        "\x05"
        "DocumentSummaryInformation",
        1, [&](const PropertySection& s) {
            for (const auto& [id, value] : s.values) {
                const auto name = s.names.find(id);
                if (id < 2 || name == s.names.end() || name->second.empty()) continue;
                if (const auto* v = std::get_if<std::string>(&value)) p.setCustomProperty(name->second, *v);
                else if (const auto* n = std::get_if<double>(&value)) p.setCustomProperty(name->second, *n);
                else if (const auto* b = std::get_if<bool>(&value)) p.setCustomProperty(name->second, *b);
                else if (const auto* d = std::get_if<DateProperty>(&value)) p.setCustomProperty(name->second, *d);
            }
        });
}

std::string workbookStream(std::string_view data) {
    if (!ole::looksLikeOle(data)) return std::string(data);  // BIFF stream without a container
    const ole::Reader container(data);
    if (container.contains("EncryptedPackage"))
        throw ReaderException("The workbook is password protected; decrypt it before reading");
    for (const char* name : {"Workbook", "Book"}) {
        if (container.contains(name)) return container.read(name);
    }
    throw ReaderException("Not an Excel file: the OLE container has no workbook stream");
}

}  // namespace

std::vector<std::string> XlsReader::listWorksheetNamesFromMemory(std::string_view data) {
    return XlsParser(workbookStream(data), maxExpandedSize_, true).names();
}

std::unique_ptr<Workbook> XlsReader::loadFromMemory(std::string_view data) {
    XlsParser parser(workbookStream(data), maxExpandedSize_, readDataOnly_);
    auto workbook = parser.load([this](const std::string& name) { return wantsSheet(name); },
        [this](std::uint32_t c, std::uint32_t r, const std::string& name) { return wantsCell(c, r, name); });
    if (!readDataOnly_ && ole::looksLikeOle(data)) readProperties(ole::Reader(data), workbook->getProperties());
    return workbook;
}

}  // namespace sharpexcel
