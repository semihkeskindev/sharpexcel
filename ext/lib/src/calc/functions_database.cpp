// Database functions (DSUM, DCOUNT...) and the function registry.
#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "calc/engine.hpp"
#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

namespace {

/// Values in the requested column of the database rows that match the criteria table.
/// Criteria on the same row are combined with AND, different rows with OR.
std::vector<Value> select(const Call& c) {
    const Array data = c.array(0);
    const Array criteria = c.array(2);
    if (data.rows < 1 || criteria.rows < 2) fail(ErrorCode::Value);
    Engine& engine = c.context.engine;
    const auto findColumn = [&](const std::string& title) -> std::int64_t {
        for (std::uint32_t k = 0; k < data.columns; ++k) {
            engine.poll();
            if (text::compare(toText(data.at(0, k)), title) == 0) return k;
        }
        return -1;
    };

    std::int64_t field = -1;
    if (c.has(1)) {
        const Value f = c.scalar(1);
        field = f.isString() ? findColumn(f.string()) : static_cast<std::int64_t>(c.integer(1)) - 1;
        if (field < 0 || field >= data.columns) fail(ErrorCode::Value);
    }

    struct Condition {
        std::int64_t column;
        Criterion criterion;
    };
    std::vector<std::vector<Condition>> alternatives;
    for (std::uint32_t r = 1; r < criteria.rows; ++r) {
        std::vector<Condition> all;
        for (std::uint32_t k = 0; k < criteria.columns; ++k) {
            Value v = criteria.at(r, k);
            if (v.isEmpty()) continue;
            // Text without an operator means "starts with".
            if (v.isString() && !v.string().empty() &&
                std::string_view("=<>").find(v.string()[0]) == std::string_view::npos && !text::parseNumber(v.string()))
                v = v.string() + "*";
            const std::int64_t column = findColumn(toText(criteria.at(0, k)));
            if (column >= 0) all.push_back({column, Criterion(v)});
        }
        alternatives.push_back(std::move(all));
    }

    std::vector<Value> out;
    for (std::uint32_t r = 1; r < data.rows; ++r) {
        const bool match =
            std::any_of(alternatives.begin(), alternatives.end(), [&](const std::vector<Condition>& all) {
                return std::all_of(all.begin(), all.end(), [&](const Condition& condition) {
                    engine.poll();
                    return condition.criterion.matches(data.at(r, static_cast<std::uint32_t>(condition.column)));
                });
            });
        if (match) out.push_back(field < 0 ? Value(1) : data.at(r, static_cast<std::uint32_t>(field)));
    }
    return out;
}

std::vector<double> selectNumbers(const Call& c) {
    std::vector<double> out;
    for (const Value& v : select(c)) {
        if (v.isError()) fail(v.error());
        if (v.isNumber()) out.push_back(v.number());
    }
    return out;
}

double variance(const Call& c, bool sample) {
    const std::vector<double> v = selectNumbers(c);
    if (v.size() < (sample ? 2u : 1u)) fail(ErrorCode::Div0);
    return numeric::sumOfSquaredDeviations(v) / static_cast<double>(v.size() - (sample ? 1 : 0));
}

}  // namespace

std::vector<FunctionInfo> databaseFunctions() {
    return {
        {"DSUM", 3, 3, "RVR", [](Call& c) -> Value { return numeric::sum(selectNumbers(c)); }},
        {"DAVERAGE", 3, 3, "RVR", [](Call& c) -> Value { return numeric::mean(selectNumbers(c)); }},
        {"DCOUNT", 3, 3, "RVR", [](Call& c) -> Value { return selectNumbers(c).size(); }},
        {"DCOUNTA", 3, 3, "RVR",
            [](Call& c) -> Value {
                const std::vector<Value> v = select(c);
                return static_cast<double>(
                    std::count_if(v.begin(), v.end(), [](const Value& x) { return !x.isEmpty(); }));
            }},
        {"DGET", 3, 3, "RVR",
            [](Call& c) -> Value {
                const std::vector<Value> v = select(c);
                if (v.empty()) return ErrorCode::Value;
                return v.size() > 1 ? Value(ErrorCode::Num) : v.front();
            }},
        {"DMAX", 3, 3, "RVR",
            [](Call& c) -> Value {
                const std::vector<double> v = selectNumbers(c);
                return v.empty() ? 0 : *std::max_element(v.begin(), v.end());
            }},
        {"DMIN", 3, 3, "RVR",
            [](Call& c) -> Value {
                const std::vector<double> v = selectNumbers(c);
                return v.empty() ? 0 : *std::min_element(v.begin(), v.end());
            }},
        {"DPRODUCT", 3, 3, "RVR",
            [](Call& c) -> Value {
                const std::vector<double> v = selectNumbers(c);
                double p = v.empty() ? 0 : 1;
                for (double x : v) p *= x;
                return p;
            }},
        {"DSTDEV", 3, 3, "RVR", [](Call& c) -> Value { return std::sqrt(variance(c, true)); }},
        {"DSTDEVP", 3, 3, "RVR", [](Call& c) -> Value { return std::sqrt(variance(c, false)); }},
        {"DVAR", 3, 3, "RVR", [](Call& c) -> Value { return variance(c, true); }},
        {"DVARP", 3, 3, "RVR", [](Call& c) -> Value { return variance(c, false); }},
    };
}

// --- Registry ---------------------------------------------------------------------------

namespace {

struct Registry {
    std::vector<FunctionInfo> functions;
    std::unordered_map<std::string_view, const FunctionInfo*> byName;

    Registry() {
        for (auto* table : {mathFunctions, statisticalFunctions, distributionFunctions, textFunctions, logicalFunctions,
                 lookupFunctions, dateFunctions, financialFunctions, engineeringFunctions, databaseFunctions}) {
            const std::vector<FunctionInfo> part = table();
            functions.insert(functions.end(), part.begin(), part.end());
        }
        for (const FunctionInfo& f : functions) byName.emplace(f.name, &f);
    }
};

const Registry& registry() {
    static const Registry instance;
    return instance;
}

}  // namespace

const FunctionInfo* findFunction(std::string_view upperName) {
    const auto& map = registry().byName;
    const auto it = map.find(upperName);
    return it == map.end() ? nullptr : it->second;
}

std::vector<const FunctionInfo*> allFunctions() {
    std::vector<const FunctionInfo*> out;
    for (const FunctionInfo& f : registry().functions) out.push_back(&f);
    return out;
}

}  // namespace sharpexcel::calc
