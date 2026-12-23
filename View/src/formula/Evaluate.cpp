#include "Formula.h"
#include "core/Format.h"
#include "core/Text.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace pv {

const char* errorText(FormulaError e) {
    switch (e) {
        case FormulaError::none: return "";
        case FormulaError::value: return "#VALUE!";
        case FormulaError::divide: return "#DIV/0!";
        case FormulaError::reference: return "#REF!";
        case FormulaError::name: return "#NAME?";
        case FormulaError::cycle: return "#CYCLE!";
        case FormulaError::number: return "#NUM!";
        case FormulaError::blocked: return "#BLOCKED!";
        case FormulaError::record: return "#RECORD!";
        case FormulaError::notFound: return "#N/A";
        case FormulaError::parameters: return "#PARAM!";
        case FormulaError::external: return "#4D!";
        case FormulaError::unsupported: return "#UNSUPPORTED!";
    }
    return "";
}
static FormulaError errorNamed(const std::string& s) {
    for (int i = 1; i <= int(FormulaError::unsupported); ++i) if (s == errorText(FormulaError(i))) return FormulaError(i);
    return FormulaError::value;
}
double toSerial(const Value& v) {
    switch (v.kind) {
        case Value::Kind::date: return v.number == kNullDate ? 0 : v.number + 25569;
        case Value::Kind::time: return v.number / 86400;
        case Value::Kind::dateTime: return v.number / 86400 + 25569;
        default: return v.number;
    }
}
Value fromSerial(double n, Value::Kind k) {
    if (k == Value::Kind::date) return Value::ofDate(std::floor(n) - 25569);
    if (k == Value::Kind::time) return Value::ofTime(std::round(n * 86400));
    if (k == Value::Kind::dateTime) return Value::ofDateTime(std::round((n - 25569) * 86400));
    return Value::of(n);
}
std::string ExternalCall::key() const {
    std::string k = std::to_string(int(kind)) + name;
    for (const Value& v : args) { k += '\x1f'; k += std::to_string(int(v.kind)); k += v.kind == Value::Kind::text ? v.text() : std::to_string(v.number); }
    return k;
}

namespace {

using K = Value::Kind;
struct NotReady {};
struct Fail { FormulaError error; };
[[noreturn]] void fail(FormulaError e) { throw Fail{e}; }

// A cell, a range, or a value.
struct Arg { std::optional<Range> range; Value value; };

struct Machine {
    const Formula& f;
    Pos at;
    Source& source;
    bool excel() const { return f.dialect == Dialect::excel; }

    Value cell(Pos p) {
        Value v;
        if (!source.extent().contains(p)) fail(FormulaError::reference);
        if (!source.cell(p, v)) throw NotReady{};
        return v;
    }
    static const Value& check(const Value& v) { if (v.isError()) throw Fail{v.error}; return v; }
    Value single(const Range& r) {
        if (r.single()) return cell({r.left, r.top});
        if (r.left == r.right && at.row >= r.top && at.row <= r.bottom) return cell({r.left, at.row});       // the row or column of the formula
        if (r.top == r.bottom && at.col >= r.left && at.col <= r.right) return cell({at.col, r.top});
        fail(FormulaError::value);
    }
    Value value(const Arg& a) { return a.range ? single(*a.range) : a.value; }
    Value value(const Node& n) { return check(value(arg(n))); }

    double number(const Value& v) {
        switch (v.kind) {
            case K::none: return 0;
            case K::number: case K::boolean: return v.number;
            case K::time: return excel() ? toSerial(v) : v.number;
            case K::date: case K::dateTime: return excel() ? toSerial(v) : (fail(FormulaError::value), 0);
            case K::text: { double d = 0; if (excel() && parseLocalNumber(v.text(), d)) return d; fail(FormulaError::value); }
            case K::error: throw Fail{v.error};
            default: fail(FormulaError::value);
        }
    }
    double number(const Node& n) { return number(value(n)); }
    std::string text(const Value& v) {
        switch (v.kind) {
            case K::none: return "";
            case K::text: return v.text();
            case K::number: return generalNumber(v.number);
            case K::boolean: return excel() ? (v.number ? "TRUE" : "FALSE") : (v.number ? "True" : "False");
            case K::date: return excel() ? generalNumber(toSerial(v)) : formatDateTime(v.number, 0, true, false, 1);
            case K::time: return excel() ? generalNumber(toSerial(v)) : formatDateTime(0, v.number, false, true, 17);
            case K::dateTime: { if (excel()) return generalNumber(toSerial(v)); double d = std::floor(v.number / 86400); return formatDateTime(d, v.number - d * 86400, true, true, 14); }
            case K::error: throw Fail{v.error};
            default: fail(FormulaError::value);
        }
    }
    bool truth(const Value& v) {
        if (v.kind == K::text) { std::string l = lower(v.text()); if (l == "true") return true; if (l == "false") return false; fail(FormulaError::value); }
        if (v.kind == K::picture) fail(FormulaError::value);
        check(v);
        return v.number != 0;
    }
    static Value finite(double d) { if (!std::isfinite(d)) fail(FormulaError::number); return Value::of(d); }

    // ---- operators

