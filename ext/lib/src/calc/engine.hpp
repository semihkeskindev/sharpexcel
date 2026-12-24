// Hesaplama motoru: ağacı değerlendirir, bağımlı hücreleri sıraya koyar, sonuçları saklar.
#pragma once

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "calc/function.hpp"
#include "calc/value.hpp"
#include "formula/parser.hpp"
#include "sharpexcel/calculation.hpp"
#include "sharpexcel/error.hpp"
#include "sharpexcel/workbook.hpp"
#include "util/guard.hpp"

namespace sharpexcel::calc {

/// Bir satır ya da sütundaki değerlerin ilk konumları; tekrarlanan tam eşleşmeli aramalar için.
struct NumberHash {
    std::size_t operator()(double v) const noexcept {
        return detail::TextHash()(std::string_view(reinterpret_cast<const char*>(&v), sizeof v));
    }
};

class LookupIndex {
public:
    void add(const Value& v, std::uint32_t position);
    /// Bulunamazsa -1
    std::int64_t find(const Value& v) const;

private:
    std::unordered_map<double, std::uint32_t, NumberHash> numbers_;
    std::unordered_map<std::string, std::uint32_t, detail::TextHash> strings_;
    std::int64_t boolean_[2] = {-1, -1};
};

class Engine {
public:
    explicit Engine(Workbook& workbook);

    // --- Dış arayüz ---
    CellValue calculateCell(const Cell& cell);
    Value calculateText(std::string_view formula, const Worksheet& sheet, CellAddress at, bool arrayMode);
    void clearCache();
    void registerFunction(std::string name, int minimum, int maximum, Calculation::UserFunction function);

    // --- Fonksiyonların kullandığı işlemler ---
    Workbook& workbook() const noexcept { return workbook_; }
    Value evaluate(const formula::Node& node, Context& context);
    /// Hücrenin değeri; formülse sonucu.
    Value cellValue(const Worksheet& sheet, CellAddress address);
    Value valueOf(const Cell& cell);
    /// Başvuruyu örtük kesişimle, diziyi sol üst öğesiyle tek değere indirger.
    Value toScalar(const Value& v, const Context& context);
    /// Başvuruyu matrise açar; sonuç geçiş boyunca saklanır.
    std::shared_ptr<const Array> areaArray(const Area& area);
    Array toArray(const Value& v);
    /// Tam sütun/satır başvurusunu kitabın dolu alanıyla sınırlar.
    CellRange clamp(const CellRange& range);
    /// Tek satırlık ya da tek sütunluk alan için arama dizini.
    const LookupIndex& lookupIndex(const Area& vector);

    /// Alandaki dolu hücreleri gezer: f(değer, hücre)
    template <class F>
    void forEachCell(const Area& area, F&& f) {
        for (const auto& row : area.sheet->rows(area.range.first.row, area.range.last.row)) {
            for (auto it = row.from(area.range.first.column); it != row.end(); ++it) {
                if (it->getColumn() > area.range.last.column) break;
                poll_();
                f(valueOf(*it), *it);
            }
        }
    }

    double now() const noexcept { return now_; }
    std::mt19937_64& random() noexcept { return random_; }
    Value applyBinary(formula::BinaryOp op, const Value& a, const Value& b);
    /// Uzun döngüler buradan geçer; süre sınırı aşıldıysa istisna çıkar.
    void poll(std::size_t work = 1) { poll_(work); }

private:
    using Node = formula::Node;

    struct UserFunction {
        int minimum;
        int maximum;
        Calculation::UserFunction call;
    };
    /// Özyineleme sınırı aşıldı: önce bu hücre hesaplanmalı.
    struct NeedCell {
        const Cell* cell;
    };
    /// Hesaplanamayan hücre. Saklanmasa, ona bağlı her hücre aynı başarısız hesabı baştan yapardı:
    /// ilk hücresi bozuk 50.000 satırlık bir bakiye sütunu yarım saat sürerdi.
    struct Failure {
        std::shared_ptr<const std::string> message;
        /// 0: kesin. Değilse döngü, hesabı süren hücrelerden bu sıradakinde kapanmıştır; o hücre
        /// sonunda hesaplanabilirse (EĞER'in seçilmeyen kolundaki döngü gibi) hata da geçersizdir.
        int pending = 0;
    };
    struct CellFailure : CalculationException {
        explicit CellFailure(Failure f) : CalculationException(*f.message), failure(std::move(f)) {}
        Failure failure;
    };
    struct NameTree {
        std::shared_ptr<const Node> root;
        std::string error;  ///< formülü ayrıştırılamadıysa
    };

    void refresh();
    Value formulaValue(const Cell& cell);
    void resolve(const Cell& cell);
    void compute(const Cell& cell, const Node& root, bool unsupported);
    void settle(std::size_t mark, int order, bool failed, int pending) noexcept;
    struct Dependencies {
        std::vector<const Cell*> cells;
        bool unsupported = false;
        std::unordered_set<const DefinedName*> names;  ///< içine bakılmış adlar
    };
    void collect(const Node& node, const Worksheet& sheet, Dependencies& found, int depth);
    const NameTree& nameTree(const DefinedName& name);

    Value reference(const formula::Reference& ref, const Context& context);
    Value definedName(const Node& node, Context& context);
    Value function(const Node& node, Context& context);
    Value userFunction(const UserFunction& f, const Node& node, Context& context);
    Value binary(const Node& node, Context& context);
    Value combine(formula::BinaryOp op, const Value& a, const Value& b);
    std::size_t stackUsed() const noexcept;
    Value unary(const Node& node, Context& context);
    Value operand(const Node& node, Context& context);
    Areas areasOf(const Node& node, Context& context);

    Workbook& workbook_;
    std::uint64_t revision_ = 0;
    double now_ = 0;
    std::mt19937_64 random_;
    std::uint32_t usedRows_ = 1;
    std::uint32_t usedColumns_ = 1;

    std::unordered_map<const Cell*, Value> results_;
    std::unordered_map<const Cell*, std::shared_ptr<Array>> arrayResults_;
    std::unordered_map<const Cell*, Failure> failures_;
    std::vector<const Cell*> pending_;  ///< hatası kesinleşmemiş hücreler
    std::unordered_map<const Cell*, int> evaluating_;  ///< hesabı süren hücreler, 1'den başlayan sıralarıyla
    const Cell* current_ = nullptr;
    int nesting_ = 0;
    int nameDepth_ = 0;
    int nameUses_ = 0;
    std::uintptr_t stackBase_ = 0;  ///< dıştan gelen çağrının yığın konumu; hesap yokken 0
    detail::Poll poll_;

    std::unordered_map<std::string, std::shared_ptr<const Array>> areaCache_;
    std::size_t cachedItems_ = 0;
    std::unordered_map<std::string, LookupIndex> lookupCache_;
    std::unordered_set<std::string> settledAreas_;  ///< içinde hesaplanmamış formül kalmayan alanlar
    std::unordered_map<std::string, NameTree> nameTrees_;
    std::unordered_map<std::string, UserFunction> userFunctions_;
};

}  // namespace sharpexcel::calc
