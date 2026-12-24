#include "calc/value.hpp"

#include <cmath>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "core/input.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

double toNumber(const Value& v) {
    switch (v.type()) {
        case Value::Type::Number: return v.number();
        case Value::Type::Boolean: return v.boolean() ? 1 : 0;
        case Value::Type::Empty:
        case Value::Type::Missing: return 0;
        case Value::Type::Error: fail(v.error());
        case Value::Type::String: {
            // Text such as "12", "%5", "2026-12-23" and "1,234.5" (not "1.234,5") is converted to a number.
            static const FormatOptions kDefaults;
            if (const auto parsed = detail::parseInput(v.string(), kDefaults)) return parsed->value;
            fail(ErrorCode::Value);
        }
        case Value::Type::Array:
            if (!v.array().items.empty()) return toNumber(v.array().items.front());
            fail(ErrorCode::Value);
        case Value::Type::Reference: fail(ErrorCode::Value);
    }
    fail(ErrorCode::Value);
}

bool toBoolean(const Value& v) {
    if (v.isBoolean()) return v.boolean();
    if (v.isString()) {
        if (text::iequals(v.string(), "TRUE")) return true;
        if (text::iequals(v.string(), "FALSE")) return false;
        fail(ErrorCode::Value);
    }
    return toNumber(v) != 0;
}

std::string toText(const Value& v) {
    switch (v.type()) {
        case Value::Type::String: return v.string();
        case Value::Type::Number: return text::numberToText(v.number());
        case Value::Type::Boolean: return v.boolean() ? "TRUE" : "FALSE";
        case Value::Type::Empty:
        case Value::Type::Missing: return "";
        case Value::Type::Error: fail(v.error());
        case Value::Type::Array:
            if (!v.array().items.empty()) return toText(v.array().items.front());
            return "";
        case Value::Type::Reference: break;
    }
    fail(ErrorCode::Value);
}

bool approximatelyEqual(double a, double b) noexcept {
    if (a == b) return true;
    const double difference = std::fabs(a - b);
    return difference < std::fabs(a) * 4e-15 && difference < std::fabs(b) * 4e-15;
}

int compare(const Value& a, const Value& b) {
    // An empty cell behaves like the empty value of the type it is compared with.
    const auto filled = [](const Value& v, const Value& other) -> Value {
        if (!v.isEmpty() && !v.isMissing()) return v;
        if (other.isString()) return Value("");
        if (other.isBoolean()) return Value(false);
        return Value(0);
    };
    const Value x = filled(a, b);
    const Value y = filled(b, a);
    const auto rank = [](const Value& v) { return v.isNumber() ? 0 : v.isString() ? 1 : 2; };
    if (rank(x) != rank(y)) return rank(x) < rank(y) ? -1 : 1;
    if (x.isNumber()) {
        if (approximatelyEqual(x.number(), y.number())) return 0;
        return x.number() < y.number() ? -1 : 1;
    }
    if (x.isString()) return text::compare(x.string(), y.string());
    return static_cast<int>(x.boolean()) - static_cast<int>(y.boolean());
}

bool isTooLong(const std::string& s) noexcept { return s.size() > kMaxText && text::utf16Length(s) > kMaxText; }

Value limitedText(std::string s) { return isTooLong(s) ? Value(ErrorCode::Value) : Value(std::move(s)); }

Value fromCellValue(const CellValue& v) {
    switch (v.type()) {
        case DataType::Null: return Value();
        case DataType::Number: return v.number();
        case DataType::Boolean: return v.boolean();
        case DataType::String: return v.sharedText();
        case DataType::Error: return v.error();
        case DataType::RichText: return v.richText().plainText();
        case DataType::Formula: return fromCellValue(CellValue(v.formula().cached));
    }
    return Value();
}

CellValue toCellValue(const Value& v) {
    switch (v.type()) {
        case Value::Type::Number: return v.number();
        case Value::Type::Boolean: return v.boolean();
        case Value::Type::String: return v.sharedText();
        case Value::Type::Error: return v.error();
        case Value::Type::Array: return v.array().items.empty() ? CellValue() : toCellValue(v.array().items.front());
        default: return CellValue();
    }
}

// --- Call helpers -------------------------------------------------------------------------

int Call::integer(std::size_t i) const {
    const double v = std::trunc(number(i));
    if (v < -2147483647.0 || v > 2147483647.0) fail(ErrorCode::Num);
    return static_cast<int>(v);
}

static double calendarShift(const Call& c) { return c.context.engine.workbook().isDate1904() ? 1462 : 0; }

double Call::day(const Value& v) const {
    const double serial = toNumber(v);
    if (serial < 0) fail(ErrorCode::Num);
    return numeric::requireDay(serial + calendarShift(*this));
}

double Call::day(std::size_t i) const { return day(scalar(i)); }

Value Call::fromDay(double day) const {
    const double serial = numeric::requireDay(day) - calendarShift(*this);
    return serial < 0 ? Value(ErrorCode::Num) : Value(serial);
}

Value Call::scalar(std::size_t i) const { return context.engine.toScalar((*this)[i], context); }

Value Call::evaluate(std::size_t i) const {
    if (i >= node.children.size()) fail(ErrorCode::Value);
    return context.engine.evaluate(node.children[i], context);
}

Value Call::evaluateScalar(std::size_t i) const { return context.engine.toScalar(evaluate(i), context); }

