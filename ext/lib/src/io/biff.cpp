#include "io/biff.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "calc/function.hpp"
#include "util/guard.hpp"
#include "util/text.hpp"

namespace sharpexcel::biff {

// --- Strings ---------------------------------------------------------------------------

Bytes& Bytes::stringBody(std::string_view utf8) {
    const std::u16string wide = text::toUtf16(utf8);
    const bool narrow = std::all_of(wide.begin(), wide.end(), [](char16_t c) { return c < 0x100; });
    u8(narrow ? 0 : 1);
    for (char16_t c : wide) {
        if (narrow) u8(c);
        else u16(c);
    }
    return *this;
}

Bytes& Bytes::string(std::string_view utf8, int lengthBytes) {
    std::u16string wide = text::toUtf16(utf8);
    const std::size_t limit = lengthBytes == 1 ? 255 : 32767;
    if (wide.size() > limit) wide.resize(limit);
    if (lengthBytes == 1) u8(static_cast<unsigned>(wide.size()));
    else u16(static_cast<unsigned>(wide.size()));
    return stringBody(text::fromUtf16(wide));
}

std::string Cursor::characters(std::size_t count, bool wide) {
    std::u16string out;
    out.reserve(std::min<std::size_t>(count, 32768));
    while (count > 0) {
        // If we are at a CONTINUE boundary, the new part starts with a flag byte of its own.
        std::size_t segmentEnd = data_.size();
        if (breaks_) {
            const auto next = std::lower_bound(breaks_->begin(), breaks_->end(), at_);
            if (next != breaks_->end() && *next == at_ && !out.empty()) {
                wide = (u8() & 1) != 0;
                const auto after = std::upper_bound(breaks_->begin(), breaks_->end(), at_);
                if (after != breaks_->end()) segmentEnd = *after;
            } else if (next != breaks_->end()) {
                segmentEnd =
                    *next == at_ ? (std::next(next) != breaks_->end() ? *std::next(next) : data_.size()) : *next;
            }
        }
        const std::size_t width = wide ? 2 : 1;
        const std::size_t available = (segmentEnd - at_) / width;
        const std::size_t n = std::min(count, available);
        if (n == 0) {
            if (segmentEnd >= data_.size()) fail();
            at_ = segmentEnd;
            if (out.empty()) wide = (u8() & 1) != 0;
            continue;
        }
        for (std::size_t i = 0; i < n; ++i) out += static_cast<char16_t>(wide ? u16() : u8());
        count -= n;
    }
    return text::fromUtf16(out);
}

std::string Cursor::stringBody(std::size_t count) {
    const bool wide = (u8() & 1) != 0;
    return characters(count, wide);
}

std::string Cursor::string(int lengthBytes, std::vector<std::pair<unsigned, unsigned>>* runs) {
    const std::size_t count = lengthBytes == 1 ? u8() : u16();
    const unsigned flags = u8();
    const std::size_t runCount = flags & 8 ? u16() : 0;
    const std::size_t extended = flags & 4 ? u32() : 0;
    std::string out = characters(count, (flags & 1) != 0);
    for (std::size_t i = 0; i < runCount; ++i) {
        const unsigned position = u16();
        const unsigned font = u16();
        if (runs) runs->emplace_back(position, font);
    }
    skip(extended);
    return out;
}

// --- Errors ------------------------------------------------------------------------------

unsigned errorToByte(ErrorCode code) noexcept {
    static constexpr unsigned char kBytes[] = {0x00, 0x07, 0x0F, 0x17, 0x1D, 0x24, 0x2A};
    return kBytes[static_cast<std::size_t>(code)];
}

ErrorCode errorFromByte(unsigned value) noexcept {
    switch (value) {
        case 0x00: return ErrorCode::Null;
        case 0x07: return ErrorCode::Div0;
        case 0x0F: return ErrorCode::Value;
        case 0x17: return ErrorCode::Ref;
        case 0x1D: return ErrorCode::Name;
        case 0x24: return ErrorCode::Num;
        default: return ErrorCode::NA;
    }
}

// --- Function table --------------------------------------------------------------------------

namespace {

constexpr Function kFunctions[] = {{"COUNT", 0, 0, 30}, {"IF", 1, 2, 3}, {"ISNA", 2, 1, 1}, {"ISERROR", 3, 1, 1},
    {"SUM", 4, 0, 30}, {"AVERAGE", 5, 1, 30}, {"MIN", 6, 1, 30}, {"MAX", 7, 1, 30}, {"ROW", 8, 0, 1},
    {"COLUMN", 9, 0, 1}, {"NA", 10, 0, 0}, {"NPV", 11, 2, 30}, {"STDEV", 12, 1, 30}, {"DOLLAR", 13, 1, 2},
    {"FIXED", 14, 2, 3}, {"SIN", 15, 1, 1}, {"COS", 16, 1, 1}, {"TAN", 17, 1, 1}, {"ATAN", 18, 1, 1}, {"PI", 19, 0, 0},
    {"SQRT", 20, 1, 1}, {"EXP", 21, 1, 1}, {"LN", 22, 1, 1}, {"LOG10", 23, 1, 1}, {"ABS", 24, 1, 1}, {"INT", 25, 1, 1},
    {"SIGN", 26, 1, 1}, {"ROUND", 27, 2, 2}, {"LOOKUP", 28, 2, 3}, {"INDEX", 29, 2, 4}, {"REPT", 30, 2, 2},
    {"MID", 31, 3, 3}, {"LEN", 32, 1, 1}, {"VALUE", 33, 1, 1}, {"TRUE", 34, 0, 0}, {"FALSE", 35, 0, 0},
    {"AND", 36, 1, 30}, {"OR", 37, 1, 30}, {"NOT", 38, 1, 1}, {"MOD", 39, 2, 2}, {"DCOUNT", 40, 3, 3},
    {"DSUM", 41, 3, 3}, {"DAVERAGE", 42, 3, 3}, {"DMIN", 43, 3, 3}, {"DMAX", 44, 3, 3}, {"DSTDEV", 45, 3, 3},
    {"VAR", 46, 1, 30}, {"DVAR", 47, 3, 3}, {"TEXT", 48, 2, 2}, {"LINEST", 49, 1, 4}, {"TREND", 50, 1, 4},
    {"LOGEST", 51, 1, 4}, {"GROWTH", 52, 1, 4}, {"PV", 56, 3, 5}, {"FV", 57, 3, 5}, {"NPER", 58, 3, 5},
    {"PMT", 59, 3, 5}, {"RATE", 60, 3, 6}, {"MIRR", 61, 3, 3}, {"IRR", 62, 1, 2}, {"RAND", 63, 0, 0},
    {"MATCH", 64, 2, 3}, {"DATE", 65, 3, 3}, {"TIME", 66, 3, 3}, {"DAY", 67, 1, 1}, {"MONTH", 68, 1, 1},
    {"YEAR", 69, 1, 1}, {"WEEKDAY", 70, 1, 2}, {"HOUR", 71, 1, 1}, {"MINUTE", 72, 1, 1}, {"SECOND", 73, 1, 1},
    {"NOW", 74, 0, 0}, {"AREAS", 75, 1, 1}, {"ROWS", 76, 1, 1}, {"COLUMNS", 77, 1, 1}, {"OFFSET", 78, 3, 5},
    {"SEARCH", 82, 2, 3}, {"TRANSPOSE", 83, 1, 1}, {"TYPE", 86, 1, 1}, {"ATAN2", 97, 2, 2}, {"ASIN", 98, 1, 1},
    {"ACOS", 99, 1, 1}, {"CHOOSE", 100, 2, 30}, {"HLOOKUP", 101, 3, 4}, {"VLOOKUP", 102, 3, 4}, {"ISREF", 105, 1, 1},
    {"LOG", 109, 1, 2}, {"CHAR", 111, 1, 1}, {"LOWER", 112, 1, 1}, {"UPPER", 113, 1, 1}, {"PROPER", 114, 1, 1},
    {"LEFT", 115, 1, 2}, {"RIGHT", 116, 1, 2}, {"EXACT", 117, 2, 2}, {"TRIM", 118, 1, 1}, {"REPLACE", 119, 4, 4},
    {"SUBSTITUTE", 120, 3, 4}, {"CODE", 121, 1, 1}, {"FIND", 124, 2, 3}, {"CELL", 125, 1, 2}, {"ISERR", 126, 1, 1},
    {"ISTEXT", 127, 1, 1}, {"ISNUMBER", 128, 1, 1}, {"ISBLANK", 129, 1, 1}, {"T", 130, 1, 1}, {"N", 131, 1, 1},
    {"DATEVALUE", 140, 1, 1}, {"TIMEVALUE", 141, 1, 1}, {"SLN", 142, 3, 3}, {"SYD", 143, 4, 4}, {"DDB", 144, 4, 5},
    {"INDIRECT", 148, 1, 2}, {"CLEAN", 162, 1, 1}, {"MDETERM", 163, 1, 1}, {"MINVERSE", 164, 1, 1},
    {"MMULT", 165, 2, 2}, {"IPMT", 167, 4, 6}, {"PPMT", 168, 4, 6}, {"COUNTA", 169, 0, 30}, {"PRODUCT", 183, 0, 30},
    {"FACT", 184, 1, 1}, {"DPRODUCT", 189, 3, 3}, {"ISNONTEXT", 190, 1, 1}, {"STDEVP", 193, 1, 30},
    {"VARP", 194, 1, 30}, {"DSTDEVP", 195, 3, 3}, {"DVARP", 196, 3, 3}, {"TRUNC", 197, 1, 2}, {"ISLOGICAL", 198, 1, 1},
    {"DCOUNTA", 199, 3, 3}, {"FINDB", 205, 2, 3}, {"SEARCHB", 206, 2, 3}, {"REPLACEB", 207, 4, 4}, {"LEFTB", 208, 1, 2},
    {"RIGHTB", 209, 1, 2}, {"MIDB", 210, 3, 3}, {"LENB", 211, 1, 1}, {"ROUNDUP", 212, 2, 2}, {"ROUNDDOWN", 213, 2, 2},
    {"RANK", 216, 2, 3}, {"ADDRESS", 219, 2, 5}, {"DAYS360", 220, 2, 3}, {"TODAY", 221, 0, 0}, {"VDB", 222, 5, 7},
    {"MEDIAN", 227, 1, 30}, {"SUMPRODUCT", 228, 1, 30}, {"SINH", 229, 1, 1}, {"COSH", 230, 1, 1}, {"TANH", 231, 1, 1},
    {"ASINH", 232, 1, 1}, {"ACOSH", 233, 1, 1}, {"ATANH", 234, 1, 1}, {"DGET", 235, 3, 3}, {"INFO", 244, 1, 1},
    {"DB", 247, 4, 5}, {"FREQUENCY", 252, 2, 2}, {"ERROR.TYPE", 261, 1, 1}, {"AVEDEV", 269, 1, 30},
    {"BETADIST", 270, 3, 5}, {"GAMMALN", 271, 1, 1}, {"BETAINV", 272, 3, 5}, {"BINOMDIST", 273, 4, 4},
    {"CHIDIST", 274, 2, 2}, {"CHIINV", 275, 2, 2}, {"COMBIN", 276, 2, 2}, {"CONFIDENCE", 277, 3, 3},
    {"CRITBINOM", 278, 3, 3}, {"EVEN", 279, 1, 1}, {"EXPONDIST", 280, 3, 3}, {"FDIST", 281, 3, 3}, {"FINV", 282, 3, 3},
    {"FISHER", 283, 1, 1}, {"FISHERINV", 284, 1, 1}, {"FLOOR", 285, 2, 2}, {"GAMMADIST", 286, 4, 4},
    {"GAMMAINV", 287, 3, 3}, {"CEILING", 288, 2, 2}, {"HYPGEOMDIST", 289, 4, 4}, {"LOGNORMDIST", 290, 3, 3},
    {"LOGINV", 291, 3, 3}, {"NEGBINOMDIST", 292, 3, 3}, {"NORMDIST", 293, 4, 4}, {"NORMSDIST", 294, 1, 1},
    {"NORMINV", 295, 3, 3}, {"NORMSINV", 296, 1, 1}, {"STANDARDIZE", 297, 3, 3}, {"ODD", 298, 1, 1},
    {"PERMUT", 299, 2, 2}, {"POISSON", 300, 3, 3}, {"TDIST", 301, 3, 3}, {"WEIBULL", 302, 4, 4}, {"SUMXMY2", 303, 2, 2},
    {"SUMX2MY2", 304, 2, 2}, {"SUMX2PY2", 305, 2, 2}, {"CHITEST", 306, 2, 2}, {"CORREL", 307, 2, 2},
    {"COVAR", 308, 2, 2}, {"FORECAST", 309, 3, 3}, {"FTEST", 310, 2, 2}, {"INTERCEPT", 311, 2, 2},
    {"PEARSON", 312, 2, 2}, {"RSQ", 313, 2, 2}, {"STEYX", 314, 2, 2}, {"SLOPE", 315, 2, 2}, {"TTEST", 316, 4, 4},
    {"PROB", 317, 3, 4}, {"DEVSQ", 318, 1, 30}, {"GEOMEAN", 319, 1, 30}, {"HARMEAN", 320, 1, 30}, {"SUMSQ", 321, 0, 30},
    {"KURT", 322, 1, 30}, {"SKEW", 323, 1, 30}, {"ZTEST", 324, 2, 3}, {"LARGE", 325, 2, 2}, {"SMALL", 326, 2, 2},
    {"QUARTILE", 327, 2, 2}, {"PERCENTILE", 328, 2, 2}, {"PERCENTRANK", 329, 2, 3}, {"MODE", 330, 1, 30},
    {"TRIMMEAN", 331, 2, 2}, {"TINV", 332, 2, 2}, {"CONCATENATE", 336, 0, 30}, {"POWER", 337, 2, 2},
    {"RADIANS", 342, 1, 1}, {"DEGREES", 343, 1, 1}, {"SUBTOTAL", 344, 2, 30}, {"SUMIF", 345, 2, 3},
    {"COUNTIF", 346, 2, 2}, {"COUNTBLANK", 347, 1, 1}, {"ISPMT", 350, 4, 4}, {"DATEDIF", 351, 3, 3},
    {"ROMAN", 354, 1, 2}, {"HYPERLINK", 359, 1, 2}, {"AVERAGEA", 361, 1, 30}, {"MAXA", 362, 1, 30},
    {"MINA", 363, 1, 30}, {"STDEVPA", 364, 1, 30}, {"VARPA", 365, 1, 30}, {"STDEVA", 366, 1, 30}, {"VARA", 367, 1, 30}};

constexpr std::string_view kAddIns[] = {"ACCRINT", "ACCRINTM", "AMORDEGRC", "AMORLINC", "BESSELI", "BESSELJ", "BESSELK",
    "BESSELY", "BIN2DEC", "BIN2HEX", "BIN2OCT", "COMPLEX", "CONVERT", "COUPDAYBS", "COUPDAYS", "COUPDAYSNC", "COUPNCD",
    "COUPNUM", "COUPPCD", "CUMIPMT", "CUMPRINC", "DEC2BIN", "DEC2HEX", "DEC2OCT", "DELTA", "DISC", "DOLLARDE",
    "DOLLARFR", "DURATION", "EDATE", "EFFECT", "EOMONTH", "ERF", "ERFC", "FACTDOUBLE", "FVSCHEDULE", "GCD", "GESTEP",
    "HEX2BIN", "HEX2DEC", "HEX2OCT", "IMABS", "IMAGINARY", "IMARGUMENT", "IMCONJUGATE", "IMCOS", "IMDIV", "IMEXP",
    "IMLN", "IMLOG10", "IMLOG2", "IMPOWER", "IMPRODUCT", "IMREAL", "IMSIN", "IMSQRT", "IMSUB", "IMSUM", "INTRATE",
    "ISEVEN", "ISODD", "LCM", "MDURATION", "MROUND", "MULTINOMIAL", "NETWORKDAYS", "NOMINAL", "OCT2BIN", "OCT2DEC",
    "OCT2HEX", "PRICE", "PRICEDISC", "PRICEMAT", "QUOTIENT", "RANDBETWEEN", "RECEIVED", "SERIESSUM", "SQRTPI",
    "TBILLEQ", "TBILLPRICE", "TBILLYIELD", "WEEKNUM", "WORKDAY", "XIRR", "XNPV", "YEARFRAC", "YIELD", "YIELDDISC",
    "YIELDMAT"};

/// Functions whose result can be a reference (return class R).
bool returnsReference(std::string_view name) noexcept {
    return name == "INDEX" || name == "OFFSET" || name == "INDIRECT" || name == "CHOOSE" || name == "IF";
}

}  // namespace

const Function* functionByName(std::string_view upperName) {
    static const auto index = [] {
        std::unordered_map<std::string_view, const Function*> map;
        for (const Function& f : kFunctions) map.emplace(f.name, &f);
        return map;
    }();
    const auto it = index.find(upperName);
    return it == index.end() ? nullptr : it->second;
}

const Function* functionById(unsigned id) noexcept {
    const auto it = std::lower_bound(
        std::begin(kFunctions), std::end(kFunctions), id, [](const Function& f, unsigned v) { return f.id < v; });
    return it != std::end(kFunctions) && it->id == id ? &*it : nullptr;
}

bool isAddInFunction(std::string_view name) noexcept {
    return std::binary_search(std::begin(kAddIns), std::end(kAddIns), name);
}

// --- Compiling ------------------------------------------------------------------------------------

namespace {

using formula::Node;
using Kind = Node::Kind;

/// Token class: R reference, V single value, A array. Stored in bits 5-6 of the operand code.
enum class Class : unsigned { R = 0x00, V = 0x20, A = 0x40 };

class Compiler {
public:
    Compiler(const CompileContext& context, FormulaKind kind, CellAddress base)
        : context_(context), kind_(kind), base_(base) {}

