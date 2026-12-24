// Logical functions and the IS... family.
#include <algorithm>
#include <cmath>

#include "calc/engine.hpp"
#include "calc/function.hpp"

namespace sharpexcel::calc {

namespace {

/// Boolean values of the arguments; text in ranges is skipped.
std::vector<bool> booleans(const Call& c) {
    std::vector<bool> out;
    for (std::size_t i = 0; i < c.size(); ++i) {
        c.forEach(i, [&](const Value& v, bool fromReference) {
            if (v.isError()) fail(v.error());
            if (v.isBoolean() || v.isNumber() || !fromReference) out.push_back(toBoolean(v));
        });
    }
    if (out.empty()) fail(ErrorCode::Value);
    return out;
}

const Value& pick(const Array& a, std::uint32_t r, std::uint32_t c) {
    static const Value kOutside(ErrorCode::NA);
    if (a.rows == 1) r = 0;
    if (a.columns == 1) c = 0;
    return r < a.rows && c < a.columns ? a.at(r, c) : kOutside;
}

bool spreads(const Call& c, const Value& v) {
    if (v.isArray()) return v.array().items.size() > 1;
    return c.context.arrayMode && v.isReference() && v.areas().size() == 1 && !v.areas()[0].range.isSingleCell();
}

Value branch(const Call& c, std::size_t i, const Value& absent) {
    if (i >= c.node.children.size()) return absent;
    const Value v = c.evaluate(i);
    return v.isMissing() ? Value(0) : v;
}

Value ifFunction(Call& c) {
    const Value condition = c.evaluate(0);
    if (!spreads(c, condition)) {
        const Value v = c.context.engine.toScalar(condition, c.context);
        if (v.isError()) return v;
        return toBoolean(v) ? branch(c, 1, true) : branch(c, 2, false);
    }
    Engine& engine = c.context.engine;
    const Array test = engine.toArray(condition);
    const Array yes = engine.toArray(branch(c, 1, true));
    const Array no = engine.toArray(branch(c, 2, false));
    Array out(std::max({test.rows, yes.rows, no.rows}), std::max({test.columns, yes.columns, no.columns}));
    for (std::uint32_t r = 0; r < out.rows; ++r) {
        for (std::uint32_t k = 0; k < out.columns; ++k) {
            const Value& t = pick(test, r, k);
            try {
                out.at(r, k) = t.isError() ? t : toBoolean(t) ? pick(yes, r, k) : pick(no, r, k);
            } catch (const FormulaError& e) {
                out.at(r, k) = e.code;
            }
        }
    }
    return out;
}

template <class Test>
Value ifError(Call& c, Test isBad) {
    const Value v = c.evaluate(0);
    Engine& engine = c.context.engine;
    if (!spreads(c, v)) {
        const Value scalar = engine.toScalar(v, c.context);
        if (isBad(scalar)) return branch(c, 1, 0);
        return scalar.isEmpty() ? Value(0) : scalar;
    }
    Array out = engine.toArray(v);
    const Array alternative = engine.toArray(branch(c, 1, 0));
    for (std::uint32_t r = 0; r < out.rows; ++r) {
        for (std::uint32_t k = 0; k < out.columns; ++k) {
            if (isBad(out.at(r, k))) out.at(r, k) = pick(alternative, r, k);
        }
    }
    return out;
}

bool isNotAvailable(const Value& v) { return v.isError() && v.error() == ErrorCode::NA; }

}  // namespace

std::vector<FunctionInfo> logicalFunctions() {
    constexpr unsigned kLazy = FunctionInfo::Lazy;
    constexpr unsigned kErrors = FunctionInfo::AcceptsErrors;
    return {
        {"TRUE", 0, 0, "", [](Call&) -> Value { return true; }},
        {"FALSE", 0, 0, "", [](Call&) -> Value { return false; }},
        {"NOT", 1, 1, "V", [](Call& c) -> Value { return !c.boolean(0); }},
        {"AND", 1, -1, "R",
            [](Call& c) -> Value {
                const auto v = booleans(c);
                return std::all_of(v.begin(), v.end(), [](bool b) { return b; });
            }},
        {"OR", 1, -1, "R",
            [](Call& c) -> Value {
                const auto v = booleans(c);
                return std::any_of(v.begin(), v.end(), [](bool b) { return b; });
            }},
        {"XOR", 1, -1, "R",
            [](Call& c) -> Value {
                const auto v = booleans(c);
                return std::count(v.begin(), v.end(), true) % 2 == 1;
            }},
        {"IF", 1, 3, "V", ifFunction, kLazy},
        {"IFERROR", 2, 2, "V", [](Call& c) -> Value { return ifError(c, [](const Value& v) { return v.isError(); }); },
            kLazy},
        {"IFNA", 2, 2, "V", [](Call& c) -> Value { return ifError(c, isNotAvailable); }, kLazy},
        {"IFS", 2, -1, "V",
            [](Call& c) -> Value {
                for (std::size_t i = 0; i + 1 < c.node.children.size(); i += 2) {
                    const Value v = c.evaluateScalar(i);
                    if (v.isError()) return v;
                    if (toBoolean(v)) return branch(c, i + 1, 0);
                }
                return ErrorCode::NA;
            },
            kLazy},
        {"SWITCH", 3, -1, "V",
            [](Call& c) -> Value {
                const Value v = c.evaluateScalar(0);
                if (v.isError()) return v;
                const std::size_t n = c.node.children.size();
                std::size_t i = 1;
                for (; i + 1 < n; i += 2) {
                    const Value candidate = c.evaluateScalar(i);
                    if (candidate.isError()) return candidate;
                    if (compare(v, candidate) == 0) return branch(c, i + 1, 0);
                }
                return i < n ? branch(c, i, 0) : Value(ErrorCode::NA);
            },
            kLazy},

        // --- Information ---
        {"NA", 0, 0, "", [](Call&) -> Value { return ErrorCode::NA; }},
        {"ISBLANK", 1, 1, "V", [](Call& c) -> Value { return c[0].isEmpty(); }, kErrors},
        {"ISERROR", 1, 1, "V", [](Call& c) -> Value { return c[0].isError(); }, kErrors},
        {"ISERR", 1, 1, "V", [](Call& c) -> Value { return c[0].isError() && !isNotAvailable(c[0]); }, kErrors},
        {"ISNA", 1, 1, "V", [](Call& c) -> Value { return isNotAvailable(c[0]); }, kErrors},
        {"ISNUMBER", 1, 1, "V", [](Call& c) -> Value { return c[0].isNumber(); }, kErrors},
        {"ISTEXT", 1, 1, "V", [](Call& c) -> Value { return c[0].isString(); }, kErrors},
        {"ISNONTEXT", 1, 1, "V", [](Call& c) -> Value { return !c[0].isString(); }, kErrors},
        {"ISLOGICAL", 1, 1, "V", [](Call& c) -> Value { return c[0].isBoolean(); }, kErrors},
        {"ISEVEN", 1, 1, "V",
            [](Call& c) -> Value {
                if (c[0].isBoolean()) return ErrorCode::Value;
                return std::fmod(std::trunc(c.number(0)), 2) == 0;
            }},
        {"ISODD", 1, 1, "V",
            [](Call& c) -> Value {
                if (c[0].isBoolean()) return ErrorCode::Value;
                return std::fmod(std::trunc(c.number(0)), 2) != 0;
            }},
        {"ISREF", 1, 1, "R", [](Call& c) -> Value { return c[0].isReference(); }, kErrors},
        {"ISFORMULA", 1, 1, "R",
            [](Call& c) -> Value {
                const Area& area = c.areas(0).at(0);
                c.context.engine.noteRead(area.range.first);
                const Cell* cell = area.sheet->findCell(area.range.first);
                return cell && cell->isFormula();
            }},
        {"N", 1, 1, "R",
            [](Call& c) -> Value {
                const Value v = c.scalar(0);
                if (v.isError()) return v;
                return v.isNumber() || v.isBoolean() ? toNumber(v) : 0;
            }},
        {"TYPE", 1, 1, "R",
            [](Call& c) -> Value {
                if (c[0].isArray() || (c[0].isReference() && !c[0].areas().at(0).range.isSingleCell())) return 64;
                const Value v = c.scalar(0);
                return v.isString() ? 2 : v.isBoolean() ? 4 : v.isError() ? 16 : 1;
            },
            kErrors},
        {"ERROR.TYPE", 1, 1, "V",
            [](Call& c) -> Value {
                return c[0].isError() ? Value(static_cast<int>(c[0].error()) + 1) : Value(ErrorCode::NA);
            },
            kErrors},
        {"SHEET", 0, 1, "R",
            [](Call& c) -> Value {
                const Workbook& book = c.context.engine.workbook();
                if (!c.has(0)) return book.getIndex(c.context.sheet) + 1;
                if (c[0].isReference()) return book.getIndex(*c[0].areas().at(0).sheet) + 1;
                const Worksheet* sheet = book.getSheetByName(c.text(0));
                return sheet ? Value(book.getIndex(*sheet) + 1) : Value(ErrorCode::NA);
            }},
        {"SHEETS", 0, 1, "R",
            [](Call& c) -> Value {
                return c.has(0) ? c.areas(0).size() : c.context.engine.workbook().getSheetCount();
            }},
        {"INFO", 1, 1, "V",
            [](Call& c) -> Value {
                const std::string what = c.text(0);
                if (what == "numfile") return c.context.engine.workbook().getSheetCount();
                if (what == "recalc") return "Automatic";
                if (what == "release") return "16.0";
                if (what == "system") return "pcdos";
                if (what == "origin") return "$A:$A$1";
                return ErrorCode::Value;
            }},
    };
}

}  // namespace sharpexcel::calc
