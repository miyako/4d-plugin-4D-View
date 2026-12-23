// The entry point of every command, its arguments, errors, events and what formulas ask of 4D.
#include "Internal.h"
#include <cmath>

namespace pv {

const std::vector<CommandInfo>& commandTable() {
    static const std::vector<CommandInfo> t = {
#define PV_COMMANDS
#include "core/Tables.inc"
#undef PV_COMMANDS
    };
    return t;
}
const CommandInfo* findCommand(std::string_view name) {
    static const auto index = [] { std::map<std::string, const CommandInfo*> m; for (const auto& c : commandTable()) m[lower(c.name)] = &c; return m; }();
    auto i = index.find(lower(name));
    return i == index.end() ? nullptr : i->second;
}
std::string errorMessage(Err e) {
    struct Row { std::int32_t code; const char* text; };
    static const Row rows[] = {
#define PV_ERRORS
#include "core/Tables.inc"
#undef PV_ERRORS
    };
    if (e == Err::ok) return "";
    for (const Row& r : rows) if (r.code == std::int32_t(e)) return r.text;
    return rows[0].text;
}
static Renderer*& current() { static Renderer* r = nullptr; return r; }
void setRenderer(Renderer* r) { current() = r; }
Renderer* renderer() { return current(); }

namespace detail {

std::mutex& globalMutex() { static std::mutex m; return m; }
PluginSettings& pluginSettings() { static PluginSettings s; return s; }
static std::string& method() { static std::string s; return s; }
std::string errorMethod() { std::lock_guard g(globalMutex()); return method(); }
void setErrorMethod(std::string s) { std::lock_guard g(globalMutex()); method() = std::move(s); }
void applyDefaultSize(Area& a) {
    std::int32_t c, r;
    { std::lock_guard g(globalMutex()); c = pluginSettings().v[2]; r = pluginSettings().v[3]; }
    if (c != a.document.sheet().columns || r != a.document.sheet().rows) a.document.reset(c, r);
}

// ---- arguments ------------------------------------------------------------------------------------------------------------

double Ctx::d(std::size_t k) const {
    if (k >= args.size()) return 0;
    double v = 0;
    if (auto* i = std::get_if<std::int32_t>(&args[k].v)) v = *i;
    else if (auto* x = std::get_if<double>(&args[k].v)) v = *x;
    else if (auto* y = std::get_if<Value>(&args[k].v)) v = y->number;
    if (!std::isfinite(v)) fail(Err::outOfRange);
    return v;
}
std::int32_t Ctx::i(std::size_t k) const { double v = std::trunc(d(k)); return v < -2147483648.0 ? INT32_MIN : v > 2147483647.0 ? INT32_MAX : std::int32_t(v); }
std::string Ctx::s(std::size_t k) const { if (k < args.size()) if (auto* s = std::get_if<std::string>(&args[k].v)) return *s; return ""; }
Value Ctx::v(std::size_t k) const {
    if (k >= args.size()) return {};
    if (auto* v = std::get_if<Value>(&args[k].v)) return *v;
    if (auto* s = std::get_if<std::string>(&args[k].v)) return Value::ofText(*s);
    return Value::of(d(k));
}
const Bytes& Ctx::blob(std::size_t k) const { static const Bytes none; if (k < args.size()) if (auto* b = std::get_if<Bytes>(&args[k].v)) return *b; return none; }
const ArrayValue& Ctx::array(std::size_t k) const {
    if (k < args.size()) if (auto* a = std::get_if<ArrayValue>(&args[k].v); a && a->type != ArrayValue::Type::none) return *a;
    fail(Err::arrayType);
}
std::vector<std::int32_t> Ctx::numbers(std::size_t k) const {
    const ArrayValue& a = array(k);
    require(a.type == ArrayValue::Type::integer || a.type == ArrayValue::Type::real, Err::numericArray);
    std::vector<std::int32_t> v;
    for (const Value& x : a.items) v.push_back(std::int32_t(std::clamp(x.number, -2147483647.0, 2147483647.0)));
    return v;
}
std::vector<std::string> Ctx::texts(std::size_t k) const {
    const ArrayValue& a = array(k);
    require(a.type == ArrayValue::Type::text, Err::textArray);
    std::vector<std::string> v;
    for (const Value& x : a.items) v.push_back(x.text());
    return v;
}
bool Ctx::on(std::size_t k) const { std::int32_t v = i(k); require(v == 0 || v == 1, Err::outOfRange); return v != 0; }
void Ctx::outList(int k, const std::vector<std::int32_t>& v) { ArrayValue a; a.type = ArrayValue::Type::integer; for (std::int32_t x : v) a.items.push_back(Value::of(x)); out(k, Arg{a}); }
void Ctx::outList(int k, const std::vector<std::string>& v) { ArrayValue a; a.type = ArrayValue::Type::text; for (const auto& x : v) a.items.push_back(Value::ofText(x)); out(k, Arg{a}); }
void Ctx::open(bool defaultsToo) {
    std::int32_t id = i(0);
    if (id == 0 && !defaultsToo) fail(Err::viewArea);
    area = Registry::shared().get(id);
    if (!area) fail(Err::viewArea);
    lock = std::unique_lock(area->mutex);
}
std::int32_t Ctx::column(std::size_t k) { std::int32_t c = i(k); require(c >= 1 && c <= doc().sheet().columns, Err::column); return c; }
std::int32_t Ctx::row(std::size_t k) { std::int32_t r = i(k); require(r >= 1 && r <= doc().sheet().rows, Err::row); return r; }
Pos Ctx::pos(std::size_t k) { std::int32_t c = column(k); return {c, row(k + 1)}; }
Range Ctx::range(std::size_t k) {
    Range r{i(k), i(k + 1), i(k + 2), i(k + 3)};
    if (r.left > r.right) std::swap(r.left, r.right);
    if (r.top > r.bottom) std::swap(r.top, r.bottom);
    require(doc().valid(r), Err::range);
    return r;
}
Value Ctx::value(Pos p) {
    for (int round = 0; round < 100 && !doc().ready(p); ++round) {
        auto requests = doc().takeRequests();
        if (requests.empty()) break;
        Dynamic d = doc().sheet().dynamic;
        AreaId id = area->id;
        AreaPtr a = area;
        unlocked([&] { answer(host, a, std::move(requests), d, id); return 0; });
    }
    return doc().value(p);
}

// ---- what formulas and dynamic columns ask of 4D ---------------------------------------------------------------------------------

static std::vector<std::vector<Value>> page(Host& host, const Dynamic& d, AreaId id, std::int32_t number) {
    std::int32_t first = number * Document::kPage + 1, count = std::min(Document::kPage, d.rows - first + 1);
    std::vector<std::vector<Value>> out(d.columns.size());
    if (count < 1) return out;
    std::vector<FieldRef> fields;
    std::vector<std::size_t> where;
    for (std::size_t i = 0; i < d.columns.size(); ++i) {
        const DynamicColumn& c = d.columns[i];
        if (c.kind == DynamicColumn::Kind::array) out[i] = host.readArray(c.variable, first, count).items;
        else if (c.kind == DynamicColumn::Kind::field) { fields.push_back({c.table, c.field}); where.push_back(i); }
        else out[i] = host.calculatedColumn(c.method, id, std::int32_t(i) + 1, c.type, first, count);
    }
    if (!fields.empty()) if (auto v = host.readSelection(d.master, fields, first, count)) for (std::size_t i = 0; i < where.size() && i < v.value.size(); ++i) out[where[i]] = std::move(v.value[i]);
    return out;
}
void answer(Host& host, const AreaPtr& area, std::vector<Request> requests, const Dynamic& d, AreaId id) {
    bool blocked;
    { std::lock_guard g(area->mutex); blocked = area->document.blocked(); }
    for (const Request& r : requests) {
        if (r.kind == Request::Kind::page) { auto v = blocked ? std::vector<std::vector<Value>>(d.columns.size(), std::vector<Value>(std::size_t(Document::kPage), Value::ofError(FormulaError::blocked))) : page(host, d, id, r.page); std::lock_guard g(area->mutex); area->document.answerPage(r.page, std::move(v)); }
        else { Value v = host.external(r.call); std::lock_guard g(area->mutex); area->document.answer(r, std::move(v)); }
    }
}

Value controlValue(Host& host, const Control& k) {
    if (k.variable.empty() || k.type == 1) return {};
    if (k.type == 5) { auto v = host.readArray(k.variable, 0, 1); return v.items.empty() ? Value{} : Value::ofText(textOf(v.items[0])); }
    auto v = host.readVariable(k.variable);
    if (!v) return {};
    if (k.type != 4) return Value::of(v.value.number != 0);
    auto item = v.value.number >= 1 ? host.readArray(k.variable, std::int32_t(v.value.number), 1) : ArrayValue{};      // the selected element
    return item.items.empty() ? Value{} : Value::ofText(textOf(item.items[0]));
}

// Writes a value where the cell gets it from: a variable, a field, an element of an array.
void assign(Host& host, const AreaPtr& area, std::unique_lock<std::mutex>& lock, Pos p, Value v) {
    Document& doc = area->document;
    if (!doc.valid(p)) fail(p.col < 1 || p.col > doc.sheet().columns ? Err::column : Err::row);
    auto outside = [&](auto fn) { lock.unlock(); Err e; try { e = fn(); } catch (...) { lock.lock(); throw; } lock.lock(); return e; };
    if (doc.sheet().dynamic.contains(p)) {
        DynamicColumn c = doc.sheet().dynamic.columns[std::size_t(p.col - 1)];
        std::int32_t master = doc.sheet().dynamic.master;
        if (c.kind == DynamicColumn::Kind::calculated) fail(Err::linkedArea);
        check(outside([&] { return c.kind == DynamicColumn::Kind::array ? host.writeArray(c.variable, p.row, v) : host.writeSelection(master, p.row, {c.table, c.field}, v); }));
        doc.setDynamicValue(p, std::move(v));
        return;
    }
    const Cell* c = doc.cell(p);
    if (c && c->extra && c->extra->link.kind != Link::Kind::none) {
        Link l = c->extra->link;
        Value back = v;
        check(outside([&] {
            if (l.kind == Link::Kind::variable) { Err e = host.writeVariable(l.variable, v); if (e == Err::ok) if (auto r = host.readVariable(l.variable)) back = r.value; return e; }
            Err e = host.writeField({l.table, l.field}, v);
            if (e == Err::ok) if (auto r = host.readField({l.table, l.field})) back = r.value;
            return e;
        }));
        doc.setLinkedValue(p, std::move(back));
        return;
    }
    check(doc.setValue(p, std::move(v)));
}

static const std::vector<Handler>& handlers() {
    static const auto t = [] {
        std::vector<Handler> v(commandTable().size() + 2, nullptr);
        for (auto list : {areaHandlers(), cellHandlers(), dataHandlers(), fileHandlers()})
            for (const Command& e : list) { const CommandInfo* c = findCommand(e.name); if (c) v[std::size_t(c->selector)] = e.run; }
        return v;
    }();
    return t;
}
}  // namespace detail
using namespace detail;

bool settle(Host& host, const AreaPtr& area) {
    for (int round = 0; round < 50; ++round) {
        std::vector<Request> requests;
        Dynamic d;
        { std::lock_guard g(area->mutex); requests = area->document.takeRequests(); if (requests.empty()) return true; d = area->document.sheet().dynamic; }
        answer(host, area, std::move(requests), d, area->id);
        if (round) return false;                                                       // the next drawing asks for the rest
    }
    return false;
}

static std::int32_t dynamicRows(Host& host, const Dynamic& d, Err& e) {
    if (d.columns.empty()) return 0;
    if (d.columns[0].kind != DynamicColumn::Kind::array) return std::max(0, host.selectionSize(d.master));
    std::int32_t n = -1;
    for (const DynamicColumn& c : d.columns) { std::int32_t k = host.arraySize(c.variable); if (k < 0) { e = Err::arrayName; continue; } if (n >= 0 && k != n) e = Err::linkedCounts; n = n < 0 ? k : std::min(n, k); }
    return std::max(0, n);
}
void refreshLinks(Host& host, const AreaPtr& area) {
    std::vector<std::pair<Pos, Extra>> links;
    std::vector<std::pair<std::size_t, FloatingPicture>> pictures;
    Dynamic d;
    bool forbidden, blocked;
    {
        std::lock_guard g(area->mutex);
        const Document& doc = area->document;
        const Sheet& s = doc.sheet();
        forbidden = doc.forbidden;
        blocked = doc.blocked();
        s.grid.each(doc.all(), [&](Pos p, const Cell& c) {
            if (!c.extra || (c.extra->link.kind == Link::Kind::none && !c.extra->control.type)) return;
            if (blocked && (c.extra->link.kind == Link::Kind::field || !doc.allowsVariable(c.extra->control.type ? c.extra->control.variable : c.extra->link.variable))) return;
            links.push_back({p, *c.extra});
        });
        for (std::size_t i = 0; i < s.pictures.size(); ++i) if (s.pictures[i].table || !s.pictures[i].expression.empty()) pictures.push_back({i, s.pictures[i]});
        d = s.dynamic;
    }
    for (const auto& [p, x] : links) {
        const Link& l = x.link;
        Result<Value> v;
        if (x.control.type) v.value = controlValue(host, x.control);
        else v = l.kind == Link::Kind::variable ? host.readVariable(l.variable) : host.readField({l.table, l.field});
        std::lock_guard g(area->mutex);
        if (v) area->document.setLinkedValue(p, std::move(v.value));
        else if (v.error == Err::noRecord) area->document.setLinkedValue(p, {});
    }
    if (blocked) return;
    for (const auto& [i, p] : pictures) {
        Value v;
        if (p.table) { auto r = host.readField({p.table, p.field}); if (!r) continue; v = r.value; }
        else if (!forbidden) { ExternalCall c; c.kind = ExternalCall::Kind::evaluate; c.name = p.expression; v = host.external(c); }
        std::lock_guard g(area->mutex);
        if (i < area->document.sheet().pictures.size() && v.picture()) {
            bool was = area->document.modified;
            FloatingPicture& f = area->document.edit().pictures[i];
            if (!f.picture || f.picture->bytes != v.picture()->bytes) { f.picture = v.picture(); if (f.width <= 0) f.width = f.picture->width; if (f.height <= 0) f.height = f.picture->height; ++area->changes; }
            area->document.modified = was;
        }
    }
    if (d.active()) {
        Err e = Err::ok;
        std::int32_t n = dynamicRows(host, d, e);
        std::lock_guard g(area->mutex);
        if (area->document.sheet().dynamic == d) {
            bool was = area->document.modified;
            if (n > area->document.sheet().rows) area->document.resize(area->document.sheet().columns, std::min(n, kMaxRows));       // the sheet grows with the records
            d.rows = std::min(n, area->document.sheet().rows);
            area->document.setDynamic(d);
            area->document.modified = was;
        }
    }
}

// ---- events and errors -------------------------------------------------------------------------------------------------------------------

bool fire(Host& host, const AreaPtr& area, const EventInfo& e) {
    std::string method;
    {
        std::lock_guard g(area->mutex);
        auto i = area->eventMethods.find(e.code);
        if (i == area->eventMethods.end() || i->second.empty() || !area->inEvent.insert(e.code).second) return false;
        method = i->second;
    }
    Value result;
    try { host.callMethod(method, {{area->id}, {e.code}, {e.modifiers}, {e.column}, {e.row}, {e.key}}, &result); } catch (...) {}
    std::lock_guard g(area->mutex);
    area->inEvent.erase(e.code);
    return (result.kind == Value::Kind::boolean || result.kind == Value::Kind::number) && result.number != 0;
}
void reportError(Host& host, const AreaPtr& area, Err e, const std::string& text) {
    std::string message = text.empty() ? errorMessage(e) : text;
    AreaId id = 0;
    if (area) { std::lock_guard g(area->mutex); area->lastError = e; area->lastErrorText = message; id = area->id; }
    auto d = Registry::shared().get(0);
    if (d != area) { std::lock_guard g(d->mutex); d->lastError = e; d->lastErrorText = message; }
    if (e == Err::ok) return;
    static thread_local bool inside = false;
    if (std::string m = errorMethod(); !m.empty() && !inside) {
        inside = true;
        try { host.callMethod(m, {{id}, {std::int32_t(e)}, {message}}); } catch (...) {}
        inside = false;
    }
}

namespace detail {
Err announce(Host& host, const AreaPtr& area, Pos before, const Selection& chosen, std::int32_t modifiers) {
    Pos now;
    Selection s;
    { std::lock_guard g(area->mutex); now = area->current; s = area->selection; }
    if (!(now == before) && fire(host, area, {event::activeCellChanged, modifiers, now.col, now.row, 0})) {
        std::lock_guard g(area->mutex);
        if (area->current == now) { area->current = before; area->selection = chosen; ++area->changes; }
        return Err::cancelled;
    }
    if (s == chosen) return Err::ok;
    EventInfo e{event::selectionChanged, modifiers, 0, 0, 0};
    if (s.ranges().size() == 1) {
        Range x = s.ranges()[0];
        std::lock_guard g(area->mutex);
        const Sheet& t = area->document.sheet();
        if (x.single()) { e.column = x.left; e.row = x.top; }
        else if (x.left == x.right && x.bottom - x.top + 1 == t.rows) e.column = x.left;
        else if (x.top == x.bottom && x.right - x.left + 1 == t.columns) e.row = x.top;
    }
    if (!fire(host, area, e)) return Err::ok;
    std::lock_guard g(area->mutex);
    if (area->selection == s) { area->selection = chosen; ++area->changes; }
    return Err::cancelled;
}

std::string textOf(const Value& v) {
    switch (v.kind) {
        case Value::Kind::number: return generalNumber(v.number);
        case Value::Kind::boolean: return v.number != 0 ? "True" : "False";
        case Value::Kind::date: return v.number == kNullDate ? "" : formatDateTime(v.number, 0, true, false, 4);
        case Value::Kind::time: return formatDateTime(0, v.number, false, true, 17);
        case Value::Kind::dateTime: { double d = std::floor(v.number / 86400); return formatDateTime(d, 0, true, false, 4) + " " + formatDateTime(0, v.number - d * 86400, false, true, 17); }
        case Value::Kind::error: return errorText(v.error);
        case Value::Kind::text: return v.text();
        default: return "";
    }
}
Value typed(const std::string& text) {
    if (text.empty()) return {};
    if (text[0] == '\'' && text.size() > 1) return Value::ofText(text.substr(1));
    Typed t = recognise(text);
    switch (t.kind) {
        case Typed::number: return Value::of(t.value);
        case Typed::date: return Value::ofDate(t.value);
        case Typed::time: return Value::ofTime(t.value);
        case Typed::dateTime: return Value::ofDateTime(t.value);
        case Typed::boolean: return Value::ofBool(t.value != 0);
        default: return Value::ofText(text);
    }
}
Value convert(const Value& v, ArrayValue::Type t) {
    using T = ArrayValue::Type;
    using K = Value::Kind;
    Value x = v;
    if (v.kind == K::text && t != T::text && t != T::picture) x = typed(v.text());
    bool numeric = x.kind == K::number || x.kind == K::boolean || x.kind == K::time;
    double day = std::floor(x.number / 86400);
    switch (t) {
        case T::integer: return Value::of(numeric ? std::round(x.number) : 0);
        case T::real: return Value::of(numeric ? x.number : 0);
        case T::boolean: return Value::ofBool(numeric && x.number != 0);
        case T::date: return Value::ofDate(x.kind == K::date ? x.number : x.kind == K::dateTime ? day : kNullDate);
        case T::time: return Value::ofTime(x.kind == K::dateTime ? x.number - day * 86400 : numeric ? x.number : 0);
        case T::picture: return x.kind == K::picture ? x : Value::ofPicture(nullptr);
        case T::text: return Value::ofText(textOf(v));
        default: return x;
    }
}
Value convert(const Value& v, FieldInfo::Type t) {
    using T = FieldInfo::Type;
    using A = ArrayValue::Type;
    switch (t) {
        case T::text: return convert(v, A::text);
        case T::number: return convert(v, A::real);
        case T::date: return convert(v, A::date);
        case T::time: return convert(v, A::time);
        case T::boolean: return convert(v, A::boolean);
        case T::picture: return convert(v, A::picture);
        default: return v;
    }
}
}  // namespace detail

CallResult call(Host& host, int selector, std::span<const Arg> args) {
    CallResult r;
    const auto& table = handlers();
    if (selector < 2 || std::size_t(selector) >= table.size()) { r.error = Err::invalidCommand; return r; }
    const CommandInfo& info = commandTable()[std::size_t(selector - 2)];
    bool query = selector == 20;                                                      // PV GET LAST ERROR changes nothing
    std::string text;
    AreaPtr area;
    Pos before;
    Selection chosen;
    {
        Ctx c{host, info, args, r, {}, {}};
        auto first = !args.empty() && !info.parameters.empty() && std::string_view(info.parameters[0].name) == "area" ? Registry::shared().get(c.i(0)) : nullptr;
        if (first && first->id) { std::lock_guard g(first->mutex); before = first->current; chosen = first->selection; }
        try {
            if (!table[std::size_t(selector)]) fail(Err::unavailable);
            table[std::size_t(selector)](c);
        } catch (const Fail& f) {
            r.error = f.code;
            text = f.text;
        } catch (const std::bad_alloc&) {
            r.error = Err::memory;
        } catch (const std::exception& e) {
            r.error = Err::unknown;
            text = e.what();
        }
        area = c.area ? c.area : first;
    }
    if (r.error != Err::ok) {
        r.outputs.clear();
        r.result = {};
        for (std::size_t i = 0; i < info.parameters.size(); ++i) if (info.parameters[i].dir == Dir::out) {
            switch (info.parameters[i].kind) {
                case Kind::integer: r.outputs.emplace_back(int(i), Arg{std::int32_t(0)}); break;
                case Kind::text: r.outputs.emplace_back(int(i), Arg{std::string()}); break;
                case Kind::date: r.outputs.emplace_back(int(i), Arg{Value::ofDate(kNullDate)}); break;
                case Kind::time: r.outputs.emplace_back(int(i), Arg{Value::ofTime(0)}); break;
                default: break;
            }
        }
    }
    if (std::holds_alternative<std::monostate>(r.result.v)) switch (info.returns) {
        case Kind::integer: r.result = {std::int32_t(0)}; break;
        case Kind::text: r.result = {std::string()}; break;
        case Kind::real: r.result = {0.0}; break;
        case Kind::date: r.result = {Value::ofDate(kNullDate)}; break;
        case Kind::time: r.result = {Value::ofTime(0)}; break;
        case Kind::blob: r.result = {Bytes{}}; break;
        case Kind::picture: r.result = {Value{}}; break;
        default: break;
    }
    if (query) return r;
    // A command that moves the current cell or the selection fires the same events as the user.
    if (area && area->id && r.error == Err::ok && info.returns == Kind::none) {
        if (before.col) announce(host, area, before, chosen, 0);
        host.redraw(*area);
    }
    reportError(host, area && Registry::shared().get(area->id) == area ? area : nullptr, r.error, text);
    return r;
}

}  // namespace pv