    Compiled run(std::string_view formula) {
        const Node root = formula::parse(formula);
        const Class start = kind_ == FormulaKind::Array ? Class::A : kind_ == FormulaKind::Name ? Class::R : Class::V;
        node(root, start);
        if (tokens_.size() > 8000) unsupported("formula is too long");
        return {std::move(tokens_.str()), std::move(extra_.str())};
    }

private:
    [[noreturn]] static void unsupported(const std::string& what) {
        throw WriterException("Not supported in XLS: " + what);
    }

    void operand(unsigned code, Class c) { tokens_.u8(code + static_cast<unsigned>(c)); }

    void node(const Node& n, Class wanted) {
        // Operators produce values, not references.
        const Class inner = wanted == Class::A ? Class::A : Class::V;
        switch (n.kind) {
            case Kind::Number:
                if (n.number >= 0 && n.number <= 65535 && n.number == std::floor(n.number))
                    tokens_.u8(0x1E).u16(static_cast<unsigned>(n.number));
                else tokens_.u8(0x1F).f64(n.number);
                break;
            case Kind::String:
                if (text::toUtf16(n.text).size() > 255) unsupported("string constants longer than 255 characters");
                tokens_.u8(0x17).string(n.text, 1);
                break;
            case Kind::Boolean: tokens_.u8(0x1D).u8(n.boolean ? 1 : 0); break;
            case Kind::Error: tokens_.u8(0x1C).u8(errorToByte(n.error)); break;
            case Kind::Missing: tokens_.u8(0x16); break;
            case Kind::Group:
                node(n.children[0], wanted);
                tokens_.u8(0x15);
                break;
            case Kind::Negate:
            case Kind::Plus:
            case Kind::Percent:
                node(n.children[0], inner);
                tokens_.u8(n.kind == Kind::Plus ? 0x12 : n.kind == Kind::Negate ? 0x13 : 0x14);
                break;
            case Kind::Binary:
                node(n.children[0], inner);
                for (std::size_t i = 1; i < n.children.size(); ++i) {
                    node(n.children[i], inner);
                    tokens_.u8(0x03 + static_cast<unsigned>(n.children[i].op));
                }
                break;
            case Kind::Union:
                node(n.children[0], Class::R);
                for (std::size_t i = 1; i < n.children.size(); ++i) {
                    node(n.children[i], Class::R);
                    tokens_.u8(0x10);
                }
                break;
            case Kind::Intersection:
            case Kind::Range:
                node(n.children[0], Class::R);
                node(n.children[1], Class::R);
                tokens_.u8(n.kind == Kind::Range ? 0x11 : 0x0F);
                break;
            case Kind::Array: array(n); break;
            case Kind::Reference: reference(*n.reference, wanted); break;
            case Kind::Name: {
                const int index = context_.nameIndex(n.text, n.reference->sheet);
                if (index < 0) unsupported("undefined name '" + n.text + "'");
                operand(0x23, wanted);
                tokens_.u16(static_cast<unsigned>(index)).u16(0);
                break;
            }
            case Kind::Function: function(n, wanted); break;
            case Kind::Unsupported: unsupported("reference '" + n.text + "'");
        }
    }