    static int compareText(const std::string& a, const std::string& b) { int c = lower(a).compare(lower(b)); return c < 0 ? -1 : c > 0; }
    static bool wild(const std::string& a, const std::string& b) {                // 4D's @ at the end of the right operand
        if (b.empty() || b.back() != '@') return false;
        std::string x = lower(a), y = lower(b);
        return x.compare(0, y.size() - 1, y, 0, y.size() - 1) == 0;
    }
    static int rank(const Value& v) { return v.kind == K::text ? 1 : v.kind == K::boolean ? 2 : v.kind == K::none ? -1 : 0; }
    int compare(const Value& a, const Value& b) {
        if (a.kind == K::picture || b.kind == K::picture) fail(FormulaError::value);
        if (a.kind == K::none && b.kind == K::text) return compareText("", b.text());
        if (b.kind == K::none && a.kind == K::text) return compareText(a.text(), "");
        if (a.kind == K::text && b.kind == K::text) return compareText(a.text(), b.text());
        int ra = rank(a), rb = rank(b);
        if (ra >= 0 && rb >= 0 && ra != rb && (ra == 1 || rb == 1)) return ra < rb ? -1 : 1;
        double x = comparable(a), y = comparable(b);
        if (a.kind == K::none && b.kind == K::date) x = kNullDate;
        if (b.kind == K::none && a.kind == K::date) y = kNullDate;
        return x < y ? -1 : x > y;
    }
    // Dates and date-times on one scale; times and numbers on theirs.
    static double comparable(const Value& v) { return v.kind == K::date && v.number != kNullDate ? v.number * 86400 : v.number; }
    bool equals(const Value& a, const Value& b) { return (!excel() && a.kind == K::text && b.kind == K::text && wild(a.text(), b.text())) || compare(a, b) == 0; }

    Value plus(const Value& a, const Value& b, int sign) {
        if (!excel() && (a.kind == K::text || b.kind == K::text)) {
            if (sign > 0) return Value::ofText(text(a) + text(b));
            std::string s = text(a), t = text(b);                                 // "-" takes the second text out of the first
            if (std::size_t i = t.empty() ? std::string::npos : s.find(t); i != std::string::npos) s.erase(i, t.size());
            return Value::ofText(s);
        }
        auto day = [](const Value& v) { return v.kind == K::date || v.kind == K::dateTime; };
        auto null = [](const Value& v) { return v.kind == K::date && v.number == kNullDate; };
        if (null(a) || null(b)) return sign < 0 && day(a) && day(b) ? Value::of(0) : Value::ofDate(kNullDate);
        if (day(a) && day(b)) {
            if (sign > 0) fail(FormulaError::value);
            if (a.kind == K::date && b.kind == K::date) return Value::of(a.number - b.number);
            return Value::ofTime(comparable(a) - comparable(b));
        }
        if (day(a) || day(b)) {
            if (day(b) && sign < 0) fail(FormulaError::value);
            const Value &d = day(a) ? a : b, &n = day(a) ? b : a;
            if (n.kind == K::time) return Value::ofDateTime((d.kind == K::date ? d.number * 86400 : d.number) + sign * n.number);
            double days = excel() ? number(n) : n.number;
            if (n.kind != K::number && n.kind != K::none && n.kind != K::boolean) fail(FormulaError::value);
            if (d.kind == K::date && days == std::floor(days)) return Value::ofDate(d.number + sign * days);
            return Value::ofDateTime((d.kind == K::date ? d.number * 86400 : d.number) + sign * days * 86400);
        }
        if (a.kind == K::time || b.kind == K::time) {
            auto s = [&](const Value& v) { return v.kind == K::time || !excel() ? number4(v) : number(v) * 86400; };
            return Value::ofTime(s(a) + sign * s(b));
        }
        return finite(number(a) + sign * number(b));
    }
    double number4(const Value& v) { return v.kind == K::time ? v.number : number(v); }

    Value binary(const Node& n) {
        Value a = value(n.args[0]);
        Value b = value(n.args[1]);
        switch (n.op) {
            case Op::add: return plus(a, b, 1);
            case Op::subtract: return plus(a, b, -1);
            case Op::concat: return Value::ofText(text(a) + text(b));
            case Op::multiply: {
                bool time = !excel() && ((a.kind == K::time) != (b.kind == K::time));
                double r = number(a) * number(b);
                return time ? Value::ofTime(r) : finite(r);
            }
            case Op::divide: {
                double d = number(b), x = number(a);
                if (d == 0) fail(FormulaError::divide);
                return !excel() && a.kind == K::time && b.kind != K::time ? Value::ofTime(x / d) : finite(x / d);
            }
            case Op::remainder: {
                if (!excel() && a.kind == K::text && b.kind == K::text) {          // position of the second text in the first
                    std::size_t i = lower(a.text()).find(lower(b.text()));
                    return Value::of(b.text().empty() || i == std::string::npos ? 0 : double(toUtf16(std::string_view(a.text()).substr(0, i)).size() + 1));
                }
                double d = number(b), x = number(a);
                if (d == 0) fail(FormulaError::divide);
                return finite(std::fmod(x, d));                                    // the sign of the dividend, as 4D
            }
            case Op::quotient: { double d = number(b), x = number(a); if (d == 0) fail(FormulaError::divide); return finite(std::trunc(x / d)); }
            case Op::power: return finite(std::pow(number(a), number(b)));
            case Op::logicalAnd: return Value::ofBool(truth(a) && truth(b));
            case Op::logicalOr: return Value::ofBool(truth(a) || truth(b));
            case Op::equal: return Value::ofBool(equals(a, b));
            case Op::notEqual: return Value::ofBool(!equals(a, b));
            case Op::less: return Value::ofBool(compare(a, b) < 0);
            case Op::greater: return Value::ofBool(compare(a, b) > 0);
            case Op::lessEqual: return Value::ofBool(compare(a, b) <= 0);
            case Op::greaterEqual: return Value::ofBool(compare(a, b) >= 0);
            default: fail(FormulaError::value);
        }
    }
    Value call(ExternalCall c) { Value v; if (!source.external(c, v)) throw NotReady{}; return check(v); }

