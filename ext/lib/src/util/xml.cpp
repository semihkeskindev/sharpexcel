#include "util/xml.hpp"

#include <algorithm>

#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::xml {

namespace {

inline bool isSpace(char c) noexcept { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; }

inline std::string_view localPart(std::string_view name) noexcept {
    const std::size_t colon = name.rfind(':');
    return colon == std::string_view::npos ? name : name.substr(colon + 1);
}

constexpr int kMaxDepth = 256;

/// XML 1.0 §2.11: raw CRLF and CR are read as LF ("&#13;" is not affected).
std::string normalizeNewlines(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\r') out += s[i];
        else if (i + 1 >= s.size() || s[i + 1] != '\n') out += '\n';
    }
    return out;
}

}  // namespace

std::string unescape(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size()) {
        const std::size_t amp = s.find('&', i);
        if (amp == std::string_view::npos) {
            out += s.substr(i);
            break;
        }
        out += s.substr(i, amp - i);
        // Look only nearby: thousands of '&' without a semicolon must not cause repeated scans to the end.
        const std::size_t length = s.substr(amp, 13).find(';');
        if (length == std::string_view::npos) {
            out += '&';
            i = amp + 1;
            continue;
        }
        const std::size_t semi = amp + length;
        const std::string_view name = s.substr(amp + 1, semi - amp - 1);
        i = semi + 1;
        if (name == "lt") out += '<';
        else if (name == "gt") out += '>';
        else if (name == "amp") out += '&';
        else if (name == "quot") out += '"';
        else if (name == "apos") out += '\'';
        else if (!name.empty() && name[0] == '#') {
            const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
            char32_t cp = 0;
            for (char c : name.substr(hex ? 2 : 1)) {
                int digit = -1;
                if (c >= '0' && c <= '9') digit = c - '0';
                else if (hex && c >= 'a' && c <= 'f') digit = c - 'a' + 10;
                else if (hex && c >= 'A' && c <= 'F') digit = c - 'A' + 10;
                if (digit < 0) break;
                cp = std::min<char32_t>(cp * (hex ? 16 : 10) + static_cast<char32_t>(digit), 0x110000);
            }
            text::appendUtf8(out, cp);
        } else {
            out += '&';
            out += name;
            out += ';';
        }
    }
    return out;
}

Reader::Reader(std::string_view data) : data_(data) {
    if (text::startsWith(data_, "\xFF\xFE")) {
        owned_ = text::decode(data_.substr(2), 1200);
        data_ = owned_;
    } else if (text::startsWith(data_, "\xFE\xFF")) {
        owned_ = text::decode(data_.substr(2), 1201);
        data_ = owned_;
    } else if (text::startsWith(data_, "\xEF\xBB\xBF")) {
        data_.remove_prefix(3);
    }
}

void Reader::fail(const char* reason) const {
    throw ReaderException("Malformed XML at byte " + std::to_string(at_) + ": " + reason);
}

Reader::Event Reader::next() {
    poll_();
    if (pendingEnd_) {
        pendingEnd_ = false;
        qualified_ = stack_.back();
        local_ = localPart(qualified_);
        stack_.pop_back();
        return Event::End;
    }
    while (true) {
        if (at_ >= data_.size()) {
            if (!stack_.empty()) fail("unexpected end of document");
            return Event::Eof;
        }
        if (data_[at_] != '<') {
            const std::size_t end = std::min(data_.find('<', at_), data_.size());
            text_ = data_.substr(at_, end - at_);
            textIsCdata_ = false;
            at_ = end;
            if (stack_.empty()) continue;  // white space outside the root
            return Event::Text;
        }
        const std::string_view rest = data_.substr(at_);
        if (text::startsWith(rest, "<!--")) {
            const std::size_t end = data_.find("-->", at_ + 4);
            if (end == std::string_view::npos) fail("unterminated comment");
            at_ = end + 3;
        } else if (text::startsWith(rest, "<![CDATA[")) {
            const std::size_t end = data_.find("]]>", at_ + 9);
            if (end == std::string_view::npos) fail("unterminated CDATA section");
            text_ = data_.substr(at_ + 9, end - at_ - 9);
            textIsCdata_ = true;
            at_ = end + 3;
            return Event::Text;
        } else if (text::startsWith(rest, "<?")) {
            const std::size_t end = data_.find("?>", at_ + 2);
            if (end == std::string_view::npos) fail("unterminated processing instruction");
            at_ = end + 2;
        } else if (text::startsWith(rest, "<!")) {
            // DOCTYPE: skipped together with its internal subset; its entities are not defined.
            int brackets = 0;
            while (at_ < data_.size()) {
                const char c = data_[at_++];
                if (c == '[') ++brackets;
                else if (c == ']') --brackets;
                else if (c == '>' && brackets <= 0) break;
            }
        } else if (text::startsWith(rest, "</")) {
            const std::size_t end = data_.find('>', at_);
            if (end == std::string_view::npos) fail("unterminated end tag");
            std::string_view name = data_.substr(at_ + 2, end - at_ - 2);
            while (!name.empty() && isSpace(name.back())) name.remove_suffix(1);
            if (stack_.empty() || stack_.back() != name) fail("mismatched end tag");
            at_ = end + 1;
            qualified_ = name;
            local_ = localPart(name);
            stack_.pop_back();
            return Event::End;
        } else {
            readStartTag();
            return Event::Start;
        }
    }
}