    void array(const Node& n) {
        if (n.columns > 256 || n.rows > 65535) unsupported("large array constant");
        operand(0x20, Class::A);
        tokens_.zeros(7);
        extra_.u8(n.columns - 1).u16(n.rows - 1);
        for (const Node& item : n.children) {
            switch (item.kind) {
                case Kind::Number: extra_.u8(1).f64(item.number); break;
                case Kind::String: extra_.u8(2).string(item.text, 2); break;
                case Kind::Boolean: extra_.u8(4).u8(item.boolean ? 1 : 0).zeros(7); break;
                default: extra_.u8(16).u8(errorToByte(item.error)).zeros(7); break;
            }
        }
    }

    static unsigned columnField(const formula::CellRef& c, unsigned column) {
        return (column & 0xFF) | (c.absoluteColumn ? 0 : 0x4000) | (c.absoluteRow ? 0 : 0x8000);
    }

    void reference(const formula::Reference& r, Class wanted) {
        formula::CellRef first = r.first, last = r.last;
        if (first.column == 0) {
            first.column = 1, last.column = kXlsColumns;
            first.absoluteColumn = last.absoluteColumn = true;
        }
        if (first.row == 0) {
            first.row = 1, last.row = kXlsRows;
            first.absoluteRow = last.absoluteRow = true;
        }
        for (const formula::CellRef* c : {&first, &last}) {
            if (c->column > kXlsColumns || c->row > kXlsRows)
                unsupported("reference beyond IV65536 (" + r.toString() + ")");
        }
        // In conditional formats, validation and names, relative references are stored as offsets from the base
        // cell.
        const bool relative = kind_ == FormulaKind::Rule || kind_ == FormulaKind::Name;
        const auto put = [&](const formula::CellRef& c, unsigned& row, unsigned& column) {
            row = c.row - 1;
            column = c.column - 1;
            if (relative && !c.absoluteRow) row = (c.row - base_.row) & 0xFFFF;
            if (relative && !c.absoluteColumn) column = (c.column - base_.column) & 0xFF;
            column = columnField(c, column);
        };
        unsigned row1 = 0, column1 = 0, row2 = 0, column2 = 0;
        put(first, row1, column1);
        put(last, row2, column2);
        const bool area = r.isRange;
        if (!r.sheet.empty()) {
            const int sheet = context_.sheetIndex(r.sheet, r.lastSheet.empty() ? r.sheet : r.lastSheet);
            if (sheet < 0) {
                operand(area ? 0x3D : 0x3C, wanted);
                tokens_.zeros(area ? 10 : 6);
                return;
            }
            operand(area ? 0x3B : 0x3A, wanted);
            tokens_.u16(static_cast<unsigned>(sheet));
        } else {
            const bool offsets = relative && kind_ == FormulaKind::Rule;
            operand(area ? (offsets ? 0x2D : 0x25) : (offsets ? 0x2C : 0x24), wanted);
        }
        if (area) tokens_.u16(row1).u16(row2).u16(column1).u16(column2);
        else tokens_.u16(row1).u16(column1);
    }

