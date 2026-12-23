// What the user does: entry, selection, clipboard, sort, drop. Events are fired and undo steps made here.
#include "Internal.h"
#include <cmath>

namespace pv {
using namespace detail;

namespace {
template <class F> Err change(Host& host, const AreaPtr& area, const char* label, F fn) {
    {
        std::lock_guard g(area->mutex);
        area->document.begin(label);
        if (Err e = fn(*area); e != Err::ok) { area->document.rollback(); return e; }
        ++area->changes;
    }
    host.redraw(*area);
    return Err::ok;
}
}  // namespace
// Cell value changed. True takes the change back.
Err detail::changed(Host& host, const AreaPtr& area, std::int32_t column, std::int32_t row, std::int32_t code) {
    std::uint64_t version;
    { std::lock_guard g(area->mutex); version = area->document.version(); }
    if (fire(host, area, {code, 0, column, row, 0})) {
        bool same;
        { std::lock_guard g(area->mutex); same = area->document.version() == version; ++area->changes; }
        if (same) takeBack(host, area);
        return Err::cancelled;
    }
    std::lock_guard g(area->mutex);
    if (!area->document.allowUndo) area->document.clearUndo();
    return Err::ok;
}
namespace {
Pos only(const std::vector<Range>& v) { return v.size() == 1 && v[0].single() ? Pos{v[0].left, v[0].top} : Pos{}; }

TextOptions textOptions(const Area& a) {
    TextOptions o;
    o.record = std::string(1, char(a.get(area::recordTag)));
    o.field = std::string(1, char(a.get(area::fieldTag)));
    if (a.get(area::fieldWrapper)) o.wrapper = std::string(1, char(a.get(area::fieldWrapper)));
    o.hidden = a.get(area::copyHidden) != 0;
    return o;
}
Clip clipOf(Area& a, const std::vector<Range>& list) {
    Range b = list[0];
    for (const Range& r : list) b = {std::min(b.left, r.left), std::min(b.top, r.top), std::max(b.right, r.right), std::max(b.bottom, r.bottom)};
    Clip k = a.document.copy(b);
    auto inside = [&](Pos p) { return std::any_of(list.begin(), list.end(), [&](const Range& r) { return r.contains(p); }); };
    auto at = [&](Pos q) { return Pos{b.left + q.col - 1, b.top + q.row - 1}; };
    bool hidden = a.get(area::copyHidden) != 0;
    if (list.size() > 1 || !hidden) {
        auto drop = [&](Pos q) { Pos p = at(q); return !inside(p) || (!hidden && (!a.document.columnWidth(p.col) || !a.document.rowHeight(p.row))); };
        std::erase_if(k.cells, [&](const auto& x) { return drop(x.first); });
        std::erase_if(k.styles, [&](const auto& x) { return drop(x.first); });
        if (list.size() > 1) std::erase_if(k.borders, [&](const auto& x) { return !inside(at(x.first)); });
    }
    return k;
}
std::mutex ownMutex;
std::string own;                                                                          // hash of the cells this process put on the clipboard
void remember(const Bytes& b) { std::lock_guard g(ownMutex); own = sha256(b); }
bool isOwn(const Bytes& b) { std::lock_guard g(ownMutex); return own == sha256(b); }
// Cells of another program cannot call 4D: their formulas become values.
void disarm(Clip& k) {
    for (auto& [p, c] : k.cells) {
        c.extra = nullptr;
        if (!c.formula) continue;
        bool calls = false;
        visitRefs(c.formula->root, [&](const Node& n) { calls |= n.op == Op::external || n.op == Op::field || n.op == Op::name || (n.op == Op::function && std::string_view("Eval4D") == (functions()[std::size_t(n.number)].view ? functions()[std::size_t(n.number)].view : "")); });
        if (calls) c.formula = nullptr;
    }
}
}  // namespace
Bytes detail::selectionBlob(Area& a) { return writeClip(clipOf(a, a.targets())); }
void detail::trustClip(const Bytes& b, Clip& k) { if (!isOwn(b)) disarm(k); }

// ---- current cell and selection --------------------------------------------------------------------------------------------

Err goTo(Host& host, const AreaPtr& area, Pos p, std::int32_t modifiers, bool select) {
    if (Err e = validateEntry(host, area); e != Err::ok) return e;
    Pos before;
    Selection chosen;
    {
        std::lock_guard g(area->mutex);
        before = area->current;
        chosen = area->selection;
        area->setCurrent(p, select);
        if (!select && !area->get(area::selectNull) && area->selection.empty()) area->setCurrent(p);
        area->reveal(area->current);
    }
    Err e = announce(host, area, before, chosen, modifiers);
    host.redraw(*area);
    return e == Err::cancelled ? Err::ok : e;
}
Err changeSelection(Host& host, const AreaPtr& area, const Selection& s, std::int32_t modifiers) {
    Pos before;
    Selection chosen;
    {
        std::lock_guard g(area->mutex);
        if (!area->get(area::selectMode) || area->selection == s) return Err::ok;
        before = area->current;
        chosen = area->selection;
        area->selection = s;
        ++area->changes;
    }
    announce(host, area, before, chosen, modifiers);
    host.redraw(*area);
    return Err::ok;
}

// ---- entry -------------------------------------------------------------------------------------------------------------------------

bool beginEntry(Host&, const AreaPtr& area, const std::u16string* replacing, bool bar) {
    std::lock_guard g(area->mutex);
    Document& d = area->document;
    Pos p = area->current;
    if (!area->enterable || d.locked(p)) return false;
    if (const Cell* c = d.cell(p); c && c->extra && c->extra->control.type) return false;
    if (d.sheet().dynamic.contains(p) && d.sheet().dynamic.columns[std::size_t(p.col - 1)].kind == DynamicColumn::Kind::calculated) return false;
    Entry e;
    e.at = p;
    e.text = replacing ? *replacing : toUtf16(d.editText(p));
    e.anchor = e.caret = std::int32_t(e.text.size());
    e.bar = bar;
    area->entry = e;
    ++area->changes;
    return true;
}
void cancelEntry(const AreaPtr& area) { std::lock_guard g(area->mutex); area->entry.reset(); ++area->changes; }
Err validateEntry(Host& host, const AreaPtr& area) {
    std::optional<Entry> e;
    std::string before;
    {
        std::lock_guard g(area->mutex);
        if (!area->entry) return Err::ok;
        e = std::move(area->entry);
        area->entry.reset();
        before = area->document.editText(e->at);
    }
    std::string text = toUtf8(e->text);
    if (text == before) { host.redraw(*area); return Err::ok; }
    Err r = enterText(host, area, e->at, text);
    if (r != Err::ok && r != Err::cancelled) { std::lock_guard g(area->mutex); if (!area->entry) area->entry = e; ++area->changes; return r; }
    return Err::ok;
}
Err enterText(Host& host, const AreaPtr& area, Pos p, const std::string& text) {
    Link link;
    std::optional<DynamicColumn> column;
    {
        std::lock_guard g(area->mutex);
        Document& d = area->document;
        if (!d.valid(p)) return Err::range;
        if (d.locked(p)) return Err::locked;
        if (d.sheet().dynamic.contains(p)) column = d.sheet().dynamic.columns[std::size_t(p.col - 1)];
        else if (const Cell* c = d.cell(p); c && c->extra) link = c->extra->link;
        if ((column || link.kind != Link::Kind::none) && d.blocked()) return Err::untrusted;
    }
    bool toLink = link.kind != Link::Kind::none && (text.empty() || text[0] != '=');               // a formula replaces the link
    if (!column && !toLink) {
        if (Err e = change(host, area, "undo.entry", [&](Area& a) { return a.document.setText(p, text); }); e != Err::ok) return e;
        return changed(host, area, p.col, p.row);
    }
    // The variable or the field decides on the type: 007 stays a text in a text field.
    bool isText = false;
    Value old;
    if (column) {
        if (column->kind == DynamicColumn::Kind::field) isText = host.fieldInfo({column->table, column->field}).value.type == FieldInfo::Type::text;
        else isText = host.readArray(column->variable, p.row, 1).type == ArrayValue::Type::text;
    } else if (link.kind == Link::Kind::field) isText = host.fieldInfo({link.table, link.field}).value.type == FieldInfo::Type::text;
    else isText = host.readVariable(link.variable).value.kind == Value::Kind::text;
    try {
        std::unique_lock lock(area->mutex);
        old = area->document.value(p);
        area->document.begin("undo.entry");
        assign(host, area, lock, p, isText ? Value::ofText(text) : typed(text));
        ++area->changes;
    } catch (const Fail& f) { std::lock_guard g(area->mutex); area->document.abandon(); return f.code; }
    if (toLink && fire(host, area, {event::cellValueChanged, 0, p.col, p.row, 0})) {
        // the method has changed something: its step comes after ours
        if (!takeBack(host, area)) try { std::unique_lock lock(area->mutex); assign(host, area, lock, p, old); } catch (const Fail&) {}
        host.redraw(*area);
        return Err::cancelled;
    }
    { std::lock_guard g(area->mutex); if (!area->document.allowUndo) area->document.clearUndo(); }
    host.redraw(*area);
    return Err::ok;
}
Err pressControl(Host& host, const AreaPtr& area, Pos p, std::int32_t item, const std::string* text) {
    Control k;
    AreaId id;
    {
        std::lock_guard g(area->mutex);
        const Cell* c = area->document.cell(p);
        if (!c || !c->extra || !c->extra->control.type) return Err::ok;
        if (area->document.locked(p) || !area->enterable) return Err::locked;
        k = c->extra->control;
        if (!area->document.allowsVariable(k.variable) || !area->document.allowsMethod(k.method)) return Err::untrusted;
        id = area->id;
    }
    Err e = Err::ok;
    // One step. The button makes none: its method decides.
    auto write = [&](const Value& v) {
        OutsideWrite w;
        w.at = p;
        w.kind = k.type == 5 ? OutsideWrite::Kind::item : OutsideWrite::Kind::variable;
        w.name = k.variable;
        e = writeNoted(host, w, v);
        if (e != Err::ok || w.before == w.after) return;
        std::lock_guard g(area->mutex);
        area->document.begin("undo.control");
        area->document.wrote(std::move(w));
        if (!area->document.allowUndo) area->document.clearUndo();
    };
    if (!k.variable.empty()) switch (k.type) {
        case 1: host.writeVariable(k.variable, Value::of(1)); break;                       // the button's variable is 1 during the method
        case 2: write(Value::of(1)); break;
        case 3: { auto v = host.readVariable(k.variable); if (v) write(Value::of(v.value.number == 0)); else e = v.error; break; }
        case 4: if (item > 0) write(Value::of(item)); break;
        case 5: if (text) write(Value::ofText(*text)); break;
    }
    if (e != Err::ok) return e;
    if (!k.method.empty() && !host.callMethod(k.method, {{id}, {p.col}, {p.row}, {Pointer{k.variable, 0, 0}}})) e = Err::noMethod;
    if (k.type == 1 && !k.variable.empty()) host.writeVariable(k.variable, Value::of(0));
    refreshLinks(host, area);
    { std::lock_guard g(area->mutex); ++area->changes; }
    host.redraw(*area);
    return e;
}

// ---- appearance ------------------------------------------------------------------------------------------------------------------------

Err applyProperties(Host& host, const AreaPtr& area, const std::vector<std::pair<std::int32_t, std::int32_t>>& list) {
    return change(host, area, "undo.format", [&](Area& a) {
        for (const Range& r : a.targets()) for (const auto& [p, v] : list) if (Err e = a.document.setProperty(r, p, v); e != Err::ok) return e;
        a.repeatProperties = list;
        a.repeatCommand = 0;
        return Err::ok;
    });
}
Err applyBorders(Host& host, const AreaPtr& area, const BorderFrame& f) { return change(host, area, "undo.borders", [&](Area& a) { for (const Range& r : a.targets()) a.document.setBorders(r, f); return Err::ok; }); }
Err autoSize(Host& host, const AreaPtr& area, bool isRows, std::int32_t first, std::int32_t last) {
    if (!renderer()) return Err::unavailable;
    return change(host, area, "undo.size", [&](Area& a) {
        Document& d = a.document;
        Range u = d.used();
        std::int32_t most = isRows ? d.sheet().rows : d.sheet().columns;
        if (first < 1 || last > most || first > last) return isRows ? Err::row : Err::column;
        std::map<std::int32_t, double> size;
        Range r = isRows ? Range{1, first, std::max(1, u.right), std::min(last, u.bottom)} : Range{first, 1, std::min(last, u.right), std::max(1, u.bottom)};
        std::vector<Pos> cells;
        d.sheet().grid.each(r, [&](Pos p, const Cell& c) { if (c.content()) cells.push_back(p); });
        if (d.sheet().dynamic.active()) { std::int32_t from = isRows ? r.top : std::max(1, d.rowAt(a.rows[0].scroll)); for (std::int32_t y = from; y <= std::min({r.bottom, d.sheet().dynamic.rows, from + 199}); ++y) for (std::int32_t x = r.left; x <= std::min(r.right, std::int32_t(d.sheet().dynamic.columns.size())); ++x) if (d.ready({x, y})) cells.push_back({x, y}); }
        for (Pos p : cells) {
            Style s = d.style(p);
            Value v = d.value(p);
            const Cell* c = d.cell(p);
            std::string text = c && c->extra && c->extra->control.type ? c->extra->control.title : d.displayValue(v, s);
            double w = s.get(prop::wrap) && isRows ? std::max(1, d.columnWidth(p.col) - 6) : 0;
            double n = 0;
            if (auto k = v.picture()) n = isRows ? k->height : k->width;
            else if (!text.empty()) n = isRows ? renderer()->textHeight(text, s, d, w) + 3 : renderer()->textWidth(text, s, d) + 8 + (c && c->extra && c->extra->control.type ? 20 : 0);
            double& best = size[isRows ? p.row : p.col];
            best = std::max(best, n);
        }
        std::int32_t from = first;                                                         // the empty ones get the default size
        for (const auto& [i, n] : size) { if (i > from) d.setSize(isRows, from, i - 1, -1); d.setSize(isRows, i, i, n > 0 ? std::int32_t(std::clamp(std::ceil(n), 8.0, 4000.0)) : -1); from = i + 1; }
        if (from <= last) d.setSize(isRows, from, last, -1);
        return Err::ok;
    });
}

// ---- clipboard ------------------------------------------------------------------------------------------------------------------------------

std::vector<Range> clipped(const Area& a, const std::vector<Range>& list) {
    Range u = a.document.used(false);
    if (!u.left) u = {1, 1, 1, 1};
    std::vector<Range> v;
    for (const Range& r : list) if (r.left <= u.right && r.top <= u.bottom) v.push_back({r.left, r.top, std::min(r.right, u.right), std::min(r.bottom, u.bottom)});
    return v;
}
Err copyCells(Host& host, const AreaPtr& area, bool cut, int parts) {
    Host::Clipboard k;
    std::vector<Range> list;
    {
        std::lock_guard g(area->mutex);
        list = area->targets();
        for (const Range& r : list) for (std::int32_t y = r.top; y <= std::min(r.bottom, area->document.sheet().dynamic.rows); y += Document::kPage) area->document.ready({r.left, y});
    }
    settle(host, area);
    {
        std::lock_guard g(area->mutex);
        k.cells = writeClip(clipOf(*area, list));
        Range b = area->selection.empty() ? list[0] : area->selection.bounds();
        auto c = clipped(*area, {b});
        Range r = c.empty() ? Range{b.left, b.top, b.left, b.top} : c[0];
        k.text = writeText(area->document, r, textOptions(*area));
        k.html = writeHtml(area->document, r, false);
        if (b.single()) if (Value v = area->document.value({b.left, b.top}); v.picture()) k.picture = v.picture();
    }
    remember(k.cells);
    host.writeClipboard(k);
    if (!cut) return Err::ok;
    if (Err e = change(host, area, "undo.cut", [&](Area& a) { for (const Range& r : list) if (Err x = a.document.clear(r, parts, true); x != Err::ok) return x; return Err::ok; }); e != Err::ok) return e;
    Pos p = only(list);
    return parts & (partValues | partFormulas) ? changed(host, area, p.col, p.row) : Err::ok;
}
Err pasteSpecial(Host& host, const AreaPtr& area, int parts) {
    Host::Clipboard k = host.readClipboard();
    Clip clip;
    bool cells = !k.cells.empty() && readClip(k.cells, clip);
    if (cells && !isOwn(k.cells)) disarm(clip);
    if (!cells && k.text.empty() && !k.picture) return Err::ok;
    Pos single;
    Err e = change(host, area, "undo.paste", [&](Area& a) {
        Document& d = a.document;
        std::vector<Range> to = a.targets();
        Pos at = to.size() == 1 ? Pos{to[0].left, to[0].top} : a.current;
        if (!cells && k.text.empty()) {
            FloatingPicture p;
            p.picture = k.picture;
            p.width = k.picture->width;
            p.height = k.picture->height;
            p.anchor = a.current;
            d.edit().pictures.push_back(p);
            single = {-1, -1};
            return Err::ok;
        }
        std::vector<std::vector<std::string>> rows;
        std::int32_t w, h;
        if (cells) { w = clip.range.right - clip.range.left + 1; h = clip.range.bottom - clip.range.top + 1; }
        else {
            rows = splitText(k.text, textOptions(a));
            if (rows.size() <= 1 && k.text.find('\n') != std::string::npos) { TextOptions o; o.record = k.text.find("\r\n") != std::string::npos ? "\r\n" : "\n"; rows = splitText(k.text, o); }
            h = std::int32_t(std::min<std::size_t>(rows.size(), std::size_t(kMaxRows)));
            w = 1;
            for (const auto& r : rows) w = std::max(w, std::int32_t(r.size()));
        }
        if (at.col + w - 1 > d.sheet().columns || at.row + h - 1 > d.sheet().rows) return Err::outOfRange;
        Range target{at.col, at.row, at.col + w - 1, at.row + h - 1};
        bool tile = to.size() == 1 && to[0].count() > target.count() && (to[0].right - to[0].left + 1) % w == 0 && (to[0].bottom - to[0].top + 1) % h == 0;
        if (tile) target = to[0];
        if (target.count() / (std::int64_t(w) * h) * std::max<std::int64_t>(1, std::int64_t(clip.cells.size() + rows.size())) > 2000000) return Err::tooManyCells;
        if (parts & (partValues | partFormulas)) { bool no = false; d.sheet().grid.each(target, [&](Pos p, const Cell&) { no |= d.locked(p); }); if (no || (target.count() <= 10000 && d.rangeProperty(target, prop::locked))) return Err::locked; }
        for (std::int32_t y = target.top; y + h - 1 <= target.bottom; y += h) for (std::int32_t x = target.left; x + w - 1 <= target.right; x += w) {
            if (cells) { if (Err r = d.paste(clip, {x, y}, parts); r != Err::ok) return r; }
            else for (std::size_t i = 0; i < std::size_t(h); ++i) for (std::size_t j = 0; j < rows[i].size(); ++j) if (Err r = d.setValue({x + std::int32_t(j), y + std::int32_t(i)}, typed(rows[i][j])); r != Err::ok) return r;       // = is a text here
        }
        if (target.single()) single = {target.left, target.top};
        if (a.get(area::selectMode)) a.selection.set(target);
        return Err::ok;
    });
    if (e != Err::ok) return e;
    return parts & (partValues | partFormulas) && single.col >= 0 ? changed(host, area, single.col, single.row) : Err::ok;
}

// ---- find and replace ------------------------------------------------------------------------------------------------------------------------------

namespace {
std::string searched(Document& d, Pos p, bool values) { return values ? d.display(p) : d.formulaText(p); }
// @ stands for any characters; whole compares the entire text.
bool matches(const std::string& raw, const std::string& pattern, bool whole) {
    std::string s = lower(raw), p = lower(pattern);
    if (p.empty()) return false;
    if (p.find('@') == std::string::npos) return whole ? s == p : s.find(p) != std::string::npos;
    std::size_t at = 0, i = 0;
    bool first = true;
    while (true) {
        std::size_t e = p.find('@', i);
        std::string piece = p.substr(i, e == std::string::npos ? std::string::npos : e - i);
        if (first) { if (s.compare(0, piece.size(), piece)) return false; at = piece.size(); }
        else if (e == std::string::npos) return s.size() >= at + piece.size() && s.compare(s.size() - piece.size(), piece.size(), piece) == 0;
        else { std::size_t f = s.find(piece, at); if (f == std::string::npos) return false; at = f + piece.size(); }
        if (e == std::string::npos) return at == s.size();
        first = false;
        i = e + 1;
    }
}
}  // namespace
Pos findCell(Host& host, const AreaPtr& area, const Area::Find& f, Pos from, bool after) {
    std::vector<Pos> list;
    std::int32_t rows, columns, last;
    {
        std::lock_guard g(area->mutex);
        const Sheet& s = area->document.sheet();
        s.grid.each(area->document.all(), [&](Pos p, const Cell& c) { if (f.values ? c.content() : c.formula != nullptr) list.push_back(p); });
        rows = f.values ? s.dynamic.rows : 0;
        columns = std::int32_t(s.dynamic.columns.size());
        last = s.rows;
    }
    auto wanted = [&](Pos p) { return after ? from < p : !(p < from); };
    auto test = [&](Pos p) {
        for (int i = 0; i < 20; ++i) {
            { std::lock_guard g(area->mutex); if (area->document.ready(p)) return matches(searched(area->document, p, f.values), f.text, f.whole) || (f.values && matches(textOf(area->document.value(p)), f.text, f.whole)); }
            settle(host, area);
        }
        return false;
    };
    std::sort(list.begin(), list.end());
    std::size_t k = 0;
    for (std::int32_t y = std::max(1, from.row); y <= std::min(rows, last); ++y) for (std::int32_t x = 1; x <= columns; ++x) {       // the dynamic cells first, with those beside them
        while (k < list.size() && list[k] < Pos{x, y}) { if (wanted(list[k]) && test(list[k])) return list[k]; ++k; }
        if (wanted({x, y}) && test({x, y})) return {x, y};
    }
    for (; k < list.size(); ++k) if (wanted(list[k]) && test(list[k])) return list[k];
    return {};
}
Err replaceCell(Host& host, const AreaPtr& area, const Area::Find& f, Pos p) {
    std::unique_lock lock(area->mutex);
    Document& d = area->document;
    if (d.locked(p)) return Err::locked;
    const Cell* c = d.cell(p);
    bool formula = c && c->formula;
    if (formula && f.values) return Err::readOnly;                                      // the result of a formula cannot be replaced
    std::string old = formula ? d.formulaText(p) : textOf(d.value(p)), text;
    std::string pattern = f.text, low = lower(old);
    while (!pattern.empty() && pattern.back() == '@') pattern.pop_back();
    std::string needle = lower(pattern);
    if (f.whole || needle.empty() || needle.find('@') != std::string::npos || low.size() != old.size()) text = f.replacement;
    else for (std::size_t i = 0;;) { std::size_t e = low.find(needle, i); text += old.substr(i, e == std::string::npos ? std::string::npos : e - i); if (e == std::string::npos) break; text += f.replacement; i = e + needle.size(); }
    if (formula) return d.setText(p, "=" + text);
    Value v = d.value(p).kind == Value::Kind::text && typed(old).kind != Value::Kind::text ? Value::ofText(text) : typed(text);
    try { assign(host, area, lock, p, v); } catch (const Fail& x) { return x.code; }
    return Err::ok;
}

// ---- sort -------------------------------------------------------------------------------------------------------------------------------------------------

Err sortColumn(Host& host, const AreaPtr& area, std::int32_t column, std::int32_t order) {
    if (order != 2 && order != 3) return Err::sort;
    Dynamic d;
    bool isDynamic;
    {
        std::lock_guard g(area->mutex);
        if (column < 1 || column > area->document.sheet().columns) return Err::column;
        d = area->document.sheet().dynamic;
        isDynamic = d.active() && column <= std::int32_t(d.columns.size());
        if (isDynamic && area->document.blocked()) return Err::untrusted;
    }
    if (isDynamic) {
        const DynamicColumn& c = d.columns[std::size_t(column - 1)];
        Err e = Err::sort;                                                               // calculated columns have no order of their own
        if (c.kind == DynamicColumn::Kind::field) e = host.sortSelection(d.master, {c.table, c.field}, order == 2);
        else if (c.kind == DynamicColumn::Kind::array) { std::vector<std::string> n; for (const auto& x : d.columns) n.push_back(x.variable); e = host.sortArrays(n, std::size_t(column - 1), order == 2); if (e == Err::ok) { std::lock_guard g(area->mutex); area->document.arraysMoved(n); } }
        if (e != Err::ok) return e;
        refreshLinks(host, area);
        std::lock_guard g(area->mutex);
        area->document.setDynamic(area->document.sheet().dynamic);
    } else if (Err e = change(host, area, "undo.sort", [&](Area& a) { return a.document.sort({column, 1, column, a.document.sheet().rows}, true, {{column, order == 2}}); }); e != Err::ok) return e;
    { std::lock_guard g(area->mutex); area->sortedColumn = column; area->sortOrder = order; ++area->changes; }
    host.redraw(*area);
    fire(host, area, {event::columnSort, 0, column, 0, order});
    return Err::ok;
}

// ---- drop -----------------------------------------------------------------------------------------------------------------------------------------------------

Err dropCells(Host& host, const AreaPtr& from, const AreaPtr& to, const DropPlan& plan, bool copy) {
    Clip clip;
    Range source;
    {
        std::lock_guard g(from->mutex);
        std::vector<Range> list = from->targets();
        if (list.size() != 1) return Err::dragDrop;                                         // one rectangle at a time
        source = list[0];
        if (!copy && from->document.sheet().dynamic.active() && from->document.sheet().dynamic.range().meets(source)) copy = true;
        if (plan.action == 5 || plan.action == 6) source = {1, source.top, from->document.sheet().columns, source.bottom};
        if (plan.action == 7 || plan.action == 8) source = {source.left, 1, source.right, from->document.sheet().rows};
        clip = from->document.copy(source);
    }
    std::int32_t w = source.right - source.left + 1, h = source.bottom - source.top + 1;
    bool rows = plan.action == 5 || plan.action == 6, columns = plan.action == 7 || plan.action == 8, same = from == to;
    Range target;
    Err e = change(host, to, "undo.drop", [&](Area& a) {
        Document& d = a.document;
        Pos at = plan.at;
        if (rows) at.col = 1;
        if (columns) at.row = 1;
        if (plan.action == 1) at = {1, 1};
        target = {at.col, at.row, at.col + w - 1, at.row + h - 1};
        if (rows || columns) { target.right = std::min(target.right, d.sheet().columns); target.bottom = std::min(target.bottom, d.sheet().rows); }
        if (!d.valid(target)) return Err::outOfRange;
        if (target.count() <= 10000 && d.rangeProperty(target, prop::locked)) return Err::locked;
        if (same && !copy && (plan.action == 4 || plan.action == 0)) { if (target == source) return Err::ok; if (Err x = d.move(source, at); x != Err::ok) return x; }
        else {
        Err r = Err::ok;
        Range old = source;
        if (plan.action == 1 && !same) r = d.clear(d.all(), partAll);
        else if (plan.action == 2 || plan.action == 3) {
            bool down = plan.action == 2;
            r = d.insertCells(target, down);
            if (down && old.top >= target.top && old.left >= target.left && old.right <= target.right) { old.top += h; old.bottom += h; }
            if (!down && old.left >= target.left && old.top >= target.top && old.bottom <= target.bottom) { old.left += w; old.right += w; }
        } else if (plan.action == 5) { r = d.insert(true, at.row, h); if (old.top >= at.row) { old.top += h; old.bottom += h; } }
        else if (plan.action == 7) { r = d.insert(false, at.col, w); if (old.left >= at.col) { old.left += w; old.right += w; } }
        if (r != Err::ok) return r;
        if (r = d.paste(clip, at, partAll); r != Err::ok) return r;
        if (same && !copy) {
            if (plan.action == 5) { r = d.remove(true, old.top, h); if (old.top < target.top) { target.top -= h; target.bottom -= h; } }
            else if (plan.action == 7) { r = d.remove(false, old.left, w); if (old.left < target.left) { target.left -= w; target.right -= w; } }
            else for (std::int32_t y = old.top; r == Err::ok && y <= old.bottom && !old.meets(target); y = old.bottom + 1) r = d.clear(old, partAll, true);
        }
        if (r != Err::ok) return r;
        }
        a.previous = a.current;
        a.current = {target.left, target.top};
        if (a.get(area::selectMode)) a.selection.set(target);
        return Err::ok;
    });
    if (e != Err::ok) return e;
    if (!same && !copy) if (e = change(host, from, "undo.drop", [&](Area& a) { return a.document.clear(source, partAll, true); }); e != Err::ok) return e;
    return changed(host, to, target.single() ? target.left : 0, target.single() ? target.top : 0);
}

Err editStep(Host& host, const AreaPtr& area, const char* label, const std::function<Err(Area&)>& fn) {
    Err e = change(host, area, label, fn);
    if (e != Err::ok) return e;
    std::lock_guard g(area->mutex);
    if (!area->document.allowUndo) area->document.clearUndo();
    return e;
}
Err resizeLines(Host& host, const AreaPtr& area, bool isRows, std::int32_t index, std::int32_t size) {
    size = std::clamp(size, 0, 4000);
    if (Err e = change(host, area, "undo.size", [&](Area& a) {
        const Sheet& s = a.document.sheet();
        std::vector<std::pair<std::int32_t, std::int32_t>> v;
        bool in = false;
        for (const Range& r : a.selection.ranges()) if (isRows ? r.left == 1 && r.right == s.columns : r.top == 1 && r.bottom == s.rows) { v.push_back(isRows ? std::pair{r.top, r.bottom} : std::pair{r.left, r.right}); in |= v.back().first <= index && index <= v.back().second; }
        if (!in) v = {{index, index}};
        for (auto [x, y] : v) a.document.setSize(isRows, x, y, size);
        return Err::ok;
    }); e != Err::ok) return e;
    Err e = changed(host, area, isRows ? 0 : index, isRows ? index : 0, isRows ? event::rowResize : event::columnResize);
    return e == Err::cancelled ? Err::ok : e;
}

namespace {
int shapeOf(const Area& a) {                                                          // the bits of pv drag allowed that let it go
    const Sheet& s = a.document.sheet();
    auto v = a.targets();
    bool rows = true, columns = true;
    for (const Range& r : v) { rows = rows && r.left == 1 && r.right == s.columns; columns = columns && r.top == 1 && r.bottom == s.rows; }
    if (rows) return 64 | (v.size() == 1 ? 32 : 0) | (v.size() == 1 && v[0].top == v[0].bottom ? 16 : 0);
    if (columns) return 512 | (v.size() == 1 ? 256 : 0) | (v.size() == 1 && v[0].left == v[0].right ? 128 : 0);
    return 8 | (v.size() == 1 ? 4 : 0) | (v.size() == 1 && v[0].single() ? 2 : 0);
}
}  // namespace
bool mayDrag(const Area& a) { return (shapeOf(a) & a.get(area::dragAllowed)) != 0; }
bool mayDrop(Area& from, Area& to) {
    if (!to.enterable || !(shapeOf(from) & to.get(area::dropAllowed))) return false;
    if (&from == &to && from.dragSignatures.empty() && to.dropSignatures.empty()) return true;
    for (const auto& x : from.dragSignatures) for (const auto& y : to.dropSignatures) if (x == y) return true;
    return false;
}
bool startDrag(Host& host, const AreaPtr& area, Pos p, double dx, double dy, std::int32_t modifiers) {
    {
        std::lock_guard g(area->mutex);
        area->dropInfo.fill(0);
        area->dropInfo[0] = host.process(); area->dropInfo[1] = area->id; area->dropInfo[2] = p.col; area->dropInfo[3] = p.row; area->dropInfo[4] = std::int32_t(dx); area->dropInfo[5] = std::int32_t(dy); area->dropInfo[6] = shapeOf(*area);
        area->dragSource = area->name;
        area->dropTarget.clear();
        area->sourceSignatures = area->dragSignatures;
    }
    return fire(host, area, {event::drag, modifiers, p.col, p.row, 0});
}
Err drop(Host& host, const AreaPtr& from, const AreaPtr& to, const DropPlan& plan, bool copy, std::int32_t modifiers) {
    std::array<std::int32_t, 15> info{};
    std::string source, target;
    std::vector<std::string> signatures;
    bool method;
    if (from) { std::lock_guard g(from->mutex); info = from->dropInfo; source = from->name; signatures = from->dragSignatures; } else signatures = {"__OBJECT4D__"};
    {
        std::lock_guard g(to->mutex);
        info[7] = host.process(); info[8] = to->id; info[9] = plan.at.col; info[10] = plan.at.row; info[11] = std::int32_t(plan.dx); info[12] = std::int32_t(plan.dy); info[13] = info[6]; info[14] = plan.action;
        target = to->name;
        to->dropInfo = info;
        if (from) to->dragSource = source;
        to->dropTarget = target;
        to->sourceSignatures = signatures;
        method = to->eventMethods.count(event::drop) != 0;
    }
    if (from && from != to) { std::lock_guard g(from->mutex); from->dropInfo = info; from->dropTarget = target; }
    if (method) { fire(host, to, {event::drop, modifiers, plan.at.col, plan.at.row, 0}); refreshLinks(host, to); host.redraw(*to); return Err::ok; }
    return from ? dropCells(host, from, to, plan, copy) : Err::ok;
}

}  // namespace pv
