// Engineering functions: base conversion, complex numbers, unit conversion, bit operations.
#include <algorithm>
#include <cmath>
#include <complex>

#include "calc/function.hpp"
#include "calc/numeric.hpp"
#include "util/text.hpp"

namespace sharpexcel::calc {

using namespace numeric;
using Complex = std::complex<double>;

namespace {

void require(bool ok) {
    if (!ok) fail(ErrorCode::Num);
}

// --- Base conversion ----------------------------------------------------------------

/// At most 10 digits; the top bit is the sign (two's complement).
double parseBase(const Call& c, std::size_t i, int radix) {
    const std::string s = text::asciiUpper(text::trim(c.text(i)));
    require(s.size() <= 10);
    double v = 0;
    for (char ch : s) {
        const int digit = text::isDigit(ch) ? ch - '0' : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : 99;
        require(digit < radix);
        v = v * radix + digit;
    }
    const double full = std::pow(radix, 10);
    return v >= full / 2 ? v - full : v;
}

Value formatBase(const Call& c, double v, int radix, std::size_t placesAt) {
    v = std::trunc(v);
    const double full = std::pow(radix, 10);
    require(v >= -full / 2 && v < full / 2);
    const bool negative = v < 0;
    if (negative) v += full;
    std::string out;
    do {
        out.insert(out.begin(), "0123456789ABCDEF"[static_cast<int>(std::fmod(v, radix))]);
        v = std::floor(v / radix);
    } while (v > 0);
    if (c.has(placesAt)) {
        const int places = c.integer(placesAt);
        if (!negative) {  // a negative number always has 10 digits
            require(places >= static_cast<int>(out.size()));
            out.insert(0, static_cast<std::size_t>(places) - out.size(), '0');
        }
    }
    return out;
}

template <int From, int To>
Value convertBase(Call& c) {
    // Excel checks the number of digits before the number itself.
    if (To != 10 && c.has(1)) require(c.integer(1) >= 1 && c.integer(1) <= 10);
    const double v = From == 10 ? c.number(0) : parseBase(c, 0, From);
    if constexpr (To == 10) return v;
    else return formatBase(c, v, To, 1);
}

// --- Complex numbers -------------------------------------------------------------------

struct ParsedComplex {
    Complex value;
    char suffix = 0;  ///< 'i', 'j' or 0 if not specified
};

ParsedComplex parseComplex(const Value& v) {
    if (v.isNumber() || v.isEmpty() || v.isMissing()) return {Complex(toNumber(v), 0), 0};
    if (v.isBoolean()) fail(ErrorCode::Value);
    const std::string kept = toText(v);
    std::string_view s = text::trim(kept);
    require(!s.empty());
    ParsedComplex out;
    if (s.back() != 'i' && s.back() != 'j') {
        const auto n = text::parseNumber(s);
        require(n.has_value());
        out.value = *n;
        return out;
    }
    out.suffix = s.back();
    s.remove_suffix(1);
    // Sign of the imaginary part: the last + or - that is not the sign of an exponent (1e-5)
    std::size_t split = std::string_view::npos;
    for (std::size_t i = s.size(); i-- > 0;) {
        if ((s[i] == '+' || s[i] == '-') && (i == 0 || (s[i - 1] != 'e' && s[i - 1] != 'E'))) {
            split = i;
            break;
        }
    }
    const std::string_view imaginary = split == std::string_view::npos ? s : s.substr(split);
    double im = 0;
    if (imaginary.empty() || imaginary == "+") im = 1;
    else if (imaginary == "-") im = -1;
    else {
        const auto n = text::parseNumber(imaginary);
        require(n.has_value());
        im = *n;
    }
    double re = 0;
    if (split != std::string_view::npos && split > 0) {
        const auto n = text::parseNumber(s.substr(0, split));
        require(n.has_value());
        re = *n;
    }
    out.value = Complex(re, im);
    return out;
}

std::string formatComplex(Complex v, char suffix) {
    require(std::isfinite(v.real()) && std::isfinite(v.imag()));
    if (suffix == 0) suffix = 'i';
    const std::string re = text::numberToText(v.real());
    std::string im = text::numberToText(v.imag());
    if (im == "0") return re;
    if (im == "1") im = "";
    if (im == "-1") im = "-";
    if (re == "0") return im + suffix;
    return re + (im.empty() || im[0] != '-' ? "+" : "") + im + suffix;
}

Complex complexArgument(const Call& c, std::size_t i) { return parseComplex(c.scalar(i)).value; }

template <class F>
Value mapComplex(Call& c, F f) {
    const ParsedComplex p = parseComplex(c.scalar(0));
    return formatComplex(f(p.value), p.suffix);
}

template <class F>
Value foldComplex(Call& c, F f) {
    Complex total;
    char suffix = 0;
    bool first = true;
    for (std::size_t i = 0; i < c.size(); ++i) {
        c.forEach(i, [&](const Value& v, bool) {
            if (v.isError()) fail(v.error());
            const ParsedComplex p = parseComplex(v);
            if (p.suffix != 0) {
                if (suffix != 0 && suffix != p.suffix) fail(ErrorCode::Value);
                suffix = p.suffix;
            }
            total = first ? p.value : f(total, p.value);
            first = false;
        });
    }
    return formatComplex(total, suffix);
}

Complex divideComplex(Complex a, Complex b) {
    require(b != Complex(0, 0));
    return a / b;
}

// --- Unit conversion ---------------------------------------------------------------------

enum class Quantity {
    Mass,
    Distance,
    Time,
    Pressure,
    Force,
    Energy,
    Power,
    Magnetism,
    Temperature,
    Volume,
    Area,
    Information,
    Speed
};

struct Unit {
    const char* name;
    Quantity quantity;
    double factor;  ///< factor to the SI base unit
    bool prefixes;  ///< accepts metric prefixes such as k, M, m
};

constexpr double kInch = 0.0254, kFoot = 0.3048, kYard = 0.9144, kMile = 1609.344, kPound = 453.59237;
constexpr double kGallon = 3.785411784e-3, kUkGallon = 4.54609e-3, kGravity = 9.80665;

constexpr Unit kUnits[] = {
    // Mass (g)
    {"g", Quantity::Mass, 1, true},
    {"sg", Quantity::Mass, 14593.902937206, false},
    {"lbm", Quantity::Mass, kPound, false},
    {"u", Quantity::Mass, 1.66053906660e-24, true},
    {"ozm", Quantity::Mass, kPound / 16, false},
    {"grain", Quantity::Mass, kPound / 7000, false},
    {"cwt", Quantity::Mass, kPound * 100, false},
    {"uk_cwt", Quantity::Mass, kPound * 112, false},
    {"stone", Quantity::Mass, kPound * 14, false},
    {"ton", Quantity::Mass, kPound * 2000, false},
    {"uk_ton", Quantity::Mass, kPound * 2240, false},
    // Length (m)
    {"m", Quantity::Distance, 1, true},
    {"mi", Quantity::Distance, kMile, false},
    {"Nmi", Quantity::Distance, 1852, false},
    {"in", Quantity::Distance, kInch, false},
    {"ft", Quantity::Distance, kFoot, false},
    {"yd", Quantity::Distance, kYard, false},
    {"ang", Quantity::Distance, 1e-10, true},
    {"ell", Quantity::Distance, 1.143, false},
    {"ly", Quantity::Distance, 9460730472580800.0, true},
    {"parsec", Quantity::Distance, 3.08567758128155e16, true},
    {"Picapt", Quantity::Distance, kInch / 72, false},
    {"Pica", Quantity::Distance, kInch / 72, false},
    {"pica", Quantity::Distance, kInch / 6, false},
    {"survey_mi", Quantity::Distance, 1609.3472186944, false},
    // Time (s)
    {"yr", Quantity::Time, 31557600, false},
    {"day", Quantity::Time, 86400, false},
    {"d", Quantity::Time, 86400, false},
    {"hr", Quantity::Time, 3600, false},
    {"mn", Quantity::Time, 60, false},
    {"min", Quantity::Time, 60, false},
    {"sec", Quantity::Time, 1, true},
    {"s", Quantity::Time, 1, true},
    // Pressure (Pa)
    {"Pa", Quantity::Pressure, 1, true},
    {"p", Quantity::Pressure, 1, true},
    {"atm", Quantity::Pressure, 101325, true},
    {"at", Quantity::Pressure, 101325, true},
    {"mmHg", Quantity::Pressure, 133.322, true},
    {"psi", Quantity::Pressure, 6894.75729316836, false},
    {"Torr", Quantity::Pressure, 101325.0 / 760, false},
    // Force (N)
    {"N", Quantity::Force, 1, true},
    {"dyn", Quantity::Force, 1e-5, true},
    {"dy", Quantity::Force, 1e-5, true},
    {"lbf", Quantity::Force, 4.4482216152605, false},
    {"pond", Quantity::Force, kGravity / 1000, true},
    // Energy (J)
    {"J", Quantity::Energy, 1, true},
    {"e", Quantity::Energy, 1e-7, true},
    {"c", Quantity::Energy, 4.184, true},
    {"cal", Quantity::Energy, 4.1868, true},
    {"eV", Quantity::Energy, 1.602176634e-19, true},
    {"ev", Quantity::Energy, 1.602176634e-19, true},
    {"HPh", Quantity::Energy, 2684519.53769617, false},
    {"hh", Quantity::Energy, 2684519.53769617, false},
    {"Wh", Quantity::Energy, 3600, true},
    {"wh", Quantity::Energy, 3600, true},
    {"flb", Quantity::Energy, 1.3558179483314, false},
    {"BTU", Quantity::Energy, 1055.05585262, false},
    {"btu", Quantity::Energy, 1055.05585262, false},
    // Power (W)
    {"W", Quantity::Power, 1, true},
    {"w", Quantity::Power, 1, true},
    {"HP", Quantity::Power, 745.69987158227, false},
    {"h", Quantity::Power, 745.69987158227, false},
    {"PS", Quantity::Power, 735.49875, false},
    {"T", Quantity::Magnetism, 1, true},
    {"ga", Quantity::Magnetism, 1e-4, true},
    // Volume (m³)
    {"l", Quantity::Volume, 1e-3, true},
    {"L", Quantity::Volume, 1e-3, true},
    {"lt", Quantity::Volume, 1e-3, true},
    {"tsp", Quantity::Volume, kGallon / 768, false},
    {"tspm", Quantity::Volume, 5e-6, false},
    {"tbs", Quantity::Volume, kGallon / 256, false},
    {"oz", Quantity::Volume, kGallon / 128, false},
    {"cup", Quantity::Volume, kGallon / 16, false},
    {"pt", Quantity::Volume, kGallon / 8, false},
    {"us_pt", Quantity::Volume, kGallon / 8, false},
    {"uk_pt", Quantity::Volume, kUkGallon / 8, false},
    {"qt", Quantity::Volume, kGallon / 4, false},
    {"uk_qt", Quantity::Volume, kUkGallon / 4, false},
    {"gal", Quantity::Volume, kGallon, false},
    {"uk_gal", Quantity::Volume, kUkGallon, false},
    {"m3", Quantity::Volume, 1, false},
    {"in3", Quantity::Volume, kInch * kInch * kInch, false},
    {"ft3", Quantity::Volume, kFoot * kFoot * kFoot, false},
    {"yd3", Quantity::Volume, kYard * kYard * kYard, false},
    {"barrel", Quantity::Volume, kGallon * 42, false},
    {"bushel", Quantity::Volume, 0.03523907016688, false},
    // Area (m²)
    {"m2", Quantity::Area, 1, false},
    {"ha", Quantity::Area, 10000, false},
    {"ar", Quantity::Area, 100, true},
    {"us_acre", Quantity::Area, 4046.87260987425, false},
    {"uk_acre", Quantity::Area, 4046.8564224, false},
    {"in2", Quantity::Area, kInch * kInch, false},
    {"ft2", Quantity::Area, kFoot * kFoot, false},
    {"yd2", Quantity::Area, kYard * kYard, false},
    {"mi2", Quantity::Area, kMile * kMile, false},
    {"Morgen", Quantity::Area, 2500, false},
    {"ang2", Quantity::Area, 1e-20, false},
    // Information (bit) and speed (m/s)
    {"bit", Quantity::Information, 1, true},
    {"byte", Quantity::Information, 8, true},
    {"m/s", Quantity::Speed, 1, true},
    {"m/sec", Quantity::Speed, 1, true},
    {"m/h", Quantity::Speed, 1.0 / 3600, true},
    {"m/hr", Quantity::Speed, 1.0 / 3600, true},
    {"mph", Quantity::Speed, kMile / 3600, false},
    {"kn", Quantity::Speed, 1852.0 / 3600, false},
    {"admkn", Quantity::Speed, 1853.184 / 3600, false},
    // Temperature is handled separately
    {"C", Quantity::Temperature, 1, false},
    {"cel", Quantity::Temperature, 1, false},
    {"F", Quantity::Temperature, 1, false},
    {"fah", Quantity::Temperature, 1, false},
    {"K", Quantity::Temperature, 1, true},
    {"kel", Quantity::Temperature, 1, true},
    {"Rank", Quantity::Temperature, 1, false},
    {"Reau", Quantity::Temperature, 1, false},
};

struct FoundUnit {
    const Unit* unit;
    double factor;
};

FoundUnit findUnit(std::string_view name) {
    for (const Unit& u : kUnits) {
        if (name == u.name) return {&u, u.factor};
    }
    struct Prefix {
        std::string_view text;
        double factor;
        bool binary;
    };
    static constexpr Prefix kPrefixes[] = {{"da", 1e1, false}, {"ki", 1024.0, true}, {"Mi", 1048576.0, true},
        {"Gi", 1073741824.0, true}, {"Ti", 1099511627776.0, true}, {"Pi", 1125899906842624.0, true}, {"Y", 1e24, false},
        {"Z", 1e21, false}, {"E", 1e18, false}, {"P", 1e15, false}, {"T", 1e12, false}, {"G", 1e9, false},
        {"M", 1e6, false}, {"k", 1e3, false}, {"h", 1e2, false}, {"e", 1e1, false}, {"d", 1e-1, false},
        {"c", 1e-2, false}, {"m", 1e-3, false}, {"u", 1e-6, false}, {"n", 1e-9, false}, {"p", 1e-12, false},
        {"f", 1e-15, false}, {"a", 1e-18, false}, {"z", 1e-21, false}, {"y", 1e-24, false}};
    for (const Prefix& p : kPrefixes) {
        if (!text::startsWith(name, p.text)) continue;
        const std::string_view rest = name.substr(p.text.size());
        for (const Unit& u : kUnits) {
            if (rest == u.name && u.prefixes && (!p.binary || u.quantity == Quantity::Information))
                return {&u, u.factor * p.factor};
        }
    }
    fail(ErrorCode::NA);
}

double toKelvin(double v, std::string_view unit) {
    if (unit == "C" || unit == "cel") return v + 273.15;
    if (unit == "F" || unit == "fah") return (v + 459.67) * 5 / 9;
    if (unit == "Rank") return v * 5 / 9;
    if (unit == "Reau") return v * 1.25 + 273.15;
    return v;
}
double fromKelvin(double v, std::string_view unit) {
    if (unit == "C" || unit == "cel") return v - 273.15;
    if (unit == "F" || unit == "fah") return v * 9 / 5 - 459.67;
    if (unit == "Rank") return v * 9 / 5;
    if (unit == "Reau") return (v - 273.15) * 0.8;
    return v;
}

Value convert(Call& c) {
    const double v = c.number(0);
    const FoundUnit from = findUnit(c.text(1)), to = findUnit(c.text(2));
    if (from.unit->quantity != to.unit->quantity) return ErrorCode::NA;
    if (from.unit->quantity == Quantity::Temperature) {
        const double kelvin = toKelvin(v * from.factor, from.unit->name);
        return tidy(fromKelvin(kelvin, to.unit->name) / to.factor);
    }
    return tidy(v * from.factor / to.factor);
}

// --- Bit operations -------------------------------------------------------------------------

unsigned long long bits(const Call& c, std::size_t i) {
    const double v = c.number(i);
    require(v >= 0 && v < 281474976710656.0 && v == std::floor(v));
    return static_cast<unsigned long long>(v);
}

Value shiftLeft(const Call& c, int amount) {
    const auto v = static_cast<double>(bits(c, 0));
    require(std::abs(amount) <= 53);
    const double r = std::floor(v * std::pow(2.0, amount));
    require(r < 281474976710656.0);
    return r;
}

int order(const Call& c) {
    const int n = c.integer(1);
    require(n >= 0 && n <= 1000);
    return n;
}

constexpr unsigned kNoBooleans = FunctionInfo::NoBooleans;

constexpr auto kErf = [](Call& c) -> Value {
    return c.has(1) ? std::erf(c.number(1)) - std::erf(c.number(0)) : std::erf(c.number(0));
};
constexpr auto kErfc = [](Call& c) -> Value { return std::erfc(c.number(0)); };

}  // namespace

std::vector<FunctionInfo> engineeringFunctions() {
    return {
        {"BIN2DEC", 1, 1, "V", convertBase<2, 10>, kNoBooleans},
        {"BIN2OCT", 1, 2, "V", convertBase<2, 8>, kNoBooleans},
        {"BIN2HEX", 1, 2, "V", convertBase<2, 16>, kNoBooleans},
        {"OCT2BIN", 1, 2, "V", convertBase<8, 2>, kNoBooleans},
        {"OCT2DEC", 1, 1, "V", convertBase<8, 10>, kNoBooleans},
        {"OCT2HEX", 1, 2, "V", convertBase<8, 16>, kNoBooleans},
        {"DEC2BIN", 1, 2, "V", convertBase<10, 2>, kNoBooleans},
        {"DEC2OCT", 1, 2, "V", convertBase<10, 8>, kNoBooleans},
        {"DEC2HEX", 1, 2, "V", convertBase<10, 16>, kNoBooleans},
        {"HEX2BIN", 1, 2, "V", convertBase<16, 2>, kNoBooleans},
        {"HEX2OCT", 1, 2, "V", convertBase<16, 8>, kNoBooleans},
        {"HEX2DEC", 1, 1, "V", convertBase<16, 10>, kNoBooleans},

        {"BITAND", 2, 2, "V", [](Call& c) -> Value { return static_cast<double>(bits(c, 0) & bits(c, 1)); }},
        {"BITOR", 2, 2, "V", [](Call& c) -> Value { return static_cast<double>(bits(c, 0) | bits(c, 1)); }},
        {"BITXOR", 2, 2, "V", [](Call& c) -> Value { return static_cast<double>(bits(c, 0) ^ bits(c, 1)); }},
        {"BITLSHIFT", 2, 2, "V", [](Call& c) -> Value { return shiftLeft(c, c.integer(1)); }},
        {"BITRSHIFT", 2, 2, "V", [](Call& c) -> Value { return shiftLeft(c, -c.integer(1)); }},

        {"BESSELI", 2, 2, "V", [](Call& c) -> Value { return besselI(order(c), c.number(0)); }, kNoBooleans},
        {"BESSELJ", 2, 2, "V", [](Call& c) -> Value { return besselJ(order(c), c.number(0)); }, kNoBooleans},
        {"BESSELK", 2, 2, "V", [](Call& c) -> Value { return besselK(order(c), c.number(0)); }, kNoBooleans},
        {"BESSELY", 2, 2, "V", [](Call& c) -> Value { return besselY(order(c), c.number(0)); }, kNoBooleans},
        {"ERF", 1, 2, "V", kErf, kNoBooleans},
        {"ERF.PRECISE", 1, 1, "V", kErf},
        {"ERFC", 1, 1, "V", kErfc, kNoBooleans},
        {"ERFC.PRECISE", 1, 1, "V", kErfc},
        {"DELTA", 1, 2, "V", [](Call& c) -> Value { return c.number(0) == c.number(1, 0) ? 1 : 0; }, kNoBooleans},
        {"GESTEP", 1, 2, "V", [](Call& c) -> Value { return c.number(0) >= c.number(1, 0) ? 1 : 0; }, kNoBooleans},
        {"CONVERT", 3, 3, "V", convert, kNoBooleans},

        {"COMPLEX", 2, 3, "V",
            [](Call& c) -> Value {
                const std::string suffix = c.text(2, "i");
                if (suffix != "i" && suffix != "j") return ErrorCode::Value;
                return formatComplex(Complex(c.number(0), c.number(1)), suffix[0]);
            },
            kNoBooleans},
        {"IMABS", 1, 1, "V", [](Call& c) -> Value { return std::abs(complexArgument(c, 0)); }},
        {"IMAGINARY", 1, 1, "V", [](Call& c) -> Value { return complexArgument(c, 0).imag(); }},
        {"IMREAL", 1, 1, "V", [](Call& c) -> Value { return complexArgument(c, 0).real(); }},
        {"IMARGUMENT", 1, 1, "V",
            [](Call& c) -> Value {
                const Complex z = complexArgument(c, 0);
                return z == Complex(0, 0) ? Value(ErrorCode::Div0) : Value(std::arg(z));
            }},
        {"IMCONJUGATE", 1, 1, "V",
            [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::conj(z); }); }},
        {"IMCOS", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::cos(z); }); }},
        {"IMCOSH", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::cosh(z); }); }},
        {"IMCOT", 1, 1, "V",
            [](Call& c) -> Value {
                return mapComplex(c, [](Complex z) { return divideComplex(std::cos(z), std::sin(z)); });
            }},
        {"IMCSC", 1, 1, "V",
            [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return divideComplex(1.0, std::sin(z)); }); }},
        {"IMCSCH", 1, 1, "V",
            [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return divideComplex(1.0, std::sinh(z)); }); }},
        {"IMEXP", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::exp(z); }); }},
        {"IMLN", 1, 1, "V",
            [](Call& c) -> Value {
                return mapComplex(c, [](Complex z) {
                    require(z != Complex(0, 0));
                    return std::log(z);
                });
            }},
        {"IMLOG10", 1, 1, "V",
            [](Call& c) -> Value {
                return mapComplex(c, [](Complex z) {
                    require(z != Complex(0, 0));
                    return std::log(z) / std::log(10.0);
                });
            }},
        {"IMLOG2", 1, 1, "V",
            [](Call& c) -> Value {
                return mapComplex(c, [](Complex z) {
                    require(z != Complex(0, 0));
                    return std::log(z) / std::log(2.0);
                });
            }},
        {"IMPOWER", 2, 2, "V",
            [](Call& c) -> Value {
                const double n = c.number(1);
                return mapComplex(c, [&](Complex z) {
                    if (z == Complex(0, 0)) {
                        require(n > 0);
                        return z;
                    }
                    return std::polar(std::pow(std::abs(z), n), std::arg(z) * n);
                });
            }},
        {"IMSEC", 1, 1, "V",
            [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return divideComplex(1.0, std::cos(z)); }); }},
        {"IMSECH", 1, 1, "V",
            [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return divideComplex(1.0, std::cosh(z)); }); }},
        {"IMSIN", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::sin(z); }); }},
        {"IMSINH", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::sinh(z); }); }},
        {"IMSQRT", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::sqrt(z); }); }},
        {"IMTAN", 1, 1, "V", [](Call& c) -> Value { return mapComplex(c, [](Complex z) { return std::tan(z); }); }},
        {"IMSUM", 1, -1, "R",
            [](Call& c) -> Value { return foldComplex(c, [](Complex a, Complex b) { return a + b; }); }},
        {"IMPRODUCT", 1, -1, "R",
            [](Call& c) -> Value { return foldComplex(c, [](Complex a, Complex b) { return a * b; }); }},
        {"IMSUB", 2, 2, "R",
            [](Call& c) -> Value { return foldComplex(c, [](Complex a, Complex b) { return a - b; }); }},
        {"IMDIV", 2, 2, "R", [](Call& c) -> Value { return foldComplex(c, divideComplex); }},
    };
}

}  // namespace sharpexcel::calc