    Arg arg(const Node& n) {
        switch (n.op) {
            case Op::missing: return {};
            case Op::number: return {{}, Value::of(n.number)};
            case Op::text: return {{}, Value::ofText(n.text)};
            case Op::boolean: return {{}, Value::ofBool(n.number != 0)};
            case Op::date: return {{}, Value::ofDate(n.number)};
            case Op::time: return {{}, Value::ofTime(n.number)};
            case Op::error: fail(errorNamed(n.text));
            case Op::paren: return arg(n.args[0]);
            case Op::cell: if (!n.a.col) fail(FormulaError::reference); return {Range{n.a.col, n.a.row, n.a.col, n.a.row}, {}};
            case Op::range: if (!n.a.col || !n.b.col) fail(FormulaError::reference); return {Range{n.a.col, n.a.row, n.b.col, n.b.row}, {}};
            case Op::name: {
                if (auto r = source.named(n.text)) return {*r, {}};
                if (int f0 = findFunction(n.text, f.dialect); f0 >= 0 && functions()[std::size_t(f0)].least == 0) { Node c; c.op = Op::function; c.number = f0; return {{}, function(c)}; }
                if (excel()) fail(FormulaError::name);
                return {{}, call({ExternalCall::Kind::name, n.text, {}})};
            }
            case Op::field: return {{}, call({ExternalCall::Kind::field, n.text, {}})};
            case Op::external: {
                ExternalCall c{ExternalCall::Kind::call, n.text, {}};
                for (const Node& a : n.args) c.args.push_back(value(a));
                return {{}, call(std::move(c))};
            }
            case Op::function: {
                std::string name = functionName(n);
                if (name == "Range" || name == "Cell" || name == "INDIRECT") return {reference(n), {}};
                if (name == "Area") return {source.extent(), {}};
                if (name == "INDEX") return index(n);
                if (name == "If" && n.args.size() > 1) { bool t = truth(value(n.args[0])); if (t) return arg(n.args[1]); if (n.args.size() > 2) return arg(n.args[2]); return {{}, excel() ? Value::ofBool(false) : Value{}}; }
                return {{}, function(n)};
            }
            case Op::negate: {
                Value v = value(n.args[0]);
                if (v.kind == K::time && !excel()) return {{}, Value::ofTime(-v.number)};
                return {{}, Value::of(-number(v))};
            }
            case Op::plus: return {{}, value(n.args[0])};
            case Op::logicalNot: return {{}, Value::ofBool(!truth(value(n.args[0])))};
            case Op::percent: return {{}, Value::of(number(n.args[0]) / 100)};
            default: return {{}, binary(n)};
        }
    }

    // ---- functions

    static std::string functionName(const Node& n) { const Function& d = functions()[std::size_t(n.number)]; return d.view ? d.view : d.excel; }
    std::optional<Range> parseRange(const std::string& s) {
        Range e = source.extent();
        auto g = parseFormula(s, Dialect::view, e.right, e.bottom);
        if (g && g->root.op == Op::cell) return Range{g->root.a.col, g->root.a.row, g->root.a.col, g->root.a.row};
        if (g && g->root.op == Op::range) return Range{g->root.a.col, g->root.a.row, g->root.b.col, g->root.b.row};
        if (g && g->root.op == Op::name) return source.named(g->root.text);
        return {};
    }
    Range reference(const Node& n) {
        auto one = [&](const Node& a) {
            // Cell(A1) gives the cell itself; Cell("A1") reads the name.
            Arg x = arg(a);
            if (x.range && x.range->single() && !excel()) { Value v = cell({x.range->left, x.range->top}); if (v.kind != K::text) return *x.range; if (auto r = parseRange(v.text())) return *r; return *x.range; }
            Value v = check(value(x));
            auto r = v.kind == K::text ? parseRange(v.text()) : std::nullopt;
            if (!r) fail(FormulaError::reference);
            return *r;
        };
        Range r = one(n.args[0]);
        if (n.args.size() < 2) return r;
        Range s = one(n.args[1]);
        return {std::min(r.left, s.left), std::min(r.top, s.top), std::max(r.right, s.right), std::max(r.bottom, s.bottom)};
    }
    Range range(const Node& n) { Arg a = arg(n); if (!a.range) fail(FormulaError::parameters); return *a.range; }
    Arg index(const Node& n) {
        Range r = range(n.args[0]);
        int row = int(number(n.args[1])), col = n.args.size() > 2 ? int(number(n.args[2])) : 0;
        if (n.args.size() < 3 && r.top == r.bottom) std::swap(row, col);
        if (row < 0 || col < 0 || r.top + row - 1 > r.bottom || r.left + col - 1 > r.right) fail(FormulaError::reference);
        Range o = r;
        if (row) o.top = o.bottom = r.top + row - 1;
        if (col) o.left = o.right = r.left + col - 1;
        return {o, {}};
    }
    void each(const Range& r, const std::function<void(Pos, const Value&)>& fn) { if (!source.each(r, fn)) throw NotReady{}; }
    // Every value of the arguments. Text in cells does not take part in calculations.
    void values(const std::vector<Node>& args, const std::function<void(const Value&, bool inCell)>& fn) {
        for (const Node& n : args) {
            Arg a = arg(n);
            if (a.range) each(*a.range, [&](Pos, const Value& v) { fn(v, true); });
            else if (n.op != Op::missing) fn(a.value, false);
        }
    }
    struct Numbers { std::vector<double> v; K kind = K::number; };
    Numbers numbers(const std::vector<Node>& args) {
        Numbers out;
        bool first = true, mixed = false;
        values(args, [&](const Value& v, bool inCell) {
            check(v);
            bool counts = v.kind == K::number || v.kind == K::time || v.kind == K::date || v.kind == K::dateTime || (!inCell && v.kind == K::boolean);
            if (!counts) { if (!inCell && v.kind == K::text) out.v.push_back(number(v)); return; }
            if (first) { out.kind = v.kind == K::boolean ? K::number : v.kind; first = false; } else if (out.kind != v.kind) mixed = true;
            if (v.kind == K::date && v.number == kNullDate) return;
            out.v.push_back(excel() ? toSerial(v) : v.number);
        });
        if (mixed) out.kind = K::number;
        return out;
    }
    Value typed(double d, K k) { if (excel()) return k == K::number ? Value::of(d) : fromSerial(d, k); Value v = Value::of(d); v.kind = k; return v; }
    static double compound(double rate, double n) { return rate == 0 ? n : (1 - std::pow(1 + rate, -n)) / rate; }