void Reader::readStartTag() {
    tagStart_ = at_;
    ++at_;
    const std::size_t nameStart = at_;
    const auto more = [&] { return at_ < data_.size(); };
    while (more() && !isSpace(data_[at_]) && data_[at_] != '>' && data_[at_] != '/') ++at_;
    qualified_ = data_.substr(nameStart, at_ - nameStart);
    if (qualified_.empty()) fail("empty tag name");
    local_ = localPart(qualified_);
    attributes_.clear();
    while (true) {
        while (more() && isSpace(data_[at_])) ++at_;
        if (!more()) fail("unterminated start tag");
        if (data_[at_] == '>') {
            ++at_;
            break;
        }
        if (data_[at_] == '/') {
            if (at_ + 1 >= data_.size() || data_[at_ + 1] != '>') fail("unexpected '/'");
            at_ += 2;
            pendingEnd_ = true;
            break;
        }
        const std::size_t attrStart = at_;
        while (more() && data_[at_] != '=' && !isSpace(data_[at_]) && data_[at_] != '>') ++at_;
        const std::string_view name = data_.substr(attrStart, at_ - attrStart);
        while (more() && isSpace(data_[at_])) ++at_;
        if (!more() || data_[at_] != '=') fail("attribute without value");
        ++at_;
        while (more() && isSpace(data_[at_])) ++at_;
        if (!more() || (data_[at_] != '"' && data_[at_] != '\'')) fail("unquoted attribute value");
        const char quote = data_[at_++];
        const std::size_t end = data_.find(quote, at_);
        if (end == std::string_view::npos) fail("unterminated attribute value");
        attributes_.push_back({name, data_.substr(at_, end - at_)});
        at_ = end + 1;
    }
    if (stack_.size() >= kMaxDepth) fail("document nested too deeply");
    stack_.push_back(qualified_);
}

const Reader::Attribute* Reader::find(std::string_view name) const noexcept {
    for (const Attribute& a : attributes_) {
        if (a.name == name) return &a;
    }
    for (const Attribute& a : attributes_) {
        if (localPart(a.name) == name && !text::startsWith(a.name, "xmlns")) return &a;
    }
    return nullptr;
}

std::optional<std::string> Reader::attr(std::string_view name) const {
    const Attribute* a = find(name);
    if (!a) return std::nullopt;
    if (a->value.find_first_of("&\r\n\t") == std::string_view::npos) return std::string(a->value);
    // §3.3.3: a raw line break or tab in an attribute turns into a space.
    std::string value = normalizeNewlines(a->value);
    std::replace_if(value.begin(), value.end(), [](char c) { return c == '\n' || c == '\t'; }, ' ');
    return unescape(value);
}

std::string Reader::attr(std::string_view name, std::string_view fallback) const {
    auto value = attr(name);
    return value ? std::move(*value) : std::string(fallback);
}

std::string_view Reader::rawAttr(std::string_view name) const noexcept {
    const Attribute* a = find(name);
    return a ? a->value : std::string_view();
}

bool Reader::hasAttr(std::string_view name) const noexcept { return find(name) != nullptr; }

double Reader::numberAttr(std::string_view name, double fallback) const {
    return text::parseNumber(rawAttr(name)).value_or(fallback);
}

