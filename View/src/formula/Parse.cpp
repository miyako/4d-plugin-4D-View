#include "Formula.h"
#include "core/Format.h"
#include "core/Text.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace pv {
namespace {

struct Token {
    enum Kind { end, number, string, date, time, word, op, open, close, separator, field, error } kind = end;
    std::string text;
    double value = 0;
    std::size_t at = 0;
};
struct Failure { std::size_t at; std::string message; };

bool letter(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80; }
bool digit(unsigned char c) { return c >= '0' && c <= '9'; }

// Operators longer than one byte first.
struct Symbol { const char* text; const char* op; };
const Symbol kView[] = {{"≠", "#"}, {"≤", "<="}, {"≥", ">="}, {"÷", "÷"}, {"¬", "¬"}, {"<=", "<="}, {">=", ">="}, {"<>", "#"}, {"=", "="}, {"#", "#"}, {"<", "<"}, {">", ">"},
                        {"+", "+"}, {"-", "-"}, {"*", "*"}, {"/", "/"}, {"\\", "\\"}, {"^", "^"}, {"&", "&"}, {"|", "|"}, {"~", "¬"}, {"%", "%"}, {":", ":"}};
const Symbol kExcel[] = {{"<=", "<="}, {">=", ">="}, {"<>", "#"}, {"=", "="}, {"<", "<"}, {">", ">"}, {"+", "+"}, {"-", "-"}, {"*", "*"}, {"/", "/"}, {"^", "^"}, {"&", "&"}, {"%", "%"}, {":", ":"}};

std::vector<Token> tokens(const std::string& s, Dialect d) {
    std::vector<Token> out;
    std::size_t i = 0;
    bool view = d == Dialect::view;
    auto starts = [&](const char* p) { return s.compare(i, std::char_traits<char>::length(p), p) == 0; };
    auto quoted = [&](const std::string& open, const std::string& close, bool doubled) {
        std::size_t from = i;
        i += open.size();
        std::string t;
        for (;; ) {
            if (i >= s.size()) throw Failure{from, "text without a closing quotation mark"};
            if (s.compare(i, close.size(), close) == 0) {
                if (doubled && s.compare(i + close.size(), close.size(), close) == 0) { t += close; i += 2 * close.size(); continue; }
                i += close.size();
                return t;
            }
            t += s[i++];
        }
    };
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c <= ' ') { ++i; continue; }
        if (starts("\u00A0")) { i += 2; continue; }
        Token t;
        t.at = i;
        if (c == '"') { t.kind = Token::string; t.text = quoted("\"", "\"", true); }
        else if (view && c == '\'') { t.kind = Token::string; t.text = quoted("'", "'", true); }
        else if (view && starts("“")) { t.kind = Token::string; t.text = quoted("“", "”", false); }
        else if (view && c == '!') {                                             // !02/21/02!
            std::string body = quoted("!", "!", false);
            Typed v = recognise(body);
            t.kind = Token::date;
            if (v.kind == Typed::date) t.value = v.value;
            else if (body.find_first_not_of("0/-. ") == std::string::npos) t.value = kNullDate;
            else throw Failure{t.at, "not a date"};
        }
        else if (view && (c == '?' || starts("†"))) {                             // ?12:30:00?
            std::string mark = c == '?' ? "?" : "†", body = quoted(mark, mark, false);
            Typed v = recognise(body);
            if (v.kind != Typed::time) throw Failure{t.at, "not a time"};
            t.kind = Token::time;
            t.value = v.value;
        }
        else if (digit(c) || ((c == '.' || (view && c == locale().decimal)) && i + 1 < s.size() && digit(static_cast<unsigned char>(s[i + 1])))) {
            std::string n;
            bool point = false;
            while (i < s.size() && (digit(static_cast<unsigned char>(s[i])) || (!point && (s[i] == '.' || (view && s[i] == locale().decimal))))) { if (!digit(static_cast<unsigned char>(s[i]))) { point = true; n += '.'; } else n += s[i]; ++i; }
            if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                std::size_t k = i + 1;
                if (k < s.size() && (s[k] == '+' || s[k] == '-')) ++k;
                if (k < s.size() && digit(static_cast<unsigned char>(s[k]))) { n += s.substr(i, k - i); i = k; while (i < s.size() && digit(static_cast<unsigned char>(s[i]))) n += s[i++]; }
            }
            t.kind = Token::number;
            t.value = std::strtod(n.c_str(), nullptr);
        }
        else if (c == '[') {                                                     // [Table]Field
            if (!view) throw Failure{t.at, "structured or external reference"};
            std::size_t e = s.find(']', i);
            if (e == std::string::npos) throw Failure{t.at, "] expected"};
            t.kind = Token::field;
            std::size_t k = e + 1;
            while (k < s.size() && (letter(static_cast<unsigned char>(s[k])) || digit(static_cast<unsigned char>(s[k])) || s[k] == ' ') && !(s.compare(k, 2, "÷") == 0 || s.compare(k, 2, "¬") == 0 || s.compare(k, 3, "≠") == 0 || s.compare(k, 3, "≤") == 0 || s.compare(k, 3, "≥") == 0)) ++k;
            t.text = trim(s.substr(i, k - i));
            i = k;
        }
        else if (!view && c == '#') {
            std::size_t k = i + 1;
            while (k < s.size() && (letter(static_cast<unsigned char>(s[k])) || digit(static_cast<unsigned char>(s[k])) || s[k] == '/' || s[k] == '!' || s[k] == '?')) ++k;
            t.kind = Token::error;
            t.text = s.substr(i, k - i);
            i = k;
        }
        else if (c == '(') { t.kind = Token::open; ++i; }
        else if (c == ')') { t.kind = Token::close; ++i; }
        else if (c == ';' || (!view && c == ',')) { t.kind = Token::separator; ++i; }
        else {
            bool found = false;
            auto match = [&](const Symbol& k) { if (!found && starts(k.text)) { found = true; t.kind = Token::op; t.text = k.op; i += std::char_traits<char>::length(k.text); } };
            if (view) for (const Symbol& k : kView) match(k); else for (const Symbol& k : kExcel) match(k);
            if (!found) {
                if (!letter(c) && c != '$') throw Failure{t.at, "unexpected character"};
                // Names of 4D methods and commands contain spaces.
                std::size_t k = i;
                while (k < s.size()) {
                    unsigned char x = static_cast<unsigned char>(s[k]);
                    bool symbol = false;
                    if (view && x >= 0x80) for (const char* q : {"≠", "≤", "≥", "÷", "¬", "†", "“", "”", "\u00A0"}) symbol |= s.compare(k, std::char_traits<char>::length(q), q) == 0;
                    if (symbol) break;
                    if (letter(x) || digit(x) || x == '$' || (view && x == ' ') || (!view && x == '.')) ++k; else break;
                }
                t.kind = Token::word;
                t.text = trim(s.substr(i, k - i));
                i = k;
                if (!view && i < s.size() && s[i] == '!') throw Failure{t.at, "reference to another sheet"};
            }
        }
        out.push_back(std::move(t));
    }
    Token e;
    e.at = s.size();
    out.push_back(e);
    return out;
}