    // Excel's time value of money: pv*(1+r)^n + pmt*(1+r*type)*((1+r)^n-1)/r + fv = 0
    static double future(double r, double n, double pmt, double pv, double type) { if (r == 0) return -(pv + pmt * n); double q = std::pow(1 + r, n); return -(pv * q + pmt * (1 + r * type) * (q - 1) / r); }
    static double present(double r, double n, double pmt, double fv, double type) { if (r == 0) return -(fv + pmt * n); double q = std::pow(1 + r, n); return -(fv + pmt * (1 + r * type) * (q - 1) / r) / q; }
    static double payment(double r, double n, double pv, double fv, double type) { if (n == 0) fail(FormulaError::number); if (r == 0) return -(pv + fv) / n; double q = std::pow(1 + r, n); return -(fv + pv * q) * r / ((1 + r * type) * (q - 1)); }
    static double periods(double r, double pmt, double pv, double fv, double type) { if (r == 0) { if (pmt == 0) fail(FormulaError::divide); return -(pv + fv) / pmt; } double z = pmt * (1 + r * type) / r; return std::log((z - fv) / (z + pv)) / std::log1p(r); }
    static double rate(double n, double pmt, double pv, double fv, double type) {
        // Bisection on a bracket found by growing it: slower than Newton, and it always ends.
        auto h = [&](double r) { return -future(r, n, pmt, pv, type) + fv; };
        double lo = -0.99, hi = 0.1, a = h(lo);
        for (int i = 0; i < 60 && (a > 0) == (h(hi) > 0); ++i) hi *= 1.6;
        if (!std::isfinite(a) || (a > 0) == (h(hi) > 0)) fail(FormulaError::number);
        for (int i = 0; i < 200; ++i) { double m = (lo + hi) / 2; if ((h(m) > 0) == (a > 0)) lo = m; else hi = m; }
        return (lo + hi) / 2;
    }
    static double rounded(double v, double d) {
        double p = std::pow(10, std::trunc(d)), x = std::fabs(v) * p;
        if (!std::isfinite(x)) return v;
        double r = std::floor(x + 0.5);
        if (x + 0.5 - r > 1 - 1e-9 * std::max(1.0, x) && x < 1e14) r += 1;           // 1.005 is stored a little below
        return std::copysign(r / p, v);
    }
    std::function<bool(const Value&)> criterion(const Value& c) {
        if (c.kind != K::text) return [this, c](const Value& v) { return v.kind != K::text && v.kind != K::none && !v.isError() && compare(v, c) == 0; };
        std::string s = c.text(), op = "=";
        for (const char* k : {"<=", ">=", "<>", "=", "<", ">"}) if (s.rfind(k, 0) == 0) { op = k; s = s.substr(op.size()); break; }
        double d = 0;
        bool num = parseLocalNumber(s, d);
        std::string low = lower(s);
        return [op, num, d, low](const Value& v) {
            if (v.isError()) return false;
            if (num) {
                if (v.kind == K::text || v.kind == K::none) return op == "<>";
                double x = toSerial(v);
                return op == "=" ? x == d : op == "<>" ? x != d : op == "<" ? x < d : op == ">" ? x > d : op == "<=" ? x <= d : x >= d;
            }
            bool m = v.kind == K::text && glob(lower(v.text()), low);
            if (op == "=") return m;
            if (op == "<>") return !m;
            if (v.kind != K::text) return false;
            int k = compareText(v.text(), low);
            return op == "<" ? k < 0 : op == ">" ? k > 0 : op == "<=" ? k <= 0 : k >= 0;
        };
    }
    static bool glob(const std::string& s, const std::string& p) {                // * and ?, without backtracking more than one star
        std::size_t i = 0, k = 0, star = std::string::npos, mark = 0;
        while (i < s.size()) {
            if (k < p.size() && (p[k] == '?' || p[k] == s[i]) && p[k] != '*') { ++i; ++k; }
            else if (k < p.size() && p[k] == '*') { star = k++; mark = i; }
            else if (star != std::string::npos) { k = star + 1; i = ++mark; }
            else return false;
        }
        while (k < p.size() && p[k] == '*') ++k;
        return k == p.size();
    }
    Value nth(const Range& r, std::int64_t i) {                                     // row by row
        std::int32_t w = r.right - r.left + 1;
        if (i < 0 || i >= r.count()) fail(FormulaError::reference);
        return cell({r.left + std::int32_t(i % w), r.top + std::int32_t(i / w)});
    }
    std::int64_t lookup(const Value& v, const Range& r, int mode) {                 // 0 exact, 1 largest <=, -1 smallest >=
        std::int64_t found = -1;
        Value best;
        std::int32_t w = r.right - r.left + 1;
        each(r, [&](Pos p, const Value& x) {
            if (x.isError() || rank(x) != rank(v) || (found >= 0 && mode == 0)) return;
            int c = compare(x, v);
            std::int64_t i = std::int64_t(p.row - r.top) * w + (p.col - r.left);
            if (mode == 0) { if (c == 0 || (v.kind == K::text && glob(lower(x.text()), lower(v.text())))) found = i; }
            else if (c == 0 ? (found < 0 || compare(best, v) != 0) : ((c < 0) == (mode > 0) && (found < 0 || (mode > 0 ? compare(x, best) >= 0 : compare(x, best) < 0)))) { found = i; best = x; }
        });
        return found;
    }

