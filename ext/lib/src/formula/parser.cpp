#include "formula/parser.hpp"

#include "calc/function.hpp"
#include "sharpexcel/error.hpp"
#include "util/text.hpp"

namespace sharpexcel::formula {

namespace {

using Kind = Node::Kind;

class Parser {
public:
    explicit Parser(std::string_view source) : source_(source), tokens_(tokenize(source)) {}

    Node run() {
        if (tokens_.empty()) fail("empty formula");
        Node root = expression(0);
        // A name such as "List" may refer to several areas ("A1:B2,D4:E5"). A comma between numbers, on the
        // other hand, is mostly a misplaced decimal separator and still gives an error.
        if (peek(TokenType::Comma) && isReferenceLike(root)) {
            root = wrap(Kind::Union, std::move(root));
            while (peek(TokenType::Comma)) {
                ++i_;
                root.children.push_back(expression(0));
                if (!isReferenceLike(root.children.back())) fail("unexpected ','");
            }
        }
        if (i_ < tokens_.size()) fail("unexpected '" + tokenText(tokens_[i_]) + "'");
        return root;
    }

private:
    [[noreturn]] void fail(const std::string& message) const {
        throw CalculationException("Formula error: " + message + " in '" + std::string(source_.substr(0, 200)) + "'");
    }
    std::string tokenText(const Token& t) const { return std::string(source_.substr(t.begin, t.end - t.begin)); }

    bool peek(TokenType type) const noexcept { return i_ < tokens_.size() && tokens_[i_].type == type; }
    bool peekOperator(std::string_view text) const noexcept { return peek(TokenType::Operator) && tokens_[i_].text == text; }
    void expect(TokenType type, const char* what) {
        if (!peek(type)) fail(std::string("expected ") + what);
        ++i_;
    }

    static bool binaryOperator(const Token& token, BinaryOp& op, int& precedence) noexcept {
        struct Entry {
            std::string_view text;
            BinaryOp op;
            int precedence;
        };
        static constexpr Entry kTable[] = {
            {"=", BinaryOp::Equal, 1},         {"<>", BinaryOp::NotEqual, 1},  {"<", BinaryOp::Less, 1},
            {"<=", BinaryOp::LessEqual, 1},    {">", BinaryOp::Greater, 1},    {">=", BinaryOp::GreaterEqual, 1},
            {"&", BinaryOp::Concat, 2},        {"+", BinaryOp::Add, 3},        {"-", BinaryOp::Subtract, 3},
            {"*", BinaryOp::Multiply, 4},      {"/", BinaryOp::Divide, 4},     {"^", BinaryOp::Power, 5}};
        if (token.type != TokenType::Operator) return false;
        for (const Entry& e : kTable) {
            if (e.text == token.text) {
                op = e.op;
                precedence = e.precedence;
                return true;
            }
        }
        return false;
    }

    static bool isReferenceLike(const Node& n) noexcept {
        return n.kind == Kind::Reference || n.kind == Kind::Name || n.kind == Kind::Function || n.kind == Kind::Group ||
               n.kind == Kind::Range || n.kind == Kind::Intersection || n.kind == Kind::Error;
    }

    static Node wrap(Kind kind, Node a) {
        Node node;
        node.kind = kind;
        node.children.push_back(std::move(a));
        return node;
    }
    static Node wrap(Kind kind, Node a, Node b) {
        Node node = wrap(kind, std::move(a));
        node.children.push_back(std::move(b));
        return node;
    }

    static constexpr int kMaxDepth = 200;
    /// Chains such as "5%%%%..." and "A1:B2:C3..." get one level deeper at every step.
    void extend(int& links) const {
        if (++links > kMaxDepth) fail("nested too deeply");
    }

    /// Keeps maliciously deep nesting from overflowing the stack.
    struct Depth {
        explicit Depth(Parser& p) : parser(p) {
            if (++parser.depth_ > kMaxDepth) parser.fail("nested too deeply");
        }
        ~Depth() { --parser.depth_; }
        Parser& parser;
    };

    Node expression(int minimum) {
        const Depth guard(*this);
        Node left = unary();
        BinaryOp op{};
        int precedence = 0;
        bool chain = false;
        while (i_ < tokens_.size() && binaryOperator(tokens_[i_], op, precedence) && precedence >= minimum) {
            const BinaryOp current = op;
            ++i_;
            Node right = expression(precedence + 1);  // all operators are left-associative; 2^3^2 = 64
            right.op = current;
            if (chain) left.children.push_back(std::move(right));
            else left = wrap(Kind::Binary, std::move(left), std::move(right));
            chain = true;
        }
        return left;
    }

    /// in Excel the unary minus binds tighter than the exponent: -2^2 = 4
    Node unary() {
        if (peekOperator("-") || peekOperator("+")) {
            const Depth guard(*this);
            const Kind kind = tokens_[i_].text == "-" ? Kind::Negate : Kind::Plus;
            ++i_;
            return wrap(kind, unary());
        }
        Node node = intersection();
        int links = 0;
        while (peekOperator("%")) {
            extend(links);
            ++i_;
            node = wrap(Kind::Percent, std::move(node));
        }
        return node;
    }

