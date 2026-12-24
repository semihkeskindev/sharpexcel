// Fonksiyon kütüphanesinin arayüzü: kayıt tablosu ve fonksiyonlara verilen çağrı nesnesi.
#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "calc/value.hpp"
#include "core/input.hpp"
#include "formula/parser.hpp"

namespace sharpexcel::calc {

class Engine;

/// Formülün bulunduğu yer ve değerlendirme kipi.
struct Context {
    Engine& engine;
    const Worksheet& sheet;
    CellAddress cell;
    /// Dizi formülü içinde: aralıklar kesişim yerine öğe öğe işlenir.
    bool arrayMode = false;
};

struct Call;

/// Parametre sınıfları (classes alanı). Son harf kalan argümanlar için yinelenir; '*' varsa
/// ardındaki grup sırayla yinelenir: "R*RV" → R, R, V, R, V, ...
///   V  tek değer; aralık verilirse örtük kesişim, dizi verilirse öğe öğe çağrı
///   R  başvuru ya da dizi olduğu gibi
///   A  dizi kipinde değerlendirilir (SUMPRODUCT, MMULT...)
struct FunctionInfo {
    const char* name;
    int minimum;
    int maximum;  ///< -1: sınırsız
    const char* classes;
    Value (*call)(Call&);
    enum Flag : unsigned {
        None = 0,
        Lazy = 1,          ///< argümanlar istenince değerlendirilir (IF, CHOOSE...)
        AcceptsErrors = 2, ///< V argümanındaki hata çağrıyı kesmez (ISERROR...)
        NoBooleans = 4     ///< DOĞRU/YANLIŞ #DEĞER! verir (eski Çözümleme Araç Takımı işlevleri)
    };
    unsigned flags = None;

    char classOf(std::size_t argument) const noexcept {
        const std::string_view all(classes);
        const std::size_t star = all.find('*');
        if (star != std::string_view::npos) {
            if (argument < star) return all[argument];
            const std::string_view group = all.substr(star + 1);
            return group[(argument - star) % group.size()];
        }
        return all.empty() ? 'V' : all[argument < all.size() ? argument : all.size() - 1];
    }
};

const FunctionInfo* findFunction(std::string_view upperName);
std::vector<const FunctionInfo*> allFunctions();

struct Call {
    Context& context;
    const FunctionInfo& info;
    const formula::Node& node;
    std::vector<Value> args;

    std::size_t size() const noexcept { return args.size(); }
    /// Argüman yazılmış mı? "IF(A1,)" içindeki boş argüman yazılmamış sayılır.
    bool has(std::size_t i) const noexcept { return i < args.size() && !args[i].isMissing(); }
    /// Ayracı konmuş mu? "DÜŞEYARA(x;A:B;2;)" son argümanı boş verir: varsayılan değil, 0 ya da YANLIŞ sayılır.
    bool given(std::size_t i) const noexcept { return i < args.size(); }
    /// Verilmemiş argümanı okumak #DEĞER! verir. Dizin denetlenmediğinde =TOPLAMA(14;1;A1:A5) gibi dördüncü
    /// argümanı eksik bir formül dizinin dışını okuyordu.
    const Value& operator[](std::size_t i) const {
        if (i >= args.size()) fail(ErrorCode::Value);
        return args[i];
    }

    // Tek değer okuma; tür uymuyorsa FormulaError
    double number(std::size_t i) const { return toNumber(scalar(i)); }
    double number(std::size_t i, double fallback) const { return has(i) ? number(i) : fallback; }
    /// Sıfıra doğru kesilmiş tamsayı; int sınırını aşarsa #NUM!
    int integer(std::size_t i) const;
    int integer(std::size_t i, int fallback) const { return has(i) ? integer(i) : fallback; }
    bool boolean(std::size_t i) const { return toBoolean(scalar(i)); }
    bool boolean(std::size_t i, bool fallback) const { return has(i) ? boolean(i) : fallback; }
    /// Tarih argümanı: saati atılmış, 1900 takvimine çevrilmiş gün. Excel'in tarih aralığı dışında #NUM!
    double day(std::size_t i) const;
    double day(const Value& v) const;
    /// Hesaplanan günü kitabın takvimine geri çevirir.
    Value fromDay(double day) const;
    std::string text(std::size_t i) const { return toText(scalar(i)); }
    std::string text(std::size_t i, const char* fallback) const { return has(i) ? text(i) : std::string(fallback); }
    /// R argümanından tek değer (başvuruysa kesişim uygulanır).
    Value scalar(std::size_t i) const;

    /// Lazy fonksiyonlarda argümanı değerlendirir.
    Value evaluate(std::size_t i) const;
    Value evaluateScalar(std::size_t i) const;

    /// Dolu değerleri gezer: f(değer, başvurudan mı). Boş hücreler atlanır.
    void forEach(std::size_t i, const std::function<void(const Value&, bool fromReference)>& f) const;
    /// SUM kuralı: başvuru/dizideki metin ve mantıksallar atlanır, doğrudan yazılanlar çevrilir.
    std::vector<double> numbers(std::size_t from = 0, std::size_t to = static_cast<std::size_t>(-1)) const;
    /// Aralık ya da diziyi matrise açar.
    Array array(std::size_t i) const;
    /// Matrisi sayılara çevirir; sayı olmayan öğede #VALUE!
    std::vector<double> matrix(std::size_t i, std::uint32_t& rows, std::uint32_t& columns) const;
    /// İki dizinin karşılıklı sayısal öğeleri; biri sayı değilse çift atlanır. Boyut farkında #N/A.
    void pairs(std::size_t a, std::size_t b, std::vector<double>& x, std::vector<double>& y) const;
    const Areas& areas(std::size_t i) const;
};

// Konulara göre fonksiyon tabloları
std::vector<FunctionInfo> mathFunctions();
std::vector<FunctionInfo> statisticalFunctions();
std::vector<FunctionInfo> distributionFunctions();
std::vector<FunctionInfo> textFunctions();
std::vector<FunctionInfo> logicalFunctions();
std::vector<FunctionInfo> lookupFunctions();
std::vector<FunctionInfo> dateFunctions();
std::vector<FunctionInfo> financialFunctions();
std::vector<FunctionInfo> engineeringFunctions();
std::vector<FunctionInfo> databaseFunctions();

/// SUMIF, COUNTIF, D* fonksiyonlarının ">=10", "a*", "<>" gibi ölçütleri.
class Criterion {
public:
    explicit Criterion(const Value& criterion);
    bool matches(const Value& v) const;

private:
    enum class Op : std::uint8_t { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };
    Op op_ = Op::Equal;
    Value operand_;
    std::string pattern_;
    std::optional<detail::Wildcard> wildcard_;
    bool blank_ = false;       ///< "=" ya da "<>": yalnızca gerçekten boş hücre
    bool emptyText_ = false;   ///< "": boş hücre ya da boş metin
};

}  // namespace sharpexcel::calc