    Value function(const Node& n);
};

double civil(double days, int part) { Civil c = civilFrom(wholeDays(days)); return part == 0 ? c.year : part == 1 ? c.month : c.day; }
double addMonths(double days, std::int64_t months, bool end) {
    Civil c = civilFrom(wholeDays(days));
    std::int64_t m = std::int64_t(c.year) * 12 + c.month - 1 + months;
    if (m < 12 || m > 12 * 32767) fail(FormulaError::number);
    int y = int(m / 12), k = int(m % 12) + 1, d = end ? 31 : c.day;
    while (!validDate(y, k, d)) --d;
    return double(daysFrom(y, k, d));
}

Value Machine::function(const Node& n) {
    const std::string name = functionName(n);
    const std::vector<Node>& a = n.args;
    auto num = [&](std::size_t i, double other = 0) { return i < a.size() && a[i].op != Op::missing ? number(a[i]) : other; };
    auto str = [&](std::size_t i) { return text(value(a[i])); };
    auto is = [&](const char* s) { return name == s; };
    auto day = [&](std::size_t i) { Value v = value(a[i]); if (v.kind == K::dateTime) return std::floor(v.number / 86400); if (v.kind == K::date) return v.number; if (excel()) return std::floor(number(v)) - 25569; fail(FormulaError::value); };
    auto seconds = [&](std::size_t i) { Value v = value(a[i]); double s = v.kind == K::time || v.kind == K::dateTime ? v.number : number(v) * 86400; s = std::round(s); return s - std::floor(s / 86400) * 86400; };
    if (n.number < 0) fail(FormulaError::name);

    if (is("Sum") || is("Average") || is("Min") || is("Max") || is("Variance") || is("StdDeviation") || is("COUNT") || is("PRODUCT") || is("MEDIAN") || is("STDEV.S") || is("STDEVP") || is("STDEV.P") || is("VAR.S") || is("VARP") || is("VAR.P")) {
        Numbers v = numbers(a);
        std::size_t c = v.v.size();
        if (is("COUNT")) return Value::of(double(c));
        if (is("Min") || is("Max")) return c ? typed(is("Min") ? *std::min_element(v.v.begin(), v.v.end()) : *std::max_element(v.v.begin(), v.v.end()), v.kind) : Value::of(0);
        if (is("PRODUCT")) { double p = c ? 1 : 0; for (double x : v.v) p *= x; return finite(p); }
        if (is("MEDIAN")) { if (!c) fail(FormulaError::number); std::sort(v.v.begin(), v.v.end()); return typed(c % 2 ? v.v[c / 2] : (v.v[c / 2 - 1] + v.v[c / 2]) / 2, v.kind); }
        double sum = 0, lost = 0;
        for (double x : v.v) { double t = sum + x; lost += std::fabs(sum) >= std::fabs(x) ? (sum - t) + x : (x - t) + sum; sum = t; }
        sum += lost;
        if (is("Sum")) return typed(sum, v.kind == K::time ? K::time : K::number);
        if (is("Average")) { if (!c) fail(FormulaError::divide); return typed(sum / double(c), v.kind); }
        bool whole = is("STDEVP") || is("STDEV.P") || is("VARP") || is("VAR.P");
        if (c < (whole ? 1u : 2u)) fail(FormulaError::divide);
        double mean = sum / double(c), q = 0;
        for (double x : v.v) q += (x - mean) * (x - mean);
        q /= double(whole ? c : c - 1);
        return Value::of(is("Variance") || is("VAR.S") || is("VARP") || is("VAR.P") ? q : std::sqrt(q));
    }
    if (is("Count")) { double c = 0; values(a, [&](const Value& v, bool) { if (!v.empty()) ++c; }); return Value::of(c); }
    if (is("COUNTBLANK")) { Range r = range(a[0]); double c = 0; each(r, [&](Pos, const Value& v) { if (!(v.kind == K::text && v.text().empty())) ++c; }); return Value::of(double(r.count()) - c); }
    if (is("And") || is("Or")) {
        bool all = true, any = false;
        values(a, [&](const Value& v, bool inCell) { check(v); if (inCell && v.kind == K::text) return; bool t = truth(v); all &= t; any |= t; });
        return Value::ofBool(is("And") ? all : any);
    }
    if (is("Not")) return Value::ofBool(!truth(value(a[0])));
    if (is("True")) return Value::ofBool(true);
    if (is("False")) return Value::ofBool(false);
    if (is("Empty")) { Arg x = arg(a[0]); if (!x.range) return Value::ofBool(x.value.empty() || (!excel() && x.value.kind == K::text && x.value.text().empty())); bool e = true; each(*x.range, [&](Pos, const Value& v) { if (!v.empty() && (excel() || v.kind != K::text || !v.text().empty())) e = false; }); return Value::ofBool(e); }
    if (is("Type")) {
        Value v = value(arg(a[0]));
        switch (v.kind) { case K::text: return Value::ofText("S"); case K::date: return Value::ofText("D"); case K::time: return Value::ofText("H"); case K::dateTime: return Value::ofText("T"); case K::picture: return Value::ofText("P"); case K::boolean: return Value::ofText("B"); case K::error: throw Fail{v.error}; case K::none: return Value::ofText(""); default: return Value::ofText("N"); }
    }
    if (is("IFERROR")) { try { Value v = value(a[0]); return v; } catch (const Fail&) { return value(a[1]); } }
    if (is("ISERROR")) { try { value(a[0]); return Value::ofBool(false); } catch (const Fail&) { return Value::ofBool(true); } }
    if (is("ISNUMBER")) { K k = value(arg(a[0])).kind; return Value::ofBool(k == K::number || k == K::date || k == K::time || k == K::dateTime); }
    if (is("ISTEXT")) return Value::ofBool(value(arg(a[0])).kind == K::text);
    if (is("CHOOSE")) { int i = int(num(0)); if (i < 1 || std::size_t(i) >= a.size()) fail(FormulaError::value); return value(a[std::size_t(i)]); }

    // Mathematics
    if (is("Abs")) { Value v = value(a[0]); if (v.kind == K::time && !excel()) return Value::ofTime(std::fabs(v.number)); return Value::of(std::fabs(number(v))); }
    if (is("Exp")) return finite(std::exp(num(0)));
    if (is("Log")) { double x = num(0); if (x <= 0) fail(FormulaError::number); return finite(std::log(x)); }
    if (is("LOG")) { double x = num(0), b = num(1, 10); if (x <= 0 || b <= 0 || b == 1) fail(FormulaError::number); return finite(std::log(x) / std::log(b)); }
    if (is("LOG10")) { double x = num(0); if (x <= 0) fail(FormulaError::number); return finite(std::log10(x)); }
    if (is("Random")) return excel() ? Value::of(source.random()) : Value::of(std::floor(source.random() * 32768));   // as 4D's Random
    if (is("Rounding")) { Value v = value(a[0]); return finite(rounded(number(v), num(1))); }
    if (is("ROUNDUP") || is("ROUNDDOWN") || is("TRUNC")) { double p = std::pow(10, std::trunc(num(1))), x = std::fabs(num(0)) * p; return finite(std::copysign((is("ROUNDUP") ? std::ceil(x - 1e-9) : std::floor(x + 1e-9)) / p, num(0))); }
    if (is("INT")) return finite(std::floor(num(0)));
    if (is("SIGN")) { double x = num(0); return Value::of((x > 0) - (x < 0)); }
    if (is("MOD")) { double x = num(0), d = num(1); if (d == 0) fail(FormulaError::divide); return finite(x - d * std::floor(x / d)); }
    if (is("QUOTIENT")) { double d = num(1); if (d == 0) fail(FormulaError::divide); return finite(std::trunc(num(0) / d)); }
    if (is("POWER")) return finite(std::pow(num(0), num(1)));
    if (is("CEILING") || is("FLOOR")) { double s = num(1, 1); if (s == 0) return Value::of(0); double q = num(0) / s; return finite((is("CEILING") ? std::ceil(q - 1e-9) : std::floor(q + 1e-9)) * s); }
    if (is("SquareRoot")) { double x = num(0); if (x < 0) fail(FormulaError::number); return Value::of(std::sqrt(x)); }
    if (is("Pi")) return Value::of(3.14159265358979323846);
    if (is("Sin")) return finite(std::sin(num(0)));
    if (is("Cos")) return finite(std::cos(num(0)));
    if (is("Tan")) return finite(std::tan(num(0)));
    if (is("ArcSin")) return finite(std::asin(num(0)));
    if (is("ArcCos")) return finite(std::acos(num(0)));
    if (is("ArcTan")) return finite(std::atan(num(0)));
    if (is("ATAN2")) return finite(std::atan2(num(1), num(0)));
    if (is("DEGREES")) return finite(num(0) * 180 / 3.14159265358979323846);
    if (is("RADIANS")) return finite(num(0) / 180 * 3.14159265358979323846);
    if (is("LARGE") || is("SMALL")) { Numbers v = numbers({a[0]}); std::size_t k = std::size_t(std::max(0.0, num(1))); if (!k || k > v.v.size()) fail(FormulaError::number); std::sort(v.v.begin(), v.v.end()); return typed(is("SMALL") ? v.v[k - 1] : v.v[v.v.size() - k], v.kind); }
    if (is("SUMPRODUCT")) {
        std::vector<Range> r;
        for (const Node& x : a) r.push_back(range(x));
        for (const Range& x : r) if (x.right - x.left != r[0].right - r[0].left || x.bottom - x.top != r[0].bottom - r[0].top) fail(FormulaError::value);
        double sum = 0;
        std::vector<std::pair<Pos, Value>> cells;
        each(r[0], [&](Pos p, const Value& v) { cells.push_back({p, v}); });
        for (auto& [p, v] : cells) { check(v); double x = v.kind == K::number ? v.number : 0; for (std::size_t i = 1; i < r.size() && x != 0; ++i) { Value w = check(cell({r[i].left + p.col - r[0].left, r[i].top + p.row - r[0].top})); x *= w.kind == K::number ? w.number : 0; } sum += x; }
        return finite(sum);
    }
    if (is("SUMIF") || is("COUNTIF") || is("AVERAGEIF")) {
        Range r = range(a[0]), s = a.size() > 2 ? range(a[2]) : r;
        auto test = criterion(value(a[1]));
        std::vector<Pos> hits;
        double sum = 0, c = 0;
        each(r, [&](Pos p, const Value& v) { if (test(v)) hits.push_back(p); });
        if (is("COUNTIF")) return Value::of(double(hits.size()));
        for (Pos p : hits) { Value v = check(cell({s.left + p.col - r.left, s.top + p.row - r.top})); if (v.kind == K::number || v.kind == K::time || v.kind == K::date) { sum += excel() ? toSerial(v) : v.number; ++c; } }
        if (is("SUMIF")) return finite(sum);
        if (!c) fail(FormulaError::divide);
        return finite(sum / c);
    }

    // Text
    if (is("String")) {
        Value v = value(a[0]);
        if (a.size() < 2) return Value::ofText(text(v));
        Value g = value(a[1]);
        std::string format = g.kind == K::number ? "" : text(g);
        if (v.kind == K::date || v.kind == K::time || v.kind == K::dateTime) {
            double d = v.kind == K::dateTime ? std::floor(v.number / 86400) : v.number, s = v.kind == K::dateTime ? v.number - d * 86400 : v.number;
            return Value::ofText(formatDateTime(d, s, v.kind != K::time, v.kind != K::date, g.kind == K::number ? int(g.number) : 0));
        }
        if (v.kind == K::boolean) { std::size_t i = format.find(';'); return Value::ofText(i == std::string::npos ? text(v) : v.number ? format.substr(0, i) : format.substr(i + 1)); }
        if (v.kind == K::text) return v;
        return Value::ofText(formatNumber(number(v), excel() ? "[x]" + format : format));
    }
    if (is("Length")) return Value::of(double(toUtf16(str(0)).size()));
    if (is("SubString") || is("LEFT") || is("RIGHT")) {
        std::u16string s = toUtf16(str(0));
        double from = is("SubString") ? num(1) : 1, count = is("SubString") ? num(2, double(s.size())) : num(1, 1);
        if (is("RIGHT")) { count = std::min(count, double(s.size())); from = double(s.size()) - count + 1; }
        if (count <= 0 || from > double(s.size())) return Value::ofText("");
        from = std::max(1.0, from);
        return Value::ofText(toUtf8(s.substr(std::size_t(from) - 1, std::size_t(std::min(count, double(s.size()))))));
    }
    if (is("CONCATENATE") || is("CONCAT")) { std::string s; values(a, [&](const Value& v, bool) { s += text(v); }); return Value::ofText(s); }
    if (is("UPPER") || is("LOWER")) {
        std::u16string s = toUtf16(lower(str(0)));
        if (is("UPPER")) for (char16_t& c : s) { if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3C9 && c != 0x3C2) || (c >= 0x430 && c <= 0x44F)) c = char16_t(c - 32); else if (c >= 0x450 && c <= 0x45F) c = char16_t(c - 80); }
        return Value::ofText(toUtf8(s));
    }
    if (is("TRIM")) { std::string s, o; s = str(0); for (char c : s) if (c != ' ' || (!o.empty() && o.back() != ' ')) o += c; while (!o.empty() && o.back() == ' ') o.pop_back(); return Value::ofText(o); }
    if (is("REPT")) { std::string s = str(0), o; double c = num(1); if (c < 0 || c * double(s.size()) > 32767) fail(FormulaError::value); for (int i = 0; i < int(c); ++i) o += s; return Value::ofText(o); }
    if (is("EXACT")) return Value::ofBool(str(0) == str(1));
    if (is("FIND")) { std::u16string f0 = toUtf16(str(0)), s = toUtf16(str(1)); double from = num(2, 1); std::size_t i = from < 1 ? std::u16string::npos : s.find(f0, std::size_t(from) - 1); if (i == std::u16string::npos) fail(FormulaError::value); return Value::of(double(i + 1)); }
    if (is("SUBSTITUTE")) { std::string s = str(0), o = str(1), w = str(2); int which = int(num(3)), k = 0; if (o.empty()) return Value::ofText(s); for (std::size_t i = 0; (i = s.find(o, i)) != std::string::npos;) { if (!which || ++k == which) { s.replace(i, o.size(), w); i += w.size(); if (which) break; } else i += o.size(); } return Value::ofText(s); }
    if (is("VALUE")) { Value v = value(a[0]); if (v.kind != K::text) return Value::of(number(v)); Typed t = recognise(v.text()); if (t.kind == Typed::none || t.kind == Typed::boolean) fail(FormulaError::value); return Value::of(t.kind == Typed::date ? t.value + 25569 : t.kind == Typed::time ? t.value / 86400 : t.kind == Typed::dateTime ? t.value / 86400 + 25569 : t.value); }

    // Dates
    if (is("CurrentDate")) return Value::ofDate(std::floor(source.now() / 86400));
    if (is("CurrentTime")) { double t = std::floor(source.now()); return Value::ofTime(t - std::floor(t / 86400) * 86400); }
    if (is("NOW")) return Value::ofDateTime(std::floor(source.now()));
    if (is("AddToDate")) {
        Value v = value(a[0]);
        if (v.kind != K::date && v.kind != K::dateTime) fail(FormulaError::value);
        if (v.number == kNullDate) return v;
        double d = v.kind == K::date ? v.number : std::floor(v.number / 86400), t = v.kind == K::date ? 0 : v.number - d * 86400;
        double r = addMonths(d, std::int64_t(num(2)) + 12 * std::int64_t(num(3)), false) + std::trunc(num(1));
        return v.kind == K::date ? Value::ofDate(r) : Value::ofDateTime(r * 86400 + t);
    }
    if (is("DATE")) { double y = std::trunc(num(0)), m = std::trunc(num(1)), d = std::trunc(num(2)); if (y < 1900) y += 1900; if (y > 9999 || std::fabs(m) > 1e5) fail(FormulaError::number); return Value::ofDate(addMonths(double(daysFrom(int(y), 1, 1)), std::int64_t(m) - 1, false) + d - 1); }
    if (is("TIME")) return Value::ofTime(num(0) * 3600 + num(1) * 60 + num(2));
    if (is("YEAR") || is("MONTH") || is("DAY")) return Value::of(civil(day(0), is("YEAR") ? 0 : is("MONTH") ? 1 : 2));
    if (is("HOUR")) return Value::of(std::floor(seconds(0) / 3600));
    if (is("MINUTE")) return Value::of(std::fmod(std::floor(seconds(0) / 60), 60));
    if (is("SECOND")) return Value::of(std::fmod(seconds(0), 60));
    if (is("WEEKDAY")) { int w = int((std::int64_t(day(0)) % 7 + 11) % 7), t = int(num(1, 1)); return Value::of(t == 2 ? (w + 6) % 7 + 1 : t == 3 ? (w + 6) % 7 : w + 1); }
    if (is("EDATE") || is("EOMONTH")) return Value::ofDate(addMonths(day(0), std::int64_t(num(1)), is("EOMONTH")));

    // Finance
    if (is("CVCompound")) return finite(num(2) * compound(num(0), num(1)));
    if (is("FVCompound")) { double r = num(0), t = num(1); return finite(num(2) * (r == 0 ? t : (std::pow(1 + r, t) - 1) / r)); }
    if (is("CVSimple")) return finite(num(2) / std::pow(1 + num(0), num(1)));
    if (is("FVSimple")) return finite(num(2) * std::pow(1 + num(0), num(1)));
    if (is("MonthlyValue")) { double c = compound(num(0), num(1)); if (c == 0) fail(FormulaError::divide); return finite(num(2) / c); }
    if (is("PeriodNumber1")) return finite(periods(num(0), -num(1), num(2), 0, 0));
    if (is("PeriodNumber2")) { double r = num(0), p = num(2); if (p == 0 || r <= -1) fail(FormulaError::number); if (r == 0) fail(FormulaError::divide); return finite(std::log(num(1) / p) / std::log1p(r)); }
    if (is("Rate1")) return finite(rate(num(0), -num(1), num(2), 0, 0));
    if (is("Rate2")) { double t = num(0), p = num(2); if (t == 0 || p == 0) fail(FormulaError::divide); return finite(std::pow(num(1) / p, 1 / t) - 1); }
    if (is("PV")) return finite(present(num(0), num(1), num(2), num(3), num(4)));
    if (is("FV")) return finite(future(num(0), num(1), num(2), num(3), num(4)));
    if (is("PMT")) return finite(payment(num(0), num(1), num(2), num(3), num(4)));
    if (is("NPER")) return finite(periods(num(0), num(1), num(2), num(3), num(4)));
    if (is("RATE")) return finite(rate(num(0), num(1), num(2), num(3), num(4)));

    // Cells
    if (is("Column") || is("Row")) { Pos p = at; if (!a.empty()) { Range r = range(a[0]); p = {r.left, r.top}; } return Value::of(is("Column") ? p.col : p.row); }
    if (is("Find")) {                                                               // the first value at or after the one searched for, in a sorted range
        Value v = value(a[0]);
        Range s = range(a[1]), r = range(a[2]);
        std::int64_t i = lookup(v, s, -1);
        if (i < 0) fail(FormulaError::notFound);
        return nth(r, i);
    }
    if (is("FindCell")) {                                                           // column by column; gives the name of the cell
        Value v = value(a[0]);
        Range r = range(a[1]);
        Pos best{};
        each(r, [&](Pos p, const Value& x) { if (!x.isError() && rank(x) == rank(v) && equals(x, v) && (!best.col || p.col < best.col || (p.col == best.col && p.row < best.row))) best = p; });
        return Value::ofText(best.col ? cellName(best) : "");
    }
    if (is("MATCH")) { Range r = range(a[1]); int mode = a.size() > 2 ? int(num(2)) : 1; std::int64_t i = lookup(value(a[0]), r, mode > 0 ? 1 : mode < 0 ? -1 : 0); if (i < 0) fail(FormulaError::notFound); return Value::of(double(i + 1)); }
    if (is("VLOOKUP") || is("HLOOKUP")) {
        Range r = range(a[1]), k = r;
        bool v = is("VLOOKUP");
        (v ? k.right : k.bottom) = v ? r.left : r.top;
        int c = int(num(2));
        if (c < 1 || c > (v ? r.right - r.left : r.bottom - r.top) + 1) fail(FormulaError::reference);
        std::int64_t i = lookup(value(a[0]), k, a.size() < 4 || truth(value(a[3])) ? 1 : 0);
        if (i < 0) fail(FormulaError::notFound);
        return cell(v ? Pos{r.left + c - 1, r.top + std::int32_t(i)} : Pos{r.left + std::int32_t(i), r.top + c - 1});
    }
    if (is("XLOOKUP")) {
        int mode = a.size() > 4 ? int(num(4)) : 0;
        std::int64_t i = lookup(value(a[0]), range(a[1]), mode < 0 ? 1 : mode > 0 && mode < 2 ? -1 : 0);
        if (i < 0) { if (a.size() > 3 && a[3].op != Op::missing) return value(a[3]); fail(FormulaError::notFound); }
        return nth(range(a[2]), i);
    }
    if (is("Eval4D")) return call({ExternalCall::Kind::evaluate, str(0), {}});
    if (is("Cell") || is("Range") || is("INDIRECT") || is("Area") || is("INDEX") || is("If")) return value(arg(n));
    fail(FormulaError::name);
}

}  // namespace

Evaluation evaluate(const Formula& f, Pos at, Source& source) {
    if (!f.supported) return {Value::ofError(FormulaError::unsupported), true};
    try {
        Machine m{f, at, source};
        return {m.value(m.arg(f.root)), true};
    } catch (const NotReady&) {
        return {{}, false};
    } catch (const Fail& e) {
        return {Value::ofError(e.error), true};
    }
}

}  // namespace pv