int Reader::intAttr(std::string_view name, int fallback) const {
    const double value = numberAttr(name, fallback);
    if (value < -2147483648.0 || value > 2147483647.0) return fallback;
    return static_cast<int>(value);
}

bool Reader::boolAttr(std::string_view name, bool fallback) const {
    const std::string_view value = rawAttr(name);
    if (value.empty()) return fallback;
    return value == "1" || value == "true" || value == "on" || value == "t";
}

std::string Reader::text() const {
    if (text_.find('\r') == std::string_view::npos) return textIsCdata_ ? std::string(text_) : unescape(text_);
    const std::string clean = normalizeNewlines(text_);
    return textIsCdata_ ? clean : unescape(clean);
}

std::string Reader::readText() {
    std::string out;
    const int target = depth() - 1;
    while (true) {
        const Event event = next();
        if (event == Event::Eof) return out;
        if (event == Event::Text) out += text();
        if (event == Event::End && depth() <= target) return out;
    }
}

void Reader::skip() {
    const int target = depth() - 1;
    while (true) {
        const Event event = next();
        if (event == Event::Eof || (event == Event::End && depth() <= target)) return;
    }
}

std::string_view Reader::readRaw() {
    const std::size_t start = tagStart_;
    skip();
    return data_.substr(start, at_ - start);
}

bool Reader::nextChild(int parentDepth) {
    while (true) {
        const Event event = next();
        if (event == Event::Start) {
            if (depth() == parentDepth + 1) return true;
        } else if (event == Event::Eof || (event == Event::End && depth() < parentDepth)) {
            return false;
        }
    }
}

// --- Writer ------------------------------------------------------------------------

Writer& Writer::declaration() {
    out_ += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    return *this;
}

void Writer::closeStartTag() {
    if (startOpen_) {
        out_ += '>';
        startOpen_ = false;
    }
}

Writer& Writer::open(std::string_view name) {
    closeStartTag();
    if (sink_ && out_.size() > (1u << 16)) flush();
    out_ += '<';
    out_ += name;
    stack_.emplace_back(name);
    startOpen_ = true;
    return *this;
}

Writer& Writer::close() {
    if (startOpen_) {
        out_ += "/>";
        startOpen_ = false;
    } else {
        out_ += "</";
        out_ += stack_.back();
        out_ += '>';
    }
    stack_.pop_back();
    return *this;
}

void Writer::appendEscaped(std::string_view value, bool attribute) {
    std::size_t i = 0;
    while (i < value.size()) {
        const auto c = static_cast<unsigned char>(value[i]);
        if (c < 0x80) {
            ++i;
            switch (c) {
                case '&': out_ += "&amp;"; break;
                case '<': out_ += "&lt;"; break;
                case '>': out_ += "&gt;"; break;
                case '"': out_ += attribute ? "&quot;" : "\""; break;
                case '\n': out_ += attribute ? "&#10;" : "\n"; break;
                case '\t': out_ += attribute ? "&#9;" : "\t"; break;
                case '\r': out_ += "&#13;"; break;
                default:
                    if (c >= 0x20) out_ += static_cast<char>(c);  // other control characters are forbidden in XML
            }
        } else {
            const char32_t cp = text::decodeUtf8(value, i);
            if (cp != 0xFFFE && cp != 0xFFFF) text::appendUtf8(out_, cp);
        }
    }
}

Writer& Writer::attr(std::string_view name, std::string_view value) {
    out_ += ' ';
    out_ += name;
    out_ += "=\"";
    appendEscaped(value, true);
    out_ += '"';
    return *this;
}

Writer& Writer::attr(std::string_view name, double value) {
    return attr(name, std::string_view(text::numberToString(value)));
}

Writer& Writer::attrInteger(std::string_view name, long long value) {
    out_ += ' ';
    out_ += name;
    out_ += "=\"";
    out_ += std::to_string(value);
    out_ += '"';
    return *this;
}

Writer& Writer::text(std::string_view value) {
    closeStartTag();
    appendEscaped(value, false);
    return *this;
}

Writer& Writer::raw(std::string_view value) {
    closeStartTag();
    out_ += value;
    if (sink_ && out_.size() > (1u << 16)) flush();
    return *this;
}

void Writer::flush() {
    if (sink_ && !out_.empty()) {
        sink_(out_);
        out_.clear();
    }
}

std::string Writer::take() {
    std::string result = std::move(out_);
    out_.clear();
    return result;
}

}  // namespace sharpexcel::xml