    Node intersection() {
        Node left = range();
        int links = 0;
        while (peek(TokenType::Intersection)) {
            extend(links);
            ++i_;
            left = wrap(Kind::Intersection, std::move(left), range());
        }
        return left;
    }

    Node range() {
        Node left = primary();
        int links = 0;
        while (peekOperator(":")) {
            extend(links);
            ++i_;
            left = wrap(Kind::Range, std::move(left), primary());
        }
        return left;
    }

    Node primary() {
        if (i_ >= tokens_.size()) fail("unexpected end");
        Token& token = tokens_[i_++];
        Node node;
        switch (token.type) {
            case TokenType::Number:
                node.kind = Kind::Number;
                node.number = token.number;
                return node;
            case TokenType::String:
                node.kind = Kind::String;
                node.text = std::move(token.text);
                return node;
            case TokenType::Error:
                node.kind = Kind::Error;
                node.error = token.error;
                return node;
            case TokenType::Reference:
                node.kind = token.reference.external ? Kind::Unsupported : Kind::Reference;
                node.text = token.reference.external ? token.reference.toString() : "";
                node.reference = std::make_unique<Reference>(std::move(token.reference));
                return node;
            case TokenType::Name:
                if (token.reference.sheet.empty()) {
                    const bool isTrue = text::iequals(token.text, "TRUE");
                    if (isTrue || text::iequals(token.text, "FALSE")) {
                        node.kind = Kind::Boolean;
                        node.boolean = isTrue;
                        return node;
                    }
                }
                node.kind = token.reference.external ? Kind::Unsupported : Kind::Name;
                node.text = std::move(token.text);
                node.reference = std::make_unique<Reference>(std::move(token.reference));
                return node;
            case TokenType::Unsupported:
                node.kind = Kind::Unsupported;
                node.text = std::move(token.text);
                return node;
            case TokenType::Function: return function(token);
            case TokenType::OpenBrace: return array();
            case TokenType::OpenParen: {
                Node inner = expression(0);
                if (peek(TokenType::Comma)) {
                    inner = wrap(Kind::Union, std::move(inner));
                    while (peek(TokenType::Comma)) {
                        ++i_;
                        inner.children.push_back(expression(0));
                    }
                }
                expect(TokenType::CloseParen, "')'");
                return wrap(Kind::Group, std::move(inner));
            }
            default: --i_; fail("unexpected '" + tokenText(tokens_[i_]) + "'");
        }
    }

    Node function(Token& token) {
        Node node;
        node.kind = Kind::Function;
        std::string_view name = token.text;
        for (std::string_view prefix : {"_xlfn.", "_xlws."}) {
            if (name.size() > prefix.size() && text::iequals(name.substr(0, prefix.size()), prefix))
                name.remove_prefix(prefix.size());
        }
        node.text = text::upper(name);
        node.function = calc::findFunction(node.text);
        expect(TokenType::OpenParen, "'('");
        if (peek(TokenType::CloseParen)) {
            ++i_;
            return node;
        }
        while (true) {
            if (peek(TokenType::Comma) || peek(TokenType::CloseParen)) node.children.emplace_back();  // empty argument
            else node.children.push_back(expression(0));
            if (peek(TokenType::Comma)) {
                ++i_;
                continue;
            }
            expect(TokenType::CloseParen, "')'");
            return node;
        }
    }

    /// {1,-2;"a",TRUE}
    Node array() {
        Node node;
        node.kind = Kind::Array;
        node.rows = 1;
        std::uint32_t width = 0;
        while (true) {
            bool negative = false;
            while (peekOperator("-") || peekOperator("+")) {
                if (tokens_[i_].text == "-") negative = !negative;
                ++i_;
            }
            Node item = primary();
            const bool constant = item.kind == Kind::Number || item.kind == Kind::String ||
                                  item.kind == Kind::Boolean || item.kind == Kind::Error;
            if (!constant || (negative && item.kind != Kind::Number)) fail("array constants may only hold values");
            if (negative) item.number = -item.number;
            node.children.push_back(std::move(item));
            ++width;
            if (peek(TokenType::Comma)) {
                ++i_;
                continue;
            }
            if (node.columns == 0) node.columns = width;
            if (width != node.columns) fail("array rows have different lengths");
            width = 0;
            if (peek(TokenType::Semicolon)) {
                ++i_;
                ++node.rows;
                continue;
            }
            expect(TokenType::CloseBrace, "'}'");
            return node;
        }
    }

    std::string_view source_;
    std::vector<Token> tokens_;
    std::size_t i_ = 0;
    int depth_ = 0;
};

}  // namespace

Node parse(std::string_view formula) { return Parser(formula).run(); }

}  // namespace sharpexcel::formula