bool cellRef(const std::string& s, std::int32_t columns, std::int32_t rows, Ref& r) {
    std::size_t i = 0;
    r = {};
    if (i < s.size() && s[i] == '$') { r.absCol = true; ++i; }
    std::size_t from = i;
    while (i < s.size() && ((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z'))) ++i;
    r.col = columnNumber(s.substr(from, i - from));
    if (i < s.size() && s[i] == '$') { r.absRow = true; ++i; }
    from = i;
    while (i < s.size() && digit(static_cast<unsigned char>(s[i]))) ++i;
    if (!r.col || i != s.size() || i == from || i - from > 7 || s[from] == '0') return false;
    r.row = std::atoi(s.c_str() + from);
    return r.col <= columns && r.row <= rows;
}

struct Parser {
    std::vector<Token> t;
    Dialect dialect;
    std::int32_t columns, rows;
    std::size_t i = 0;
    int depth = 0, terms = 0;

    const Token& peek() const { return t[i]; }
    bool take(const char* op) { if (t[i].kind == Token::op && t[i].text == op) { ++i; return true; } return false; }
    [[noreturn]] void fail(const std::string& m) const { throw Failure{t[i].at, m}; }
    static Node node(Op op, std::vector<Node> args = {}) { Node n; n.op = op; n.args = std::move(args); return n; }

    // 4D View: 1 unary, 2 multiplicative (^ and & included), 3 additive (| included), 4 comparisons. From left to right.
    // Excel: comparisons, &, additive, multiplicative, ^, %, unary.
    struct Binary { const char* text; Op op; int view, excel; };
    static const Binary* binary(const Token& k, Dialect d) {
        static const Binary list[] = {
            {"=", Op::equal, 1, 1}, {"#", Op::notEqual, 1, 1}, {"<", Op::less, 1, 1}, {">", Op::greater, 1, 1}, {"<=", Op::lessEqual, 1, 1}, {">=", Op::greaterEqual, 1, 1},
            {"+", Op::add, 2, 3}, {"-", Op::subtract, 2, 3}, {"|", Op::logicalOr, 2, 0},
            {"*", Op::multiply, 3, 4}, {"/", Op::divide, 3, 4}, {"\\", Op::remainder, 3, 0}, {"÷", Op::quotient, 3, 0}, {"^", Op::power, 3, 5}, {"&", Op::logicalAnd, 3, 2}};
        if (k.kind != Token::op) return nullptr;
        for (const Binary& b : list) if (k.text == b.text && (d == Dialect::view ? b.view : b.excel)) return &b;
        return nullptr;
    }
    Node expression(int level = 1) {
        if (++depth > 200) fail("too many levels");
        Node left = unary();
        for (;;) {
            const Binary* b = binary(peek(), dialect);
            int p = b ? (dialect == Dialect::view ? b->view : b->excel) : 0;
            if (!b || p < level) break;
            ++i;
            if (++terms > 500) fail("formula too long");          // each one is a level of the tree
            Node right = expression(p + 1);
            Op op = b->op == Op::logicalAnd && dialect == Dialect::excel ? Op::concat : b->op;
            std::vector<Node> two;
            two.push_back(std::move(left));
            two.push_back(std::move(right));
            left = node(op, std::move(two));
        }
        --depth;
        return left;
    }
    Node unary() {
        if (++depth > 200) fail("too many levels");
        struct Leave { int& d; ~Leave() { --d; } } leave{depth};
        if (take("-")) return node(Op::negate, one(unary()));
        if (take("+")) return node(Op::plus, one(unary()));
        if (take("¬")) return node(Op::logicalNot, one(unary()));
        Node n = primary();
        while (take("%")) n = node(Op::percent, one(std::move(n)));
        return n;
    }
    static std::vector<Node> one(Node n) { std::vector<Node> v; v.push_back(std::move(n)); return v; }
    Node primary() {
        if (++depth > 200) fail("too many levels");
        struct Leave { int& d; ~Leave() { --d; } } leave{depth};
        Token k = peek();
        Node n;
        switch (k.kind) {
            case Token::number: ++i; n.op = Op::number; n.number = k.value; return n;
            case Token::string: ++i; n.op = Op::text; n.text = k.text; return n;
            case Token::date: ++i; n.op = Op::date; n.number = k.value; return n;
            case Token::time: ++i; n.op = Op::time; n.number = k.value; return n;
            case Token::field: ++i; n.op = Op::field; n.text = k.text; return n;
            case Token::error: ++i; n.op = Op::error; n.text = k.text; return n;
            case Token::open: {
                ++i;
                n = node(Op::paren, one(expression()));
                if (peek().kind != Token::close) fail(") expected");
                ++i;
                return n;
            }
            case Token::word: break;
            default: fail(k.kind == Token::end ? "value expected at the end" : "value expected");
        }
        ++i;
        if (peek().kind == Token::open) return call(k);
        Ref a, b;
        if (cellRef(k.text, columns, rows, a)) {
            n.op = Op::cell;
            n.a = a;
            if (peek().kind == Token::op && peek().text == ":" && t[i + 1].kind == Token::word && t[i + 2].kind != Token::open && cellRef(t[i + 1].text, columns, rows, b)) {
                i += 2;
                n.op = Op::range;
                if (a.col > b.col) { std::swap(a.col, b.col); std::swap(a.absCol, b.absCol); }
                if (a.row > b.row) { std::swap(a.row, b.row); std::swap(a.absRow, b.absRow); }
                n.a = a;
                n.b = b;
            }
            return n;
        }
        if (dialect == Dialect::excel) {
            std::string up = lower(k.text);
            if (up == "true" || up == "false") { n.op = Op::boolean; n.number = up == "true"; return n; }
            if (peek().kind == Token::op && peek().text == ":") {                      // A:C, whole columns
                std::string p = k.text, q = t[i + 1].text;
                bool ap = p[0] == '$', aq = !q.empty() && q[0] == '$';
                std::int32_t x = columnNumber(p.substr(ap)), y = columnNumber(q.substr(aq));
                if (t[i + 1].kind == Token::word && x && y && x <= columns && y <= columns) {
                    i += 2;
                    n.op = Op::range;
                    n.a = {std::min(x, y), 1, ap, true};
                    n.b = {std::max(x, y), rows, aq, true};
                    return n;
                }
            }
        }
        if (k.text.find('$') != std::string::npos) throw Failure{k.at, "not a name"};
        if (k.text.empty()) throw Failure{k.at, "not a name"};
        n.op = Op::name;                              // a cell name, a method, a command or a variable
        n.text = k.text;
        return n;
    }
    Node call(const Token& k) {
        ++i;                                          // (
        Node n;
        n.text = k.text;
        int f = findFunction(k.text, dialect);
        if (f < 0 && dialect == Dialect::excel) throw Failure{k.at, "function " + k.text};
        n.op = f >= 0 ? Op::function : Op::external;
        n.number = f;
        if (peek().kind == Token::close) ++i;
        else for (;;) {
            if (peek().kind == Token::separator || peek().kind == Token::close) n.args.push_back(node(Op::missing));
            else n.args.push_back(expression());
            if (peek().kind == Token::separator) { ++i; continue; }
            if (peek().kind == Token::close) { ++i; break; }
            fail(") or ; expected");
        }
        if (f >= 0) {
            const Function& d = functions()[std::size_t(f)];
            int count = int(n.args.size());
            if (count < d.least || (d.most >= 0 && count > d.most)) throw Failure{k.at, "wrong number of parameters for " + k.text};
        }
        return n;
    }
};

}  // namespace

std::optional<Formula> parseFormula(const std::string& text, Dialect dialect, std::int32_t columns, std::int32_t rows, ParseError* error) {
    Formula f;
    f.dialect = dialect;
    f.source = trim(text);
    if (!f.source.empty() && f.source[0] == '=') f.source = trim(f.source.substr(1));
    try {
        Parser p{tokens(f.source, dialect), dialect, columns, rows};
        if (p.peek().kind == Token::end) throw Failure{0, "empty formula"};
        f.root = p.expression();
        if (p.peek().kind != Token::end) throw Failure{p.peek().at, "operator expected"};
        return f;
    } catch (const Failure& e) {
        if (error) *error = {e.at, e.message};
        if (dialect == Dialect::view) return std::nullopt;
        f.root = {};
        f.root.op = Op::error;
        f.supported = false;
        return f;
    }
}

// ---- printing --------------------------------------------------------------------------------------------------------------

std::string refText(const Ref& r) {
    if (!r.col || !r.row) return "#REF!";
    return (r.absCol ? "$" : "") + columnName(r.col) + (r.absRow ? "$" : "") + std::to_string(r.row);
}
std::string literalText(const std::string& s) {
    std::string o = "\"";
    for (char c : s) { if (c == '"') o += '"'; o += c; }
    return o + "\"";
}
namespace {

struct Printer {
    Dialect d;
    const std::function<bool(const Node&)>& textual;
    bool excel() const { return d == Dialect::excel; }

    static int level(Op op, bool excel) {
        switch (op) {
            case Op::equal: case Op::notEqual: case Op::less: case Op::greater: case Op::lessEqual: case Op::greaterEqual: return 1;
            case Op::concat: return excel ? 2 : 2;
            case Op::add: case Op::subtract: return excel ? 3 : 2;
            case Op::logicalOr: return 2;
            case Op::multiply: case Op::divide: return excel ? 4 : 3;
            case Op::remainder: case Op::quotient: case Op::logicalAnd: return 3;
            case Op::power: return excel ? 5 : 3;
            case Op::negate: case Op::plus: case Op::logicalNot: case Op::percent: return 6;
            default: return 7;
        }
    }
    std::string number(double v) const {
        char b[40];
        for (int p = 15; p <= 17; ++p) { std::snprintf(b, sizeof b, "%.*g", p, v); if (std::strtod(b, nullptr) == v) break; }
        std::string s = b;
        for (char& c : s) { if (c == 'e') c = 'E'; if (c == '.' && !excel()) c = locale().decimal; }
        return s;
    }
    std::string list(const std::vector<Node>& args) const {
        std::string s;
        for (std::size_t i = 0; i < args.size(); ++i) { if (i) s += excel() ? "," : ";"; s += print(args[i]); }
        return s;
    }
    std::string arg(const Node& n, std::size_t i, int least = 0) const { return i < n.args.size() ? wrap(n.args[i], least) : ""; }
    std::string wrap(const Node& n, int least) const { std::string s = print(n); return level(n.op, excel()) < least ? "(" + s + ")" : s; }
    std::string call(const Node& n) const {
        const Function& f = functions()[std::size_t(n.number)];
        if (!excel()) return std::string(f.view ? f.view : f.excel) + "(" + list(n.args) + ")";
        std::string name = f.view ? f.view : "";
        auto a = [&](std::size_t i) { return arg(n, i); };
        auto minus = [&](std::size_t i) { return "-" + arg(n, i, 6); };
        if (name == "CVCompound") return "PV(" + a(0) + "," + a(1) + "," + minus(2) + ")";
        if (name == "FVCompound") return "FV(" + a(0) + "," + a(1) + "," + minus(2) + ")";
        if (name == "CVSimple") return "PV(" + a(0) + "," + a(1) + ",0," + minus(2) + ")";
        if (name == "FVSimple") return "FV(" + a(0) + "," + a(1) + ",0," + minus(2) + ")";
        if (name == "MonthlyValue") return "PMT(" + a(0) + "," + a(1) + "," + minus(2) + ")";
        if (name == "PeriodNumber1") return "NPER(" + a(0) + "," + minus(1) + "," + a(2) + ")";
        if (name == "PeriodNumber2") return "NPER(" + a(0) + ",0," + minus(2) + "," + a(1) + ")";
        if (name == "Rate1") return "RATE(" + a(0) + "," + minus(1) + "," + a(2) + ")";
        if (name == "Rate2") return "RATE(" + a(0) + ",0," + minus(2) + "," + a(1) + ")";
        if (name == "Find") return "_xlfn.XLOOKUP(" + a(0) + "," + a(1) + "," + a(2) + ",,1)";
        if (name == "CurrentTime") return "MOD(NOW(),1)";
        if (name == "AddToDate") return "EDATE(" + arg(n, 0, 3) + "," + arg(n, 2, 4) + "+12*" + arg(n, 3, 5) + ")+" + arg(n, 1, 4);
        if (name == "Range") return "INDIRECT(" + arg(n, 0, 3) + "&\":\"&" + arg(n, 1, 3) + ")";
        if (name == "String" && n.args.size() == 1) return arg(n, 0, 3) + "&\"\"";
        if (name == "String" && n.args[1].op == Op::text) return "TEXT(" + a(0) + "," + literalText(excelFormat(n.args[1].text)) + ")";
        if (name == "SubString" && n.args.size() == 2) return "MID(" + a(0) + "," + a(1) + ",32767)";
        if (!f.excel) return name + "(" + list(n.args) + ")";       // the caller keeps the value: see excelCanRun
        std::string x = f.excel;
        if (x == "XLOOKUP" || x == "CONCAT") x = "_xlfn." + x;
        if (x == "STDEV.S" || x == "STDEV.P" || x == "VAR.S" || x == "VAR.P") x = "_xlfn." + x;
        return x + "(" + list(n.args) + ")";
    }
    std::string print(const Node& n) const {
        switch (n.op) {
            case Op::number: return number(n.number);
            case Op::text: return literalText(n.text);
            case Op::boolean: return excel() ? (n.number ? "TRUE" : "FALSE") : (n.number ? "True()" : "False()");
            case Op::date: {
                if (n.number == kNullDate) return excel() ? "0" : "!00/00/00!";
                if (excel()) { Civil c = civilFrom(std::int64_t(n.number)); return "DATE(" + std::to_string(c.year) + "," + std::to_string(c.month) + "," + std::to_string(c.day) + ")"; }
                return "!" + formatDateTime(n.number, 0, true, false, 4) + "!";
            }
            case Op::time: {
                std::int64_t s = std::int64_t(n.number);
                if (excel()) return "TIME(" + std::to_string(s / 3600) + "," + std::to_string(s / 60 % 60) + "," + std::to_string(s % 60) + ")";
                return "?" + formatDateTime(0, n.number, false, true, 17) + "?";
            }
            case Op::error: return n.text.empty() ? "#REF!" : n.text;
            case Op::missing: return "";
            case Op::cell: return refText(n.a);
            case Op::range: return n.a.col && n.b.col ? refText(n.a) + ":" + refText(n.b) : "#REF!";
            case Op::name: case Op::field: return n.text;
            case Op::paren: return "(" + print(n.args[0]) + ")";
            case Op::negate: return "-" + wrap(n.args[0], 6);
            case Op::plus: return "+" + wrap(n.args[0], 6);
            case Op::logicalNot: return excel() ? "NOT(" + print(n.args[0]) + ")" : "¬" + wrap(n.args[0], 6);
            case Op::percent: return wrap(n.args[0], 7) + "%";
            case Op::function: return call(n);
            case Op::external: return n.text + "(" + list(n.args) + ")";
            default: break;
        }
        const Node &a = n.args[0], &b = n.args[1];
        if (excel()) {
            if (n.op == Op::remainder) return "MOD(" + print(a) + "," + print(b) + ")";
            if (n.op == Op::quotient) return "QUOTIENT(" + print(a) + "," + print(b) + ")";
            if (n.op == Op::logicalAnd) return "AND(" + print(a) + "," + print(b) + ")";
            if (n.op == Op::logicalOr) return "OR(" + print(a) + "," + print(b) + ")";
        }
        Op op = n.op;
        if (op == Op::add && excel() && textual && (textual(a) || textual(b))) op = Op::concat;
        const char* s = "";
        switch (op) {
            case Op::add: s = "+"; break;
            case Op::subtract: s = "-"; break;
            case Op::multiply: s = "*"; break;
            case Op::divide: s = "/"; break;
            case Op::remainder: s = "\\"; break;
            case Op::quotient: s = "÷"; break;
            case Op::power: s = "^"; break;
            case Op::concat: s = excel() ? "&" : "+"; break;
            case Op::logicalAnd: s = "&"; break;
            case Op::logicalOr: s = "|"; break;
            case Op::equal: s = "="; break;
            case Op::notEqual: s = excel() ? "<>" : "#"; break;
            case Op::less: s = "<"; break;
            case Op::greater: s = ">"; break;
            case Op::lessEqual: s = "<="; break;
            case Op::greaterEqual: s = ">="; break;
            default: break;
        }
        int l = level(op, excel());
        return wrap(a, l) + s + wrap(b, l + 1);
    }
};

}  // namespace

std::string printFormula(const Formula& f, Dialect d, const std::function<bool(const Node&)>& textual) {
    if (d == f.dialect && !f.source.empty()) return f.source;
    if (!f.supported) return f.source;
    return Printer{d, textual}.print(f.root);
}

// ---- references --------------------------------------------------------------------------------------------------------------

void visitRefs(const Node& n, const std::function<void(const Node&)>& fn) {
    if (n.op == Op::cell || n.op == Op::range || n.op == Op::name || n.op == Op::external || n.op == Op::field || n.op == Op::function) fn(n);
    for (const Node& a : n.args) visitRefs(a, fn);
}
bool isVolatile(const Node& root) {
    bool v = false;
    static const std::vector<std::string> names{"Eval4D", "Random", "CurrentDate", "CurrentTime", "Cell", "Range", "Area", "FindCell"};
    visitRefs(root, [&](const Node& n) {
        if (n.op == Op::external || n.op == Op::field) v = true;
        if (n.op != Op::function) return;
        const Function& f = functions()[std::size_t(n.number)];
        if (f.view) v |= std::find(names.begin(), names.end(), f.view) != names.end();
        else v |= std::string(f.excel) == "NOW";
    });
    return v;
}
static bool change(Node& n, const std::function<bool(Node&)>& fn) {
    bool any = (n.op == Op::cell || n.op == Op::range) && fn(n);
    for (Node& a : n.args) any |= change(a, fn);
    return any;
}
Formula moved(const Formula& f, std::int32_t dc, std::int32_t dr, std::int32_t maxColumn, std::int32_t maxRow) {
    Formula g = f;
    bool any = change(g.root, [&](Node& n) {
        auto one = [&](Ref& r) {
            if (!r.col) return;
            if (!r.absCol) r.col += dc;
            if (!r.absRow) r.row += dr;
            if (r.col < 1 || r.row < 1 || r.col > maxColumn || r.row > maxRow) r = {};
        };
        one(n.a);
        if (n.op == Op::range) { one(n.b); if (!n.a.col || !n.b.col) n.a = n.b = {}; }
        return true;
    });
    if (any && (dc || dr) && g.supported) g.source.clear();
    return g;
}
bool shiftRange(Range& r, const Shift& s) {
    std::int32_t &lo = s.rows ? r.top : r.left, &hi = s.rows ? r.bottom : r.right;
    bool inside = s.rows ? (r.left >= s.within.left && r.right <= s.within.right) : (r.top >= s.within.top && r.bottom <= s.within.bottom);
    if (!inside || hi < s.at) return false;
    if (s.count > 0) {
        if (lo >= s.at) lo += s.count;
        hi += s.count;
        return true;
    }
    std::int32_t n = -s.count, last = s.at + n - 1;
    if (lo >= s.at && hi <= last) { r = {}; return true; }
    if (lo > last) lo -= n; else if (lo >= s.at) lo = s.at;
    if (hi > last) hi -= n; else hi = s.at - 1;
    return true;
}
FormulaPtr shifted(const FormulaPtr& f, const Shift& s) {
    Formula g = *f;
    bool any = change(g.root, [&](Node& n) {
        if (!n.a.col) return false;
        Range r{n.a.col, n.a.row, n.op == Op::range ? n.b.col : n.a.col, n.op == Op::range ? n.b.row : n.a.row}, was = r;
        if (!shiftRange(r, s) || r == was) return false;
        n.a.col = r.left; n.a.row = r.top;
        if (n.op == Op::range) { n.b.col = r.right; n.b.row = r.bottom; }
        return true;
    });
    if (!any) return f;
    if (g.supported) g.source.clear();
    return std::make_shared<const Formula>(std::move(g));
}
FormulaPtr relocated(const FormulaPtr& f, const Range& from, std::int32_t dc, std::int32_t dr) {
    Formula g = *f;
    bool any = change(g.root, [&](Node& n) {
        Pos a{n.a.col, n.a.row}, b = n.op == Op::range ? Pos{n.b.col, n.b.row} : a;
        if (!a.col || !from.contains(a) || !from.contains(b)) return false;
        n.a.col += dc; n.a.row += dr;
        if (n.op == Op::range) { n.b.col += dc; n.b.row += dr; }
        return true;
    });
    if (!any) return f;
    if (g.supported) g.source.clear();
    return std::make_shared<const Formula>(std::move(g));
}

}  // namespace pv
