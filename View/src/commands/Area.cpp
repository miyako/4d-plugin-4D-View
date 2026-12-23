#include "Area.h"
#include <cmath>

namespace pv {

// ---- selection -------------------------------------------------------------------------------------------------------

static std::vector<Range> minus(const Range& a, const Range& b) {
    if (!a.meets(b)) return {a};
    std::vector<Range> v;
    if (b.top > a.top) v.push_back({a.left, a.top, a.right, b.top - 1});
    if (b.bottom < a.bottom) v.push_back({a.left, b.bottom + 1, a.right, a.bottom});
    std::int32_t t = std::max(a.top, b.top), e = std::min(a.bottom, b.bottom);
    if (b.left > a.left) v.push_back({a.left, t, b.left - 1, e});
    if (b.right < a.right) v.push_back({b.right + 1, t, a.right, e});
    return v;
}
bool Selection::contains(Pos p) const { return std::any_of(r_.begin(), r_.end(), [&](const Range& r) { return r.contains(p); }); }
bool Selection::contains(const Range& r) const {
    std::int64_t n = 0;
    for (const Range& x : r_) if (x.meets(r)) n += Range{std::max(x.left, r.left), std::max(x.top, r.top), std::min(x.right, r.right), std::min(x.bottom, r.bottom)}.count();
    return n == r.count();
}
void Selection::add(const Range& r) {
    if (contains(r)) return;
    std::erase_if(r_, [&](const Range& x) { return r.contains(x); });
    std::vector<Range> parts{r};
    for (const Range& x : r_) { std::vector<Range> next; for (const Range& p : parts) for (const Range& q : minus(p, x)) next.push_back(q); parts = std::move(next); }
    r_.insert(r_.end(), parts.begin(), parts.end());
    for (bool merged = true; merged && r_.size() < 500;) {                              // neighbours that form one rectangle
        merged = false;
        for (std::size_t i = 0; i < r_.size() && !merged; ++i) for (std::size_t j = i + 1; j < r_.size() && !merged; ++j) {
            Range &a = r_[i], &b = r_[j];
            bool columns = a.top == b.top && a.bottom == b.bottom && (a.right + 1 == b.left || b.right + 1 == a.left);
            bool rows = a.left == b.left && a.right == b.right && (a.bottom + 1 == b.top || b.bottom + 1 == a.top);
            if (!columns && !rows) continue;
            a = {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
            r_.erase(r_.begin() + std::ptrdiff_t(j));
            merged = true;
        }
    }
}
void Selection::remove(const Range& r) {
    std::vector<Range> v;
    for (const Range& x : r_) for (const Range& p : minus(x, r)) v.push_back(p);
    r_ = std::move(v);
}
Range Selection::bounds() const {
    if (r_.empty()) return {};
    Range b = r_[0];
    for (const Range& r : r_) b = {std::min(b.left, r.left), std::min(b.top, r.top), std::max(b.right, r.right), std::max(b.bottom, r.bottom)};
    return b;
}

// ---- area ------------------------------------------------------------------------------------------------------------------

Area::Area() {
    using namespace area;
    auto& p = properties;
    p[selectMode] = 9;
    p[selectHighlight] = p[selectNull] = p[currentHighlight] = p[resizableColumns] = p[resizableRows] = 1;
    p[inputTrigger] = trigger::inputKey | trigger::inputEnter | trigger::doubleClick;
    p[selectTrigger] = trigger::selectArrow | trigger::selectTab | trigger::selectReturn | trigger::click | 128 | 512;
    p[carriageReturn] = 2;
    p[dragTrigger] = 32;                                                              // Alt+click
    p[dragAllowed] = 2 | 4;
    p[dropAllowed] = 2 | 4;
    p[recordTag] = 13; p[fieldTag] = 9;
    p[copyHidden] = 1;
    p[columnHeadersHeight] = 20; p[rowHeadersWidth] = 40;
    p[columnHeaders] = p[rowHeaders] = 1;
    p[menuBar] = p[standardBar] = p[numbersBar] = p[styleBar] = p[bordersBar] = p[formulaBar] = 1;
    p[horGrid] = p[vertGrid] = p[horScrollbar] = p[vertScrollbar] = 1;
    p[zoom] = 100;
    p[savingDialog] = p[allowUndo] = p[showSelection] = 1;
    p[vertPanes] = p[horPanes] = 1;
}
std::vector<Range> Area::targets() const {
    if (!selection.empty()) return selection.ranges();
    return {{current.col, current.row, current.col, current.row}};
}
void Area::setCurrent(Pos p, bool select) {
    p = {std::clamp(p.col, 1, document.sheet().columns), std::clamp(p.row, 1, document.sheet().rows)};
    if (!(p == current)) { previous = current; current = p; }
    if (select && get(area::selectMode)) {
        int m = get(area::selectMode);
        selection.set(m <= 3 ? Range{1, p.row, document.sheet().columns, p.row} : m <= 6 ? Range{p.col, 1, p.col, document.sheet().rows} : Range{p.col, p.row, p.col, p.row});
    }
    ++changes;
}
double Area::paneSize(bool isRows, std::size_t i) const {
    const auto& v = isRows ? rows : columns;
    double all = isRows ? viewHeight : viewWidth, at = 0;
    if (i + 1 < v.size()) return v[i].size;
    for (std::size_t k = 0; k < i; ++k) at += v[k].size;
    return std::max(0.0, all - at);
}
void Area::scrollTo(bool isRows, std::size_t i, double to) {
    auto& v = isRows ? rows : columns;
    if (i >= v.size()) return;
    double end = isRows ? document.rowTop(document.sheet().rows + 1) : document.columnLeft(document.sheet().columns + 1);
    to = std::clamp(to, 0.0, std::max(0.0, end - 1));
    std::int32_t cell = isRows ? document.rowAt(to) : document.columnAt(to);
    double at = isRows ? document.rowTop(cell) : document.columnLeft(cell);             // the first cell is never cut
    if (at == v[i].scroll) return;
    v[i].scroll = at;
    ++changes;
}
void Area::reveal(Pos p) {
    if (viewWidth <= 0 || viewHeight <= 0) return;
    for (bool isRows : {false, true}) {
        auto& v = isRows ? rows : columns;
        std::size_t i = std::min(std::size_t(isRows ? activeRowPane : activeColumnPane), v.size() - 1);
        double from = isRows ? document.rowTop(p.row) : document.columnLeft(p.col), size = isRows ? document.rowHeight(p.row) : document.columnWidth(p.col);
        double room = paneSize(isRows, i) / factor();
        if (from < v[i].scroll) scrollTo(isRows, i, from);
        else if (from + size > v[i].scroll + room && room > 0) {
            double want = from + size - room;
            if (want >= from) { scrollTo(isRows, i, from); continue; }                    // a cell larger than the pane
            std::int32_t c = isRows ? document.rowAt(want) : document.columnAt(want);
            double edge = isRows ? document.rowTop(c) : document.columnLeft(c);
            if (edge < want) edge = isRows ? document.rowTop(c + 1) : document.columnLeft(c + 1);
            scrollTo(isRows, i, std::min(edge, from));
        }
    }
}
void Area::fitDocument() {
    std::int32_t c = document.sheet().columns, r = document.sheet().rows;
    current = {std::clamp(current.col, 1, c), std::clamp(current.row, 1, r)};
    previous = {std::clamp(previous.col, 1, c), std::clamp(previous.row, 1, r)};
    Selection s;
    for (const Range& x : selection.ranges()) if (x.left <= c && x.top <= r) s.add({x.left, x.top, std::min(x.right, c), std::min(x.bottom, r)});
    selection = s;
    for (bool isRows : {false, true}) for (std::size_t i = 0; i < (isRows ? rows : columns).size(); ++i) scrollTo(isRows, i, (isRows ? rows : columns)[i].scroll);
    ++changes;
}
namespace { struct Kept { Document document; AreaView view; }; }
void Area::replaceDocument(Document d, const char* undoLabel) {
    d.allowUndo = document.allowUndo;
    d.undoLevels = document.undoLevels;
    d.clearUndo();
    if (undoLabel && document.allowUndo) {
        auto k = std::make_shared<Kept>(Kept{std::move(document), *this});
        d.replaces(k->document, undoLabel, k);
    }
    document = std::move(d);
}
bool Area::undo(bool redo) {
    auto k = std::static_pointer_cast<Kept>(document.replacement(redo));
    if (!k) { bool done = redo ? document.redo() : document.undo(); fitDocument(); return done; }
    auto now = std::make_shared<Kept>(Kept{std::move(document), *this});
    document = std::move(k->document);
    static_cast<AreaView&>(*this) = std::move(k->view);
    document.takeSteps(now->document, redo, now);
    fitDocument();
    return true;
}
static json::Value list(const std::vector<std::string>& v) { json::Value a = json::Value::array(); for (const auto& s : v) a.push(s); return a; }
static std::vector<std::string> strings(const json::Value& j) { std::vector<std::string> v; for (const auto& s : j.items()) v.push_back(s.string()); return v; }
static json::Value methods(const std::map<std::int32_t, std::string>& m) { json::Value o = json::Value::object(); for (const auto& [k, v] : m) o.append(std::to_string(k), v); return o; }

json::Value Area::toJson() const {
    using J = json::Value;
    J o = J::object(), p = J::object(), s = J::array();
    for (std::size_t i = 0; i < properties.size(); ++i) if (std::int32_t(i) != area::vertPanes && std::int32_t(i) != area::horPanes && std::int32_t(i) != area::zoom && std::int32_t(i) != area::reserved) p.append(std::to_string(i), properties[i]);
    o.append("properties", p);
    o.append("zoom", get(area::zoom));
    o.append("active", cellName(current));
    for (const Range& r : selection.ranges()) { J a = J::array(); for (std::int32_t v : {r.left, r.top, r.right, r.bottom}) a.push(v); s.push(a); if (s.size() == 1000) break; }
    o.append("selection", s);
    for (bool isRows : {false, true}) {
        J a = J::array();
        for (const Pane& k : isRows ? rows : columns) { J q = J::array(); for (double v : {double(k.size), k.scroll, double(k.lockScroll), double(k.lockSplitter), double(k.cursor)}) q.push(v); a.push(q); }
        o.append(isRows ? "rowPanes" : "columnPanes", a);
    }
    if (!eventMethods.empty()) o.append("events", methods(eventMethods));
    if (!commandMethods.empty()) o.append("commands", methods(commandMethods));
    if (!disabled.empty()) { J a = J::array(); for (std::int32_t c : disabled) a.push(c); o.append("disabled", a); }
    if (!dragSignatures.empty()) o.append("drag", list(dragSignatures));
    if (!dropSignatures.empty()) o.append("drop", list(dropSignatures));
    o.append("pageBreaks", pageBreaks); o.append("references", references); o.append("pictures", pictures);
    J e = J::array();
    for (const Edge& x : edges) { J a = J::array(); a.push(x.style); a.push(x.color); e.push(a); }
    o.append("edges", e);
    if (templated) o.append("template", true);
    return o;
}
void Area::fromJson(const json::Value& o, bool trusted) {
    if (!o.isObject()) return;
    templated = o["template"].boolean();
    for (const auto& [k, v] : o["properties"].members()) if (int i = std::atoi(k.c_str()); i >= 0 && i < area::count && i != area::vertPanes && i != area::horPanes && v.isInteger()) properties[std::size_t(i)] = v.integer();
    properties[area::zoom] = std::clamp(int(o["zoom"].number(100)), 25, 1000);
    properties[area::selectMode] = std::clamp(properties[area::selectMode], 0, 9);
    properties[area::columnHeadersHeight] = std::clamp(properties[area::columnHeadersHeight], 0, 1000);
    properties[area::rowHeadersWidth] = std::clamp(properties[area::rowHeadersWidth], 0, 1000);
    if (auto f = parseFormula(o["active"].string(), Dialect::view, document.sheet().columns, document.sheet().rows); f && f->root.op == Op::cell) current = previous = {f->root.a.col, f->root.a.row};
    selection.clear();
    for (const auto& r : o["selection"].items()) if (r.size() == 4) if (Range x{r.items()[0].integer(), r.items()[1].integer(), r.items()[2].integer(), r.items()[3].integer()}; document.valid(x)) selection.add(x);
    for (bool isRows : {false, true}) {
        std::vector<Pane> v;
        for (const auto& q : o[isRows ? "rowPanes" : "columnPanes"].items()) if (q.size() == 5 && v.size() < 100) { const auto& i = q.items(); v.push_back({std::clamp(i[0].integer(), 0, 100000), std::max(0.0, i[1].number()), i[2].number() != 0, i[3].number() != 0, i[4].number() != 0}); }
        if (!v.empty()) (isRows ? rows : columns) = v;
        properties[isRows ? area::horPanes : area::vertPanes] = std::int32_t((isRows ? rows : columns).size());
    }
    if (trusted) {
        for (const auto& [k, v] : o["events"].members()) eventMethods[std::atoi(k.c_str())] = v.string();
        for (const auto& [k, v] : o["commands"].members()) commandMethods[std::atoi(k.c_str())] = v.string();
    }
    for (const auto& c : o["disabled"].items()) disabled.insert(c.integer());
    if (o.has("drag")) dragSignatures = strings(o["drag"]);
    if (o.has("drop")) dropSignatures = strings(o["drop"]);
    pageBreaks = o["pageBreaks"].boolean(); references = o["references"].boolean(); pictures = o["pictures"].boolean(true);
    if (o["edges"].size() == 6) for (std::size_t i = 0; i < 6; ++i) if (const auto& a = o["edges"].items()[i].items(); a.size() == 2) edges[i] = {std::clamp(a[0].integer(-1), -1, 14), a[1].integer() & 0xFFFFFF};
    fitDocument();
}

// ---- registry ------------------------------------------------------------------------------------------------------------------

Registry& Registry::shared() { static Registry r; return r; }
std::shared_ptr<Area> Registry::defaults() { if (!default_) default_ = std::make_shared<Area>(); return default_; }
std::shared_ptr<Area> Registry::create(Area::Kind kind) {
    auto a = std::make_shared<Area>();
    std::shared_ptr<Area> d;
    { std::lock_guard g(mutex_); d = defaults(); }
    {
        std::lock_guard g(d->mutex);
        a->properties = d->properties;
        a->eventMethods = d->eventMethods;
        a->commandMethods = d->commandMethods;
        a->disabled = d->disabled;
        a->dragSignatures = d->dragSignatures;
        a->dropSignatures = d->dropSignatures;
        a->edges = d->edges;
    }
    a->kind = kind;
    a->document.allowUndo = a->get(area::allowUndo) != 0;
    std::lock_guard g(mutex_);
    a->id = next_++;
    areas_[a->id] = a;
    return a;
}
std::shared_ptr<Area> Registry::get(AreaId id) {
    std::lock_guard g(mutex_);
    if (id == 0) return defaults();
    auto i = areas_.find(id);
    return i == areas_.end() ? nullptr : i->second;
}
bool Registry::destroy(AreaId id) { std::shared_ptr<Area> a; std::lock_guard g(mutex_); auto i = areas_.find(id); if (i == areas_.end()) return false; a = std::move(i->second); areas_.erase(i); return true; }
std::vector<AreaId> Registry::ids() { std::lock_guard g(mutex_); std::vector<AreaId> v; for (const auto& a : areas_) v.push_back(a.first); return v; }
void Registry::clear() { std::lock_guard g(mutex_); areas_.clear(); default_.reset(); next_ = 1; }

}  // namespace pv