    void function(const Node& n, Class wanted) {
        const auto count = static_cast<unsigned>(n.children.size());
        const Class own = wanted == Class::R && !returnsReference(n.text) ? Class::V : wanted;
        const Function* builtin = functionByName(n.text);
        if (builtin &&
            (count < static_cast<unsigned>(builtin->minimum) || count > static_cast<unsigned>(builtin->maximum))) {
            // As in FIXED(1.5): give up if an argument that is mandatory in the file cannot be filled in with
            // its default.
            if (n.text != "FIXED" || count != 1)
                unsupported(n.text + "() with " + std::to_string(count) + " arguments");
        }
        if (!builtin) {
            if (count > 29) unsupported(n.text + "() with more than 29 arguments");
            if (isAddInFunction(n.text)) {
                const auto [sheet, name] = context_.addIn(n.text);
                operand(0x39, Class::R);
                tokens_.u16(static_cast<unsigned>(sheet)).u16(static_cast<unsigned>(name)).u16(0);
            } else {
                operand(0x23, Class::R);
                tokens_.u16(static_cast<unsigned>(context_.futureName(n.text))).u16(0);
            }
        }
        for (std::size_t i = 0; i < n.children.size(); ++i) {
            const char expected = n.function ? n.function->classOf(i) : 'R';
            Class c = expected == 'A' ? Class::A : expected == 'R' ? Class::R : own == Class::A ? Class::A : Class::V;
            if (!builtin && c == Class::V) c = Class::R;
            node(n.children[i], c);
        }
        if (!builtin) {
            operand(0x22, own);
            tokens_.u8(count + 1).u16(255);
        } else if (builtin->fixed()) {
            operand(0x21, own);
            tokens_.u16(builtin->id);
        } else {
            unsigned given = count;
            if (n.text == "FIXED" && count == 1) {
                tokens_.u8(0x1E).u16(2);
                given = 2;
            }
            operand(0x22, own);
            tokens_.u8(given).u16(builtin->id);
        }
    }

