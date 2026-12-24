// A small pull reader and a streaming writer for XML.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "util/guard.hpp"

namespace sharpexcel::xml {

/// Walks through the document without copying it. DTD entities are not expanded, which rules out XXE and
/// "billion laughs" attacks.
class Reader {
public:
    enum class Event { Start, End, Text, Eof };

    /// data must stay valid for as long as the reader lives. UTF-16 documents are converted to UTF-8
    /// internally.
    explicit Reader(std::string_view data);

    Event next();

    /// Element name without its prefix: <x:row> → "row"
    std::string_view name() const noexcept { return local_; }
    /// Name with its prefix: "table:table-row"
    std::string_view qualifiedName() const noexcept { return qualified_; }
    int depth() const noexcept { return static_cast<int>(stack_.size()); }

    /// Attribute; looked up by its full name first, then ignoring the prefix.
    std::optional<std::string> attr(std::string_view name) const;
    std::string attr(std::string_view name, std::string_view fallback) const;
    /// Raw value with entities unresolved; an empty view if there is none.
    std::string_view rawAttr(std::string_view name) const noexcept;
    bool hasAttr(std::string_view name) const noexcept;
    double numberAttr(std::string_view name, double fallback) const;
    int intAttr(std::string_view name, int fallback) const;
    /// "1"/"true"/"on" → true
    bool boolAttr(std::string_view name, bool fallback) const;

    /// Text of a Text event with entities resolved.
    std::string text() const;

    /// After a Start event: collects all text up to the end of the element.
    std::string readText();
    /// After a Start event: skips the element with its children.
    void skip();
    /// After a Start event: raw XML of the element (including itself).
    std::string_view readRaw();

    /// After a Start event, advances to the next direct child.
    /// parentDepth = depth() while the parent is open. Returns false once the parent is closed.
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

/// Resolves entities such as &lt; &amp; &#x20;.
std::string unescape(std::string_view s);

class Writer {
public:
    using Sink = std::function<void(std::string_view)>;

    Writer() = default;
    /// Output is passed to the sink as it grows; large sheets are not collected in memory.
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
