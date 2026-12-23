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

}  // namespace detail
using namespace detail;

// ---- values outside the sheet: variables, arrays, fields, records --------------------------------------------------------

namespace {
using W = OutsideWrite;
// The primary key as a text that tells records apart. Empty: the table has none.
std::string keyText(const Value& v) { return v.empty() ? "" : std::to_string(int(v.kind)) + ":" + textOf(v); }
std::string currentKey(Host& host, std::int32_t table) {
    FieldRef k = host.primaryKey(table);
    if (!k.field) return "";
    auto v = host.readField(k);
    return v ? keyText(v.value) : "";
}
// The record in a row of the selection and, for a column of another table, the record related to it.
std::string rowKey(Host& host, const W& w, std::int32_t row) {
    std::vector<FieldRef> k{host.primaryKey(w.master)};
    if (w.table != w.master) k.push_back(host.primaryKey(w.table));
    for (const FieldRef& f : k) if (!f.field) return "";
    auto v = host.readSelection(w.master, k, row, 1);
    std::string s;
    if (v) for (const auto& c : v.value) { std::string t = c.empty() ? "" : keyText(c[0]); if (t.empty()) return ""; s += t + "\x1f"; }
    return s;
}
std::int32_t findRow(Host& host, const W& w) {
    std::int32_t n = host.selectionSize(w.master);
    if (w.row <= n && rowKey(host, w, w.row) == w.key) return w.row;
    FieldRef k = host.primaryKey(w.master);
    for (std::int32_t first = 1; k.field && first <= n; first += 10000) {
        auto v = host.readSelection(w.master, {k}, first, 10000);
        if (!v || v.value.empty()) return 0;
        for (std::size_t i = 0; i < v.value[0].size(); ++i) if (w.key.rfind(keyText(v.value[0][i]) + "\x1f", 0) == 0 && rowKey(host, w, first + std::int32_t(i)) == w.key) return first + std::int32_t(i);
    }
    return 0;
}
Result<Value> readOutside(Host& host, const W& w) {
    switch (w.kind) {
        case W::Kind::variable: return host.readVariable(w.name);
        case W::Kind::field: return host.readField({w.table, w.field});
        case W::Kind::item: { auto a = host.readArray(w.name, w.row, 1); if (a.items.empty()) return {{}, Err::arrayName}; return {a.items[0], Err::ok}; }
        case W::Kind::record: { auto v = host.readSelection(w.master, {{w.table, w.field}}, w.row, 1); if (!v) return {{}, v.error}; if (v.value.empty() || v.value[0].empty()) return {{}, Err::noSelection}; return {v.value[0][0], Err::ok}; }
    }
    return {{}, Err::unknown};
}
Err writeOutside(Host& host, const W& w, const Value& v) {
    switch (w.kind) {
        case W::Kind::variable: return host.writeVariable(w.name, v);
        case W::Kind::field: return host.writeField({w.table, w.field}, v);
        case W::Kind::item: return host.writeArray(w.name, w.row, v);
        case W::Kind::record: return host.writeSelection(w.master, w.row, {w.table, w.field}, v);
    }
    return Err::unknown;
}
// One write for each target, from the first value to the last.
std::vector<W> merged(const std::vector<W>& list) {
    std::vector<W> out;
    std::map<std::string, std::size_t> seen;
    for (const W& w : list) {
        bool isRecord = w.kind == W::Kind::field || w.kind == W::Kind::record;
        std::string id = std::to_string(int(w.kind)) + "/" + lower(w.name) + "/" + std::to_string(w.table) + "/" + std::to_string(w.field) + "/" + (isRecord && !w.key.empty() ? w.key : std::to_string(w.row) + "?");
        auto [i, isNew] = seen.try_emplace(id, out.size());
        if (isNew) out.push_back(w); else { out[i->second].after = w.after; out[i->second].lost |= w.lost; }
    }
    return out;
}
}  // namespace

