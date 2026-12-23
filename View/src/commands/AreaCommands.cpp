// Commands on the area itself: settings, events, current cell, selection, panes, styles, drag and drop.
#include "Internal.h"

namespace pv {

// 4D's palette. The first 16 are those of the manual; the rest are in the order of the old system palette.
static constexpr std::int32_t kPalette[256] = {
    0xFFFFFF, 0xFCF305, 0xFF6402, 0xDD0806, 0xF20884, 0x4600A5, 0x0000D4, 0x02ABEA, 0x1FB714, 0x006411, 0x562C05, 0x90713A,
    0xC0C0C0, 0x808080, 0x404040, 0x000000, 0xFF9933, 0xFF9900, 0xFF66FF, 0xFF66CC, 0xFF6699, 0xFF6666, 0xFF6633, 0xFF6600,
    0xFF33FF, 0xFF33CC, 0xFF3399, 0xFF3366, 0xFF3333, 0xFF3300, 0xFF00FF, 0xFF00CC, 0xFF0099, 0xFF0066, 0xFF0033, 0xFF0000,
    0xCCFFFF, 0xCCFFCC, 0xCCFF99, 0xCCFF66, 0xCCFF33, 0xCCFF00, 0xCCCCFF, 0xCCCCCC, 0xCCCC99, 0xCCCC66, 0xCCCC33, 0xCCCC00,
    0xCC99FF, 0xCC99CC, 0xCC9999, 0xCC9966, 0xCC9933, 0xCC9900, 0xCC66FF, 0xCC66CC, 0xCC6699, 0xCC6666, 0xCC6633, 0xCC6600,
    0xCC33FF, 0xCC33CC, 0xCC3399, 0xCC3366, 0xCC3333, 0xCC3300, 0xCC00FF, 0xCC00CC, 0xCC0099, 0xCC0066, 0xCC0033, 0xCC0000,
    0x99FFFF, 0x99FFCC, 0x99FF99, 0x99FF66, 0x99FF33, 0x99FF00, 0x99CCFF, 0x99CCCC, 0x99CC99, 0x99CC66, 0x99CC33, 0x99CC00,
    0x9999FF, 0x9999CC, 0x999999, 0x999966, 0x999933, 0x999900, 0x9966FF, 0x9966CC, 0x996699, 0x996666, 0x996633, 0x996600,
    0x9933FF, 0x9933CC, 0x993399, 0x993366, 0x993333, 0x993300, 0x9900FF, 0x9900CC, 0x990099, 0x990066, 0x990033, 0x990000,
    0x66FFFF, 0x66FFCC, 0x66FF99, 0x66FF66, 0x66FF33, 0x66FF00, 0x66CCFF, 0x66CCCC, 0x66CC99, 0x66CC66, 0x66CC33, 0x66CC00,
    0x6699FF, 0x6699CC, 0x669999, 0x669966, 0x669933, 0x669900, 0x6666FF, 0x6666CC, 0x666699, 0x666666, 0x666633, 0x666600,
    0x6633FF, 0x6633CC, 0x663399, 0x663366, 0x663333, 0x663300, 0x6600FF, 0x6600CC, 0x660099, 0x660066, 0x660033, 0x660000,
    0x33FFFF, 0x33FFCC, 0x33FF99, 0x33FF66, 0x33FF33, 0x33FF00, 0x33CCFF, 0x33CCCC, 0x33CC99, 0x33CC66, 0x33CC33, 0x33CC00,
    0x3399FF, 0x3399CC, 0x339999, 0x339966, 0x339933, 0x339900, 0x3366FF, 0x3366CC, 0x336699, 0x336666, 0x336633, 0x336600,
    0x3333FF, 0x3333CC, 0x333399, 0x333366, 0x333333, 0x333300, 0x3300FF, 0x3300CC, 0x330099, 0x330066, 0x330033, 0x330000,
    0x00FFFF, 0x00FFCC, 0x00FF99, 0x00FF66, 0x00FF33, 0x00FF00, 0x00CCFF, 0x00CCCC, 0x00CC99, 0x00CC66, 0x00CC33, 0x00CC00,
    0x0099FF, 0x0099CC, 0x009999, 0x009966, 0x009933, 0x009900, 0x0066FF, 0x0066CC, 0x006699, 0x006666, 0x006633, 0x006600,
    0x0033FF, 0x0033CC, 0x003399, 0x003366, 0x003333, 0x003300, 0x0000FF, 0x0000CC, 0x000099, 0x000066, 0x000033, 0xEE0000,
    0xDD0000, 0xBB0000, 0xAA0000, 0x880000, 0x770000, 0x550000, 0x440000, 0x220000, 0x110000, 0x00EE00, 0x00DD00, 0x00BB00,
    0x00AA00, 0x008800, 0x007700, 0x005500, 0x004400, 0x002200, 0x001100, 0x0000EE, 0x0000DD, 0x0000BB, 0x0000AA, 0x000088,
    0x000077, 0x000055, 0x000044, 0x000022, 0x000011, 0xEEEEEE, 0xDDDDDD, 0xBBBBBB, 0xAAAAAA, 0x888888, 0x777777, 0x555555,
    0x444444, 0x222222, 0x111111, 0x000000,
};
std::int32_t indexToColor(std::int32_t i) { return i >= 0 && i < 256 ? kPalette[i] : 0; }
std::int32_t colorToIndex(std::int32_t c) {
    int best = 0, least = INT32_MAX;
    for (int i = 0; i < 256; ++i) {
        int r = (c >> 16 & 255) - (kPalette[i] >> 16 & 255), g = (c >> 8 & 255) - (kPalette[i] >> 8 & 255), b = (c & 255) - (kPalette[i] & 255), d = r * r + g * g + b * b;
        if (d < least) { least = d; best = i; }
    }
    return best;
}

namespace detail {
namespace {

// ---- settings -----------------------------------------------------------------------------------------------------------

void setAreaProperty(Ctx& c) {
    c.open(true);
    using namespace area;
    std::int32_t p = c.i(1), v = c.i(2);
    require(p >= 0 && p < count && p != reserved, Err::property);
    require(p != vertPanes && p != horPanes, Err::readOnly);
    auto within = [&](std::int32_t a, std::int32_t b, Err e = Err::outOfRange) { require(v >= a && v <= b, e); };
    switch (p) {
        case selectMode: within(0, 9, Err::selectMode); break;
        case inputTrigger: case selectTrigger: case dragTrigger: within(0, 2047); break;
        case carriageReturn: within(0, 7, Err::carriageReturn); break;
        case arrowKeys: within(0, 3, Err::arrowKeys); break;
        case dragAllowed: case dropAllowed: within(0, 2047, Err::dragDrop); break;
        case dropMode: within(0, 2, Err::dragDrop); break;
        case enterMode: within(0, 2, Err::enterKey); break;
        case headersSort: within(0, 3, Err::sort); break;
        case recordTag: case fieldTag: case fieldWrapper: within(0, 0xFFFF); break;
        case columnHeadersHeight: within(0, 1000, Err::rowHeight); break;
        case rowHeadersWidth: within(0, 1000, Err::columnWidth); break;
        case zoom: within(25, 1000); break;
        default: within(0, 1);
    }
    c.area->properties[std::size_t(p)] = v;
    if (p == selectMode && !v) c.area->selection.clear();
    if (p == selectNull && !v && c.area->selection.empty()) c.area->setCurrent(c.area->current);
    if (p == allowUndo) { c.doc().allowUndo = v != 0; if (!v) c.doc().clearUndo(); }
    ++c.area->changes;
}
void getAreaProperty(Ctx& c) {
    c.open(true);
    std::int32_t p = c.i(1);
    require(p >= 0 && p < area::count && p != area::reserved, Err::property);
    c.result({p == area::vertPanes ? std::int32_t(c.area->columns.size()) : p == area::horPanes ? std::int32_t(c.area->rows.size()) : c.area->get(p)});
}
bool knownEvent(std::int32_t e) { return (e >= 0 && e <= 15) || e == event::zoomChanged; }
void onEvent(Ctx& c) { c.open(true); require(knownEvent(c.i(1)), Err::outOfRange); std::string m = trim(c.s(2)); if (m.empty()) c.area->eventMethods.erase(c.i(1)); else c.area->eventMethods[c.i(1)] = m; }
void getOnEvent(Ctx& c) { c.open(true); require(knownEvent(c.i(1)), Err::outOfRange); auto i = c.area->eventMethods.find(c.i(1)); c.result({i == c.area->eventMethods.end() ? std::string() : i->second}); }
bool knownCommand(std::int32_t k) { const auto& v = allCommands(); return std::find(v.begin(), v.end(), k) != v.end(); }
void onCommand(Ctx& c) { c.open(true); require(knownCommand(c.i(1)), Err::invalidCommand); std::string m = trim(c.s(2)); if (m.empty()) c.area->commandMethods.erase(c.i(1)); else c.area->commandMethods[c.i(1)] = m; }
void getOnCommand(Ctx& c) { c.open(true); require(knownCommand(c.i(1)), Err::invalidCommand); auto i = c.area->commandMethods.find(c.i(1)); c.result({i == c.area->commandMethods.end() ? std::string() : i->second}); }
void onError(Ctx& c) { setErrorMethod(trim(c.s(0))); }
void getOnError(Ctx& c) { c.result({errorMethod()}); }
void getLastError(Ctx& c) {
    AreaPtr a = Registry::shared().get(c.i(0));
    require(a != nullptr, Err::viewArea);
    std::lock_guard g(a->mutex);
    c.out(1, {std::int32_t(a->lastError)});
    c.out(2, {a->lastErrorText});
}
void executeCommand(Ctx& c) {
    c.open();
    require(knownCommand(c.i(1)), Err::invalidCommand);
    c.unlocked([&] { check(runCommand(c.host, c.area, c.i(1))); return 0; });
}
void setCommandStatus(Ctx& c) {
    c.open(true);
    bool on = c.on(2);
    if (c.i(1) == 0) { c.area->disabled.clear(); if (!on) for (std::int32_t k : allCommands()) c.area->disabled.insert(k); }
    else { require(knownCommand(c.i(1)), Err::invalidCommand); if (on) c.area->disabled.erase(c.i(1)); else c.area->disabled.insert(c.i(1)); }
    ++c.area->changes;
}
void getCommandStatus(Ctx& c) {
    c.open(true);
    require(knownCommand(c.i(1)), Err::invalidCommand);
    CommandState s = commandState(c.host, *c.area, c.i(1));
    std::string l = c.unlocked([&] { return c.host.language(); });
    c.out(2, {std::int32_t(s.enabled)});
    c.out(3, {std::int32_t(s.checked)});
    c.out(4, {commandName(l, c.i(1))});
}
void redraw(Ctx& c) {
    c.open();
    c.unlocked([&] { refreshLinks(c.host, c.area); return 0; });
    c.doc().recalculate(true);
    ++c.area->changes;
}
void scrollArea(Ctx& c) {
    c.open();
    std::int32_t mode = c.i(3);
    require(mode >= 0 && mode <= 2, Err::outOfRange);
    Area& a = *c.area;
    std::size_t pc = std::min(std::size_t(a.activeColumnPane), a.columns.size() - 1), pr = std::min(std::size_t(a.activeRowPane), a.rows.size() - 1);
    double x = c.i(1), y = c.i(2);
    if (mode == 2) { std::int32_t col = c.column(1), row = c.row(2); x = c.doc().columnLeft(col); y = c.doc().rowTop(row); }
    if (mode == 1) { x += a.columns[pc].scroll; y += a.rows[pr].scroll; }
    a.scrollTo(false, pc, x);
    a.scrollTo(true, pr, y);
}
void newOffscreen(Ctx& c) { auto a = Registry::shared().create(Area::Kind::offscreen); applyDefaultSize(*a); c.result({a->id}); }
void deleteOffscreen(Ctx& c) {
    c.open();
    require(c.area->kind == Area::Kind::offscreen, Err::viewArea);
    AreaId id = c.area->id;
    c.lock.unlock();
    Registry::shared().destroy(id);
}
void setWindowTitle(Ctx& c) { c.open(); require(c.area->kind == Area::Kind::window, Err::externalArea); c.area->title = c.s(1); c.unlocked([&] { c.host.setWindowTitle(*c.area, c.s(1)); return 0; }); }
void getWindowTitle(Ctx& c) { c.open(); require(c.area->kind == Area::Kind::window, Err::externalArea); std::string t = c.unlocked([&] { return c.host.windowTitle(*c.area); }); c.result({t}); }

// ---- current cell and selection ---------------------------------------------------------------------------------------------

void getCurrentCell(Ctx& c) { c.open(); c.out(1, {c.area->current.col}); c.out(2, {c.area->current.row}); }
void getPreviousCell(Ctx& c) { c.open(); c.out(1, {c.area->previous.col}); c.out(2, {c.area->previous.row}); }
void validateCell(Ctx& c) { c.open(); c.unlocked([&] { check(validateEntry(c.host, c.area)); return 0; }); }
Pos toward(Pos p, std::int32_t direction, std::int32_t n = 1) {
    static const int dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};
    require(direction >= 0 && direction <= 3, Err::direction);
    return {p.col + dx[direction] * n, p.row + dy[direction] * n};
}
void moveTo(Ctx& c, Pos p) {
    if (c.area->entry) c.unlocked([&] { check(validateEntry(c.host, c.area)); return 0; });
    c.area->setCurrent(p);
    c.area->reveal(p);
}
void gotoCell(Ctx& c) { c.open(); moveTo(c, c.pos(1)); }
void gotoNextCell(Ctx& c) {
    c.open();
    Pos p = toward(c.area->current, c.i(1));
    while (c.doc().valid(p) && (!c.doc().columnWidth(p.col) || !c.doc().rowHeight(p.row))) p = toward(p, c.i(1));       // over hidden cells
    if (c.doc().valid(p)) moveTo(c, p);                                                // at the edge it stays where it is
}
void getNextFreeCell(Ctx& c) {
    c.open();
    Pos p = toward(c.area->current, c.i(1));
    while (c.doc().valid(p) && c.doc().contentAt(p)) p = toward(p, c.i(1));
    bool found = c.doc().valid(p);
    c.out(2, {found ? p.col : 0});
    c.out(3, {found ? p.row : 0});
}
void select(Ctx& c, const std::vector<Range>& list, std::int32_t action) {
    require(action >= 0 && action <= 2, Err::selectAction);
    Area& a = *c.area;
    if (!a.get(area::selectMode)) return;
    if (action == 1 && list.size() == 1 && list[0].single() && a.selection.ranges().size() == 1) { a.moveSource = a.selection.ranges()[0]; a.moveTarget = {list[0].left, list[0].top}; }
    if (action == 0) a.selection.clear();
    for (const Range& r : list) { if (action == 2) a.selection.remove(r); else a.selection.add(r); }
    if (action != 2 && !list.empty() && !a.selection.contains(a.current)) { a.previous = a.current; a.current = {list[0].left, list[0].top}; a.reveal(a.current); }
    if (a.selection.empty() && !a.get(area::selectNull)) a.selection.set({a.current.col, a.current.row, a.current.col, a.current.row});
    ++a.changes;
}
void selectCell(Ctx& c) { c.open(); Pos p = c.pos(1); select(c, {{p.col, p.row, p.col, p.row}}, c.i(3)); }
void selectRange(Ctx& c) { c.open(); Range r = c.range(1); select(c, {r}, c.i(5)); }
void selectRanges(Ctx& c) {
    c.open();
    auto l = c.numbers(1), t = c.numbers(2), r = c.numbers(3), b = c.numbers(4);
    require(l.size() == t.size() && l.size() == r.size() && l.size() == b.size(), Err::arrayCounts);
    std::vector<Range> v;
    for (std::size_t i = 0; i < l.size(); ++i) { Range x{std::min(l[i], r[i]), std::min(t[i], b[i]), std::max(l[i], r[i]), std::max(t[i], b[i])}; require(c.doc().valid(x), Err::selectedRange); v.push_back(x); }
    select(c, v, c.i(5));
}
void selectedRanges(Ctx& c) {
    c.open();
    std::vector<std::int32_t> l, t, r, b;
    for (const Range& x : c.area->selection.ranges()) { l.push_back(x.left); t.push_back(x.top); r.push_back(x.right); b.push_back(x.bottom); }
    c.outList(1, l); c.outList(2, t); c.outList(3, r); c.outList(4, b);
}
Range line(Ctx& c, bool rows, std::int32_t a, std::int32_t b) { if (a > b) std::swap(a, b); std::int32_t most = rows ? c.doc().sheet().rows : c.doc().sheet().columns; require(a >= 1 && b <= most, rows ? Err::row : Err::column); return rows ? Range{1, a, c.doc().sheet().columns, b} : Range{a, 1, b, c.doc().sheet().rows}; }
void selectColumns(Ctx& c) { c.open(); select(c, {line(c, false, c.i(1), c.i(2))}, c.i(3)); }
void selectRows(Ctx& c) { c.open(); select(c, {line(c, true, c.i(1), c.i(2))}, c.i(3)); }
void selectAll(Ctx& c) { c.open(); require(c.i(1) == 0 || c.i(1) == 1, Err::selectAction); Pos p = c.area->current; select(c, {c.doc().all()}, c.i(1) ? 2 : 0); c.area->current = p; }
void isCell(Ctx& c) { c.open(); c.result({std::int32_t(c.area->selection.contains(c.pos(1)))}); }
void isRange(Ctx& c) { c.open(); c.result({std::int32_t(c.area->selection.contains(c.range(1)))}); }
void isColumn(Ctx& c) { c.open(); c.result({std::int32_t(c.area->selection.contains(line(c, false, c.i(1), c.i(1))))}); }
void isRow(Ctx& c) { c.open(); c.result({std::int32_t(c.area->selection.contains(line(c, true, c.i(1), c.i(1))))}); }
void isAll(Ctx& c) { c.open(); c.result({std::int32_t(c.area->selection.contains(c.doc().all()))}); }

// ---- panes ----------------------------------------------------------------------------------------------------------------------

void addSplitter(Ctx& c, bool rows) {
    c.open();
    Area& a = *c.area;
    auto& v = rows ? a.rows : a.columns;
    std::int32_t n = c.i(1), at = c.i(2);
    bool locked = c.on(3);
    require(n >= 1 && n <= std::int32_t(v.size()) && v.size() < 100, rows ? Err::horizontalSplitter : Err::verticalSplitter);
    std::int32_t header = rows ? (a.get(area::columnHeaders) ? a.get(area::columnHeadersHeight) : 0) : a.get(area::rowHeaders) ? a.get(area::rowHeadersWidth) : 0;
    std::int32_t from = 0;                                                              // the position is that of the area, headers included
    for (std::int32_t i = 0; i < n - 1; ++i) from += v[std::size_t(i)].size;
    std::int32_t size = at - header - from;
    if (n == 1 && size < 8) size = at;                                                  // the manual's example gives the width of a column
    require(size >= 8, rows ? Err::paneHeight : Err::paneWidth);
    Pane& old = v[std::size_t(n - 1)];
    Pane first = old;
    first.size = size;
    first.lockSplitter = locked;
    if (std::size_t(n) < v.size()) { require(old.size - size >= 8, rows ? Err::paneHeight : Err::paneWidth); old.size -= size; }
    v.insert(v.begin() + (n - 1), first);
    ++a.changes;
}
void removeSplitter(Ctx& c, bool rows) {
    c.open();
    auto& v = rows ? c.area->rows : c.area->columns;
    std::int32_t n = c.i(1);
    require(v.size() > 1, Err::lastPane);
    require(n >= 1 && n < std::int32_t(v.size()), rows ? Err::horizontalSplitter : Err::verticalSplitter);
    if (std::size_t(n) < v.size() - 1) v[std::size_t(n - 1)].size += v[std::size_t(n)].size;       // the pane before takes the room
    else v[std::size_t(n - 1)].size = 0;
    v.erase(v.begin() + n);
    std::int32_t& active = rows ? c.area->activeRowPane : c.area->activeColumnPane;
    active = std::min(active, std::int32_t(v.size()) - 1);
    ++c.area->changes;
}
std::int32_t visibleCount(Area& a, bool rows, std::size_t i) {
    const Document& d = a.document;
    double from = (rows ? a.rows : a.columns)[i].scroll, room = a.paneSize(rows, i) / a.factor();
    if (room <= 0) return 0;
    std::int32_t first = rows ? d.rowAt(from) : d.columnAt(from), last = rows ? d.rowAt(from + room - 0.01) : d.columnAt(from + room - 0.01);
    return last - first + 1;
}
void paneProperty(Ctx& c, bool rows, bool set) {
    c.open();
    Area& a = *c.area;
    auto& v = rows ? a.rows : a.columns;
    std::int32_t n = c.i(1), p = c.i(2), x = set ? c.i(3) : 0;
    require(n >= 1 && n <= std::int32_t(v.size()), rows ? Err::horizontalSplitter : Err::verticalSplitter);
    Pane& k = v[std::size_t(n - 1)];
    std::size_t i = std::size_t(n - 1);
    std::int32_t result = 0;
    switch (p) {
        case 0: if (set) k.lockScroll = c.on(3); result = k.lockScroll; break;
        case 1: if (set) k.lockSplitter = c.on(3); result = k.lockSplitter; break;
        case 2: if (set) k.cursor = c.on(3); result = k.cursor; break;
        case 3:
            if (set) { require(x >= 8, rows ? Err::paneHeight : Err::paneWidth); require(i + 1 < v.size(), Err::readOnly); k.size = x; }
            result = std::int32_t(a.paneSize(rows, i));
            break;
        case 4:
            if (set) { std::int32_t cell = rows ? c.row(3) : c.column(3); a.scrollTo(rows, i, rows ? c.doc().rowTop(cell) : c.doc().columnLeft(cell)); }
            result = rows ? c.doc().rowAt(k.scroll) : c.doc().columnAt(k.scroll);
            break;
        case 5: require(!set, Err::readOnly); result = visibleCount(a, rows, i); break;
        case 6: if (set) a.scrollTo(rows, i, x); result = std::int32_t(k.scroll); break;
        case 7: if (set) a.scrollTo(rows, i, k.scroll + x); result = std::int32_t(k.scroll); break;
        default: fail(Err::property);
    }
    if (set) ++a.changes; else c.result({result});
}

// ---- borders ------------------------------------------------------------------------------------------------------------------------

void setBorderStyle(Ctx& c) {
    c.open(true);
    std::int32_t edge = c.i(1), style = c.i(2), color = c.i(3);
    require(edge >= 1 && edge <= 63, Err::borderEdge);
    require(style >= 0 && style <= 14, Err::borderStyle);
    require(color >= 0 && color <= 0xFFFFFF, Err::color);
    for (int k = 0; k < 6; ++k) if (edge >> k & 1) c.area->edges[std::size_t(k)] = {style, color};
}
void getBorderStyle(Ctx& c) {
    c.open(true);
    std::int32_t edge = c.i(1);
    int k = 0;
    while (k < 6 && edge != 1 << k) ++k;
    require(k < 6, Err::borderEdge);
    const Edge& e = c.area->edges[std::size_t(k)];
    c.out(2, {std::max(0, e.style)});
    c.out(3, {e.color});
}
void setRangeBorder(Ctx& c) { c.open(); Range r = c.range(1); BorderFrame f; f.e = c.area->edges; c.edit().setBorders(r, f); }

// ---- style sheets, fonts, formats -----------------------------------------------------------------------------------------------------

StyleSheet& sheetOf(Ctx& c, std::int32_t id) { for (StyleSheet& s : c.edit().edit().sheets) if (s.id == id) return s; fail(Err::styleSheet); }
void addStyle(Ctx& c) {
    c.open();
    std::string n = trim(c.s(1));
    require(!n.empty(), Err::styleSheet);
    for (const StyleSheet& s : c.doc().sheet().sheets) if (sameName(s.name, n)) { c.result({s.id}); return; }
    Sheet& s = c.edit().edit();
    s.sheets.push_back({s.nextSheet, n, {}, false});
    c.result({s.nextSheet++});
}
void removeStyle(Ctx& c) {
    c.open();
    std::int32_t id = c.i(1);
    const StyleSheet* s = c.doc().styleSheet(id);
    require(s && !s->builtIn, Err::styleSheet);
    Sheet& t = c.edit().edit();
    std::erase_if(t.sheets, [&](const StyleSheet& x) { return x.id == id; });
    for (StyleSheet& x : t.sheets) if (x.style.has(prop::basedOn) && x.style.get(prop::basedOn) == id) x.style.clear(prop::basedOn);
    c.doc().replaced();
}
void setStyleName(Ctx& c) {
    c.open();
    std::string n = trim(c.s(2));
    require(!n.empty(), Err::styleSheet);
    const StyleSheet* t = c.doc().styleSheet(c.i(1));
    require(t && !t->builtIn, Err::styleSheet);
    for (const StyleSheet& s : c.doc().sheet().sheets) require(s.id == c.i(1) || !sameName(s.name, n), Err::styleExists);
    sheetOf(c, c.i(1)).name = n;
}
void getStyleList(Ctx& c) { c.open(); std::vector<std::int32_t> ids; std::vector<std::string> names; for (const StyleSheet& s : c.doc().sheet().sheets) { ids.push_back(s.id); names.push_back(s.name); } c.outList(1, ids); c.outList(2, names); }
void setStyleProperty(Ctx& c) { c.open(); check(c.edit().setSheetProperty(c.i(1), c.i(2), c.i(3))); ++c.area->changes; }
void getStyleProperty(Ctx& c) {
    c.open();
    std::int32_t p = c.i(2);
    require(c.doc().styleSheet(c.i(1)) != nullptr, Err::styleSheet);
    require(p >= 0 && p < prop::count && p != 5, Err::property);
    c.result({c.doc().sheetStyle(c.i(1)).get(p)});
}
template <class M> void listOf(Ctx& c, const M& m) { std::vector<std::int32_t> ids; std::vector<std::string> names; for (const auto& [i, n] : m) { ids.push_back(i); names.push_back(n); } c.outList(1, ids); c.outList(2, names); }
void addFont(Ctx& c) { c.open(); std::string n = trim(c.s(1)); require(!n.empty(), Err::font); c.result({c.edit().fontId(n)}); }
void removeFont(Ctx& c) { c.open(); require(c.doc().sheet().fonts.count(c.i(1)) && c.doc().sheet().fonts.size() > 1, Err::font); c.edit().edit().fonts.erase(c.i(1)); ++c.area->changes; }
void getFontList(Ctx& c) { c.open(); listOf(c, c.doc().sheet().fonts); }
void addFormat(Ctx& c) { c.open(); require(!c.s(1).empty(), Err::format); c.result({c.edit().formatId(c.s(1))}); }
void removeFormat(Ctx& c) { c.open(); require(c.doc().sheet().formats.count(c.i(1)), Err::format); c.edit().edit().formats.erase(c.i(1)); ++c.area->changes; }
void setFormat(Ctx& c) { c.open(); require(c.doc().sheet().formats.count(c.i(1)) && !c.s(2).empty(), Err::format); c.edit().edit().formats[c.i(1)] = c.s(2); ++c.area->changes; }
void getFormatList(Ctx& c) { c.open(); listOf(c, c.doc().sheet().formats); }

// ---- drag and drop ------------------------------------------------------------------------------------------------------------------------

std::vector<std::string> signatures(Ctx& c) { auto v = c.texts(1); for (const std::string& s : v) require(toUtf16(s).size() <= 32, Err::dragDrop); std::erase(v, ""); return v; }
void setDrag(Ctx& c) { c.open(true); c.area->dragSignatures = signatures(c); }
void getDrag(Ctx& c) { c.open(true); c.outList(1, c.area->dragSignatures); }
void setDrop(Ctx& c) { c.open(true); c.area->dropSignatures = signatures(c); }
void getDrop(Ctx& c) { c.open(true); c.outList(1, c.area->dropSignatures); }
void dropInfo(Ctx& c) { c.open(); require(c.i(1) >= 0 && c.i(1) <= 14, Err::property); c.result({c.area->dropInfo[std::size_t(c.i(1))]}); }
void dragSource(Ctx& c) { c.open(); c.out(1, {Pointer{c.area->dragSource, 0, 0}}); c.outList(2, c.area->sourceSignatures); }
void dropTarget(Ctx& c) { c.open(); c.out(1, {Pointer{c.area->dropTarget, 0, 0}}); }

// ---- the plug-in ----------------------------------------------------------------------------------------------------------------------------

void setPlugin(Ctx& c) {
    std::int32_t p = c.i(0), v = c.i(1);
    require(p >= 0 && p <= 6, Err::property);
    if (p == 2) require(v >= 1 && v <= kMaxColumns, Err::outOfRange);
    else if (p == 3) require(v >= 1 && v <= kMaxRows, Err::outOfRange);
    else if (p == 4 || p == 5) require(v >= 0 && v <= 10000, Err::outOfRange);
    else require(v == 0 || v == 1, Err::outOfRange);
    std::lock_guard g(globalMutex());
    pluginSettings().v[std::size_t(p)] = v;
}
void getPlugin(Ctx& c) { std::int32_t p = c.i(0); require(p >= 0 && p <= 6, Err::property); std::lock_guard g(globalMutex()); c.result({pluginSettings().v[std::size_t(p)]}); }
void rgbToColor(Ctx& c) { std::int32_t v = 0; for (std::size_t k = 0; k < 3; ++k) { require(c.i(k) >= 0 && c.i(k) <= 255, Err::color); v = v << 8 | c.i(k); } c.result({v}); }
void colorToRgb(Ctx& c) { std::int32_t v = c.i(0); require(v >= 0 && v <= 0xFFFFFF, Err::color); c.out(1, {v >> 16 & 255}); c.out(2, {v >> 8 & 255}); c.out(3, {v & 255}); }
void toIndex(Ctx& c) { require(c.i(0) >= 0 && c.i(0) <= 0xFFFFFF, Err::color); c.result({colorToIndex(c.i(0))}); }
void toColor(Ctx& c) { require(c.i(0) >= 0 && c.i(0) <= 255, Err::color); c.result({indexToColor(c.i(0))}); }

template <std::vector<std::string> Document::*List> void setAllowed(Ctx& c) { c.open(); auto v = c.texts(1); std::erase(v, ""); c.doc().*List = v; c.doc().modified = true; c.doc().recalculate(true); }
template <std::vector<std::string> Document::*List> void getAllowed(Ctx& c) { c.open(); c.outList(1, c.doc().*List); }

}  // namespace

std::span<const Command> areaHandlers() {
    static const Command t[] = {
        {"PV GET CURRENT CELL", getCurrentCell}, {"PV VALIDATE CURRENT CELL", validateCell}, {"PV GET NEXT FREE CELL", getNextFreeCell}, {"PV GOTO CELL", gotoCell},
        {"PV GOTO NEXT CELL", gotoNextCell}, {"PV GET PREVIOUS ACTIVE CELL", getPreviousCell}, {"PV New offscreen area", newOffscreen}, {"PV DELETE OFFSCREEN AREA", deleteOffscreen},
        {"PV SET AREA PROPERTY", setAreaProperty}, {"PV Get area property", getAreaProperty}, {"PV ON EVENT", onEvent}, {"PV Get on event method", getOnEvent},
        {"PV ON COMMAND", onCommand}, {"PV Get on command method", getOnCommand}, {"PV ON ERROR", onError}, {"PV Get on error method", getOnError}, {"PV GET LAST ERROR", getLastError},
        {"PV EXECUTE COMMAND", executeCommand}, {"PV SET COMMAND STATUS", setCommandStatus}, {"PV GET COMMAND STATUS", getCommandStatus}, {"PV REDRAW", redraw}, {"PV SCROLL AREA", scrollArea},
        {"PV SET RANGE BORDER", setRangeBorder}, {"PV SET BORDER STYLE", setBorderStyle}, {"PV GET BORDER STYLE", getBorderStyle},
        {"PV ADD VERT SPLITTER", [](Ctx& c) { addSplitter(c, false); }}, {"PV ADD HOR SPLITTER", [](Ctx& c) { addSplitter(c, true); }},
        {"PV REMOVE VERT SPLITTER", [](Ctx& c) { removeSplitter(c, false); }}, {"PV REMOVE HOR SPLITTER", [](Ctx& c) { removeSplitter(c, true); }},
        {"PV SET VERT PANE PROPERTY", [](Ctx& c) { paneProperty(c, false, true); }}, {"PV SET HOR PANE PROPERTY", [](Ctx& c) { paneProperty(c, true, true); }},
        {"PV Get vert pane property", [](Ctx& c) { paneProperty(c, false, false); }}, {"PV Get hor pane property", [](Ctx& c) { paneProperty(c, true, false); }},
        {"PV SELECT CELL", selectCell}, {"PV Is cell selected", isCell}, {"PV SELECT RANGE", selectRange}, {"PV Is range selected", isRange}, {"PV SELECT RANGES LIST", selectRanges},
        {"PV GET SELECTED RANGES LIST", selectedRanges}, {"PV SELECT COLUMNS", selectColumns}, {"PV Is column selected", isColumn}, {"PV SELECT ROWS", selectRows}, {"PV Is row selected", isRow},
        {"PV Is all selected", isAll}, {"PV SELECT ALL", selectAll}, {"PV Add style", addStyle}, {"PV REMOVE STYLE", removeStyle}, {"PV SET STYLE NAME", setStyleName}, {"PV GET STYLE LIST", getStyleList},
        {"PV SET STYLE PROPERTY", setStyleProperty}, {"PV Get style property", getStyleProperty}, {"PV Add font", addFont}, {"PV REMOVE FONT", removeFont}, {"PV GET FONT LIST", getFontList},
        {"PV Add format", addFormat}, {"PV REMOVE FORMAT", removeFormat}, {"PV SET FORMAT", setFormat}, {"PV GET FORMAT LIST", getFormatList}, {"PV SET DRAG SIGNATURES", setDrag},
        {"PV GET DRAG SIGNATURES", getDrag}, {"PV SET DROP SIGNATURES", setDrop}, {"PV GET DROP SIGNATURES", getDrop}, {"PV Get drop info", dropInfo}, {"PV GET DRAG SOURCE", dragSource},
        {"PV GET DROP TARGET", dropTarget}, {"PV SET PLUGIN PROPERTY", setPlugin}, {"PV Get plugin property", getPlugin}, {"PV RGB to color", rgbToColor}, {"PV COLOR TO RGB", colorToRgb},
        {"PV Color to index", toIndex}, {"PV Index to color", toColor}, {"PV SET WINDOW TITLE", setWindowTitle}, {"PV Get window title", getWindowTitle},
        {"PV SET ALLOWED VAR LIST", setAllowed<&Document::allowedVariables>}, {"PV GET ALLOWED VAR LIST", getAllowed<&Document::allowedVariables>},
        {"PV SET ALLOWED MET LIST", setAllowed<&Document::allowedMethods>}, {"PV GET ALLOWED MET LIST", getAllowed<&Document::allowedMethods>},
        {"PV SET ALLOWED COM LIST", setAllowed<&Document::allowedCommands>}, {"PV GET ALLOWED COM LIST", getAllowed<&Document::allowedCommands>},
    };
    return t;
}

}  // namespace detail
}  // namespace pv
