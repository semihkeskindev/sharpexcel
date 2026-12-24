// Küçük bir çekmeli (pull) XML okuyucu ve akış halinde yazıcı.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "util/guard.hpp"

namespace sharpexcel::xml {

/// Belgeyi kopyalamadan gezer. DTD varlıkları açılmaz; bu yüzden XXE ve
/// "billion laughs" türü saldırılara kapalıdır.
class Reader {
public:
    enum class Event { Start, End, Text, Eof };

    /// data okuyucu yaşadıkça geçerli kalmalıdır. UTF-16 belgeler içeride UTF-8'e çevrilir.
    explicit Reader(std::string_view data);

    Event next();

    /// Ön ek atılmış öğe adı: <x:row> → "row"
    std::string_view name() const noexcept { return local_; }
    /// Ön ekli ad: "table:table-row"
    std::string_view qualifiedName() const noexcept { return qualified_; }
    int depth() const noexcept { return static_cast<int>(stack_.size()); }

    /// Öznitelik; önce tam ad, yoksa ön ek yok sayılarak aranır.
    std::optional<std::string> attr(std::string_view name) const;
    std::string attr(std::string_view name, std::string_view fallback) const;
    /// Varlıkları çözülmemiş ham değer; yoksa boş görünüm.
    std::string_view rawAttr(std::string_view name) const noexcept;
    bool hasAttr(std::string_view name) const noexcept;
    double numberAttr(std::string_view name, double fallback) const;
    int intAttr(std::string_view name, int fallback) const;
    /// "1"/"true"/"on" → true
    bool boolAttr(std::string_view name, bool fallback) const;

    /// Text olayındaki, varlıkları çözülmüş metin.
    std::string text() const;

    /// Start olayından sonra: öğenin sonuna kadar olan tüm metni toplar.
    std::string readText();
    /// Start olayından sonra: öğeyi alt öğeleriyle birlikte atlar.
    void skip();
    /// Start olayından sonra: öğenin ham XML'i (kendisi dahil).
    std::string_view readRaw();

    /// Start olayından sonra, bir sonraki doğrudan alt öğeye ilerler.
    /// parentDepth = üst öğe açıkken depth(). Üst öğe kapanınca false döner.
    bool nextChild(int parentDepth);

private:
    struct Attribute {
        std::string_view name;
        std::string_view value;
    };
    [[noreturn]] void fail(const char* reason) const;
    void readStartTag();
    const Attribute* find(std::string_view name) const noexcept;

    std::string owned_;
    std::string_view data_;
    std::size_t at_ = 0;
    std::size_t tagStart_ = 0;
    std::vector<std::string_view> stack_;
    std::vector<Attribute> attributes_;
    std::string_view qualified_;
    std::string_view local_;
    std::string_view text_;
    bool textIsCdata_ = false;
    bool pendingEnd_ = false;
    detail::Poll poll_;
};

/// &lt; &amp; &#x20; gibi varlıkları çözer.
std::string unescape(std::string_view s);

class Writer {
public:
    using Sink = std::function<void(std::string_view)>;

    Writer() = default;
    /// Çıktı büyüdükçe sink'e aktarılır; büyük sayfalar belleğe toplanmaz.
    explicit Writer(Sink sink) : sink_(std::move(sink)) {}

    Writer& declaration();
    Writer& open(std::string_view name);
    Writer& close();
    Writer& attr(std::string_view name, std::string_view value);
    Writer& attr(std::string_view name, const char* value) { return attr(name, std::string_view(value)); }
    Writer& attr(std::string_view name, const std::string& value) { return attr(name, std::string_view(value)); }
    Writer& attr(std::string_view name, double value);
    Writer& attr(std::string_view name, int value) { return attrInteger(name, value); }
    Writer& attr(std::string_view name, std::uint32_t value) { return attrInteger(name, value); }
    Writer& attr(std::string_view name, std::size_t value) { return attrInteger(name, static_cast<long long>(value)); }
    Writer& attr(std::string_view name, bool value) { return attr(name, value ? "1" : "0"); }
    Writer& text(std::string_view value);
    Writer& raw(std::string_view value);
    Writer& element(std::string_view name, std::string_view value) { return open(name).text(value).close(); }

    void flush();
    std::string take();

private:
    Writer& attrInteger(std::string_view name, long long value);
    void closeStartTag();
    void appendEscaped(std::string_view value, bool attribute);

    Sink sink_;
    std::string out_;
    std::vector<std::string> stack_;
    bool startOpen_ = false;
};

}  // namespace sharpexcel::xml