    const CompileContext& context_;
    FormulaKind kind_;
    CellAddress base_;
    Bytes tokens_;
    Bytes extra_;
};

}  // namespace

Compiled compile(std::string_view formula, const CompileContext& context, FormulaKind kind, CellAddress base) {
    return Compiler(context, kind, base).run(formula);
}

// --- Decompiling ------------------------------------------------------------------------------------

namespace {

std::string quoteString(const std::string& s) { return "\"" + text::replaceAll(s, "\"", "\"\"") + "\""; }

std::string cellText(unsigned row, unsigned column, CellAddress base, bool offsets) {
    formula::CellRef c;
    c.absoluteColumn = (column & 0x4000) == 0;
    c.absoluteRow = (column & 0x8000) == 0;
    unsigned x = column & 0xFF;
    if (offsets && !c.absoluteRow) row = (row + base.row - 1) & 0xFFFF;
    if (offsets && !c.absoluteColumn) x = (x + base.column - 1) & 0xFF;
    c.row = row + 1;
    c.column = x + 1;
    return formula::cellRefToString(c);
}

std::string areaText(unsigned row1, unsigned row2, unsigned column1, unsigned column2, CellAddress base, bool offsets) {
    const std::string first = cellText(row1, column1, base, offsets), last = cellText(row2, column2, base, offsets);
    const auto absolute = [](unsigned column, unsigned bit) { return (column & bit) == 0 ? "$" : ""; };
    // Areas that cover the whole sheet are written as A:C or 2:5.
    if (row1 == 0 && row2 == 0xFFFF)
        return absolute(column1, 0x4000) + columnLetter((column1 & 0xFF) + 1) + ":" + absolute(column2, 0x4000) +
            columnLetter((column2 & 0xFF) + 1);
    if ((column1 & 0xFF) == 0 && (column2 & 0xFF) == 0xFF)
        return absolute(column1, 0x8000) + std::to_string(row1 + 1) + ":" + absolute(column2, 0x8000) +
            std::to_string(row2 + 1);
    return first + ":" + last;
}

}  // namespace

std::string decompile(
    std::string_view tokens, std::string_view extraData, const DecompileContext& context, CellAddress base) {
    // A formula has at most 1800 bytes in Excel 97-2003; a longer one only occurs in damaged or malicious
    // files.
    if (tokens.size() > 4096) throw ReaderException("XLS formula is too long");
    detail::checkInterrupt();
    Cursor c(tokens);
    Cursor extra(extraData);
    std::vector<std::string> stack;
    const auto pop = [&] {
        if (stack.empty()) throw ReaderException("Corrupt XLS formula");
        std::string s = std::move(stack.back());
        stack.pop_back();
        return s;
    };
    const auto call = [&](const std::string& name, unsigned count) {
        if (count > stack.size()) throw ReaderException("Corrupt XLS formula");
        std::string s = name + "(";
        for (std::size_t i = stack.size() - count; i < stack.size(); ++i)
            s += (i + count > stack.size() ? "," : "") + stack[i];
        stack.resize(stack.size() - count);
        stack.push_back(s + ")");
    };
    static constexpr std::string_view kOperators[] = {
        "+", "-", "*", "/", "^", "&", "<", "<=", "=", ">=", ">", "<>", " ", ",", ":"};
    while (c.left() > 0) {
        const unsigned raw = c.u8();
        // Drop the class bits of operand tokens: 0x44 (V) and 0x64 (A) → 0x24
        const unsigned code = raw >= 0x40 ? (raw & 0x1F) | 0x20 : raw;
        if (code >= 0x03 && code <= 0x11) {
            const std::string right = pop();
            if (stack.empty()) throw ReaderException("Corrupt XLS formula");
            stack.back() += kOperators[code - 0x03];
            stack.back() += right;
            continue;
        }
        switch (code) {
            case 0x12: stack.push_back("+" + pop()); break;
            case 0x13: stack.push_back("-" + pop()); break;
            case 0x14: stack.push_back(pop() + "%"); break;
            case 0x15: stack.push_back("(" + pop() + ")"); break;
            case 0x16: stack.emplace_back(); break;
            case 0x17: stack.push_back(quoteString(c.string(1))); break;
            case 0x19: {
                const unsigned flags = c.u8();
                const unsigned data = c.u16();
                if (flags & 0x04) c.skip((data + 1) * 2);  // jump table of CHOOSE
                else if (flags & 0x10) call("SUM", 1);
                break;
            }
            case 0x1C: stack.emplace_back(errorText(errorFromByte(c.u8()))); break;
            case 0x1D: stack.emplace_back(c.u8() ? "TRUE" : "FALSE"); break;
            case 0x1E: stack.push_back(std::to_string(c.u16())); break;
            case 0x1F: stack.push_back(text::numberToString(c.f64())); break;
            case 0x20: {
                c.skip(7);
                const unsigned columns = extra.u8() + 1, rows = extra.u16() + 1;
                std::string s = "{";
                for (unsigned r = 0; r < rows; ++r) {
                    for (unsigned k = 0; k < columns; ++k) {
                        if (k > 0) s += ',';
                        const unsigned type = extra.u8();
                        if (type == 2) {
                            s += quoteString(extra.string(2));
                        } else if (type == 1) {
                            s += text::numberToString(extra.f64());
                        } else {
                            const unsigned value = extra.u8();
                            extra.skip(7);
                            s += type == 4   ? (value ? "TRUE" : "FALSE")
                                : type == 16 ? std::string(errorText(errorFromByte(value)))
                                             : "\"\"";
                        }
                    }
                    if (r + 1 < rows) s += ';';
                }
                stack.push_back(s + "}");
                break;
            }
            case 0x21: {
                const Function* f = functionById(c.u16());
                if (!f) throw ReaderException("Unknown function in XLS formula");
                call(f->name, static_cast<unsigned>(f->minimum));
                break;
            }
            case 0x22: {
                const unsigned count = c.u8() & 0x7F;
                const unsigned id = c.u16() & 0x7FFF;
                if (id == 255) {
                    // Add-in or user-defined function: the first argument is the name of the function.
                    if (count == 0 || count > stack.size()) throw ReaderException("Corrupt XLS formula");
                    const std::size_t at = stack.size() - count;
                    std::string name = stack[at];
                    stack.erase(stack.begin() + static_cast<std::ptrdiff_t>(at));
                    if (text::startsWith(name, "_xlfn.")) name.erase(0, 6);
                    call(name, count - 1);
                } else {
                    const Function* f = functionById(id);
                    if (!f) throw ReaderException("Unknown function in XLS formula");
                    call(f->name, count);
                }
                break;
            }
            case 0x23: {
                const unsigned index = c.u16();
                c.skip(2);
                stack.push_back(context.name(index));
                break;
            }
            case 0x24:
            case 0x2C: {
                const unsigned row = c.u16(), column = c.u16();
                stack.push_back(cellText(row, column, base, code == 0x2C));
                break;
            }
            case 0x25:
            case 0x2D: {
                const unsigned r1 = c.u16(), r2 = c.u16(), c1 = c.u16(), c2 = c.u16();
                stack.push_back(areaText(r1, r2, c1, c2, base, code == 0x2D));
                break;
            }
            case 0x26:
            case 0x27:
            case 0x28: c.skip(6); break;  // tMemArea...: the actual expression follows
            case 0x29: c.skip(2); break;
            case 0x2A:
                c.skip(4);
                stack.emplace_back("#REF!");
                break;
            case 0x2B:
                c.skip(8);
                stack.emplace_back("#REF!");
                break;
            case 0x39: {
                const unsigned sheet = c.u16(), name = c.u16();
                c.skip(2);
                stack.push_back(context.externName(sheet, name));
                break;
            }
            case 0x3A: {
                const unsigned sheet = c.u16(), row = c.u16(), column = c.u16();
                stack.push_back(context.sheetPrefix(sheet) + cellText(row, column, base, false));
                break;
            }
            case 0x3B: {
                const unsigned sheet = c.u16(), r1 = c.u16(), r2 = c.u16(), c1 = c.u16(), c2 = c.u16();
                stack.push_back(context.sheetPrefix(sheet) + areaText(r1, r2, c1, c2, base, false));
                break;
            }
            case 0x3C:
                c.skip(6);
                stack.emplace_back("#REF!");
                break;
            case 0x3D:
                c.skip(10);
                stack.emplace_back("#REF!");
                break;
            default: throw ReaderException("Unsupported token in XLS formula");
        }
    }
    return pop();
}

}  // namespace sharpexcel::biff