Err detail::writeNoted(Host& host, OutsideWrite& w, const Value& v) {
    if (w.kind == W::Kind::field) w.key = currentKey(host, w.table);
    if (w.kind == W::Kind::record) w.key = rowKey(host, w, w.row);
    if (auto r = readOutside(host, w)) w.before = r.value;
    if (Err e = writeOutside(host, w, v); e != Err::ok) return e;
    auto r = readOutside(host, w);                                                      // 4D converts: what it holds now is what undo expects
    w.after = r ? r.value : v;
    return Err::ok;
}
bool takeBack(Host& host, const AreaPtr& area) {
    std::vector<W> list;
    {
        std::lock_guard g(area->mutex);
        std::uint64_t version = area->document.version();
        list = area->document.rollback();
        ++area->changes;
        if (area->document.version() == version) return false;
    }
    for (const W& w : merged(list)) writeOutside(host, w, w.before);
    if (!list.empty()) refreshLinks(host, area);
    host.redraw(*area);
    return true;
}
// All of a step or nothing: first every value is checked, then written.
Err undoStep(Host& host, const AreaPtr& area, bool redo) {
    std::vector<W> list;
    bool linked;
    {
        std::lock_guard g(area->mutex);
        Document& d = area->document;
        if (!(redo ? d.canRedo() : d.canUndo())) return Err::ok;
        list = merged(redo ? d.redoWrites() : d.undoWrites());
        if (!list.empty() && d.blocked()) return Err::untrusted;
    }
    auto refuse = [&](const W& w, Err e) { std::lock_guard g(area->mutex); area->lastError = e; area->lastErrorText = "(" + cellName(w.at) + ")"; return e; };
    for (W& w : list) {
        if (redo) std::swap(w.before, w.after);
        bool isRecord = w.kind == W::Kind::field || w.kind == W::Kind::record;
        if (w.lost || (isRecord && w.key.empty())) return refuse(w, Err::changedElsewhere);
        if (w.kind == W::Kind::field && currentKey(host, w.table) != w.key) return refuse(w, Err::changedElsewhere);
        if (w.kind == W::Kind::record && !(w.row = findRow(host, w))) return refuse(w, Err::changedElsewhere);
        auto now = readOutside(host, w);
        if (!now || !(now.value == w.after)) return refuse(w, Err::changedElsewhere);
    }
    for (std::size_t i = 0; i < list.size(); ++i) if (Err e = writeOutside(host, list[i], list[i].before); e != Err::ok) {
        for (std::size_t k = i; k--;) writeOutside(host, list[k], list[k].after);
        return refuse(list[i], e);
    }
    {
        std::lock_guard g(area->mutex);
        area->undo(redo);
        ++area->changes;
        const Sheet& s = area->document.sheet();
        linked = s.dynamic.active();
        if (!linked) s.grid.each(area->document.all(), [&](Pos, const Cell& c) { linked |= c.extra && (c.extra->link.kind != Link::Kind::none || c.extra->control.type); });
    }
    if (linked) refreshLinks(host, area);                                               // the copy of the sheet holds what they were then
    host.redraw(*area);
    return Err::ok;
}

namespace detail {
// Writes a value where the cell gets it from: a variable, a field, an element of an array. The step that was begun remembers it.
void assign(Host& host, const AreaPtr& area, std::unique_lock<std::mutex>& lock, Pos p, Value v) {
    Document& doc = area->document;
    if (!doc.valid(p)) fail(p.col < 1 || p.col > doc.sheet().columns ? Err::column : Err::row);
    auto outside = [&](W& w) {
        bool noted = doc.keepsSteps();
        lock.unlock();
        Err e;
        try { e = noted ? writeNoted(host, w, v) : writeOutside(host, w, v); if (e == Err::ok && !noted) { auto r = w.kind == W::Kind::variable || w.kind == W::Kind::field ? readOutside(host, w) : Result<Value>{v, Err::ok}; w.after = r ? r.value : v; } } catch (...) { lock.lock(); throw; }
        lock.lock();
        check(e);
        if (noted) doc.wrote(w);
    };
    W w;
    w.at = p;
    if (doc.sheet().dynamic.contains(p)) {
        const DynamicColumn& c = doc.sheet().dynamic.columns[std::size_t(p.col - 1)];
        if (c.kind == DynamicColumn::Kind::calculated) fail(Err::linkedArea);
        w.kind = c.kind == DynamicColumn::Kind::array ? W::Kind::item : W::Kind::record;
        w.name = c.variable; w.table = c.table; w.field = c.field; w.master = doc.sheet().dynamic.master; w.row = p.row;
        outside(w);
        doc.setDynamicValue(p, std::move(w.after));
        return;
    }
    const Cell* c = doc.cell(p);
    if (c && c->extra && c->extra->link.kind != Link::Kind::none) {
        const Link& l = c->extra->link;
        w.kind = l.kind == Link::Kind::variable ? W::Kind::variable : W::Kind::field;
        w.name = l.variable; w.table = l.table; w.field = l.field;
        outside(w);
        doc.setLinkedValue(p, std::move(w.after));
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