void Call::forEach(std::size_t i, const std::function<void(const Value&, bool)>& f) const {
    const Value& v = (*this)[i];
    if (v.isReference()) {
        for (const Area& area : v.areas()) {
            context.engine.forEachCell(area, [&](const Value& item, const Cell&) {
                if (!item.isEmpty()) f(item, true);
            });
        }
    } else if (v.isArray()) {
        for (const Value& item : v.array().items) {
            if (!item.isEmpty()) f(item, true);
        }
    } else {
        f(v.isMissing() ? Value(0) : v, false);
    }
}

std::vector<double> Call::numbers(std::size_t from, std::size_t to) const {
    std::vector<double> out;
    for (std::size_t i = from; i < args.size() && i < to; ++i) {
        forEach(i, [&](const Value& v, bool fromReference) {
            if (v.isError()) fail(v.error());
            if (v.isNumber()) out.push_back(v.number());
            else if (!fromReference) out.push_back(toNumber(v));
        });
    }
    return out;
}

Array Call::array(std::size_t i) const { return context.engine.toArray((*this)[i]); }

std::vector<double> Call::matrix(std::size_t i, std::uint32_t& rows, std::uint32_t& columns) const {
    const Array a = array(i);
    rows = a.rows;
    columns = a.columns;
    std::vector<double> out;
    out.reserve(a.items.size());
    for (const Value& v : a.items) {
        if (v.isError()) fail(v.error());
        if (!v.isNumber()) fail(ErrorCode::Value);
        out.push_back(v.number());
    }
    return out;
}

void Call::pairs(std::size_t a, std::size_t b, std::vector<double>& x, std::vector<double>& y) const {
    const Array left = array(a);
    const Array right = array(b);
    if (left.items.size() != right.items.size()) fail(ErrorCode::NA);
    for (std::size_t i = 0; i < left.items.size(); ++i) {
        if (left.items[i].isError()) fail(left.items[i].error());
        if (right.items[i].isError()) fail(right.items[i].error());
        if (!left.items[i].isNumber() || !right.items[i].isNumber()) continue;
        x.push_back(left.items[i].number());
        y.push_back(right.items[i].number());
    }
}

const Areas& Call::areas(std::size_t i) const {
    const Value& v = (*this)[i];
    if (v.isError()) fail(v.error());
    if (!v.isReference()) fail(ErrorCode::Value);
    return v.areas();
}

// --- Criteria ----------------------------------------------------------------------------------

Criterion::Criterion(const Value& criterion) {
    if (!criterion.isString()) {
        operand_ = criterion.isEmpty() || criterion.isMissing() ? Value(0) : criterion;
        return;
    }
    std::string_view s = criterion.string();
    if (s.empty()) {
        emptyText_ = true;
        return;
    }
    bool explicitOp = true;
    if (text::startsWith(s, "<>")) op_ = Op::NotEqual, s.remove_prefix(2);
    else if (text::startsWith(s, "<=")) op_ = Op::LessEqual, s.remove_prefix(2);
    else if (text::startsWith(s, ">=")) op_ = Op::GreaterEqual, s.remove_prefix(2);
    else if (s[0] == '<') op_ = Op::Less, s.remove_prefix(1);
    else if (s[0] == '>') op_ = Op::Greater, s.remove_prefix(1);
    else if (s[0] == '=') s.remove_prefix(1);
    else explicitOp = false;
    if (s.empty() && explicitOp && (op_ == Op::Equal || op_ == Op::NotEqual)) {
        blank_ = true;
        return;
    }
    static const FormatOptions kDefaults;
    if (const auto parsed = detail::parseInput(s, kDefaults)) {
        operand_ = parsed->value;
    } else if (text::iequals(s, "TRUE") || text::iequals(s, "FALSE")) {
        operand_ = text::iequals(s, "TRUE");
    } else if (const auto code = parseErrorText(s)) {
        operand_ = *code;
    } else {
        operand_ = std::string(s);
        pattern_ = std::string(s);
        if (detail::hasWildcard(s) && (op_ == Op::Equal || op_ == Op::NotEqual)) wildcard_.emplace(s);
    }
}

bool Criterion::matches(const Value& v) const {
    if (emptyText_) return v.isEmpty() || (v.isString() && v.string().empty());
    if (blank_) return v.isEmpty() == (op_ == Op::Equal);
    bool equal = false;
    if (operand_.isError()) {
        equal = v.isError() && v.error() == operand_.error();
    } else if (v.isError()) {
        return op_ == Op::NotEqual;
    } else if (operand_.isNumber() && v.isString()) {
        // Numbers stored as text behave like numbers when testing for equality.
        const auto number = text::parseNumber(text::trim(v.string()));
        equal = number && *number == operand_.number();
        if (op_ != Op::Equal && op_ != Op::NotEqual) return false;
    } else if (operand_.isString() && v.isString()) {
        if (op_ == Op::Equal || op_ == Op::NotEqual) {
            equal = wildcard_ ? wildcard_->matches(v.string()) : text::compare(pattern_, v.string()) == 0;
        } else {
            const int order = text::compare(v.string(), operand_.string());
            return op_ == Op::Less     ? order < 0
                : op_ == Op::LessEqual ? order <= 0
                : op_ == Op::Greater   ? order > 0
                                       : order >= 0;
        }
    } else if (operand_.type() == v.type()) {
        const int order = compare(v, operand_);
        switch (op_) {
            case Op::Less: return order < 0;
            case Op::LessEqual: return order <= 0;
            case Op::Greater: return order > 0;
            case Op::GreaterEqual: return order >= 0;
            default: equal = order == 0;
        }
    } else if (op_ != Op::Equal && op_ != Op::NotEqual) {
        return false;
    }
    return equal == (op_ == Op::Equal);
}

}  // namespace sharpexcel::calc
