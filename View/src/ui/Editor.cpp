// The editor: geometry, input and interaction. Every change goes through the commands layer.
// Parts from 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT).
#include "EditorImpl.h"
#include "ImGuiSkia.h"
#include "core/Text.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace pv::ui {

// ---- public interface -------------------------------------------------------------------------------------------

Editor::Editor(std::shared_ptr<Area> a) : impl_(std::make_unique<EditorImpl>(std::move(a))) {}
Editor::~Editor() = default;
#define LOCK std::lock_guard g(impl_->area->mutex)
void Editor::setViewport(double w, double h, double s) {
    LOCK;
    auto& i = *impl_;
    if (w != i.width || h != i.height || s != i.scale) i.frames = std::max(i.frames, 2);
    i.width = std::max(1.0, w);
    i.height = std::max(1.0, h);
    i.scale = s > 0 ? s : 1;
    i.layout();
}
void Editor::setTheme(bool d, bool c) { LOCK; if (impl_->dark != d || impl_->contrast != c) { impl_->dark = d; impl_->contrast = c; impl_->frames = std::max(impl_->frames, 2); } }
void Editor::setLanguage(const std::string& l) { LOCK; std::string n = l.substr(0, 2) == "ja" ? "ja" : "en"; if (impl_->language != n) { impl_->language = n; impl_->frames = std::max(impl_->frames, 2); } }
bool Editor::handle(const Input& e) { LOCK; return impl_->handle(e); }
bool Editor::render(void* p, int w, int h, std::size_t row) { LOCK; return impl_->render(p, w, h, row); }
void Editor::run(Host& host) {
    auto& i = *impl_;
    for (int n = 0; n < 1000; ++n) {
        EditorImpl::Work w;
        EventInfo e{-1, 0, 0, 0, 0};
        {
            LOCK;
            if (!i.work.empty()) { w = std::move(i.work.front()); i.work.pop_front(); }
            else if (std::exchange(i.scrolled, false)) e.code = event::scrolled;
            else if (std::exchange(i.zoomed, false)) { e.code = event::zoomChanged; e.key = i.area->get(area::zoom); }
            else break;
        }
        if (!w) { fire(host, i.area, e); continue; }
        Err r = w(host);
        if (r == Err::ok || r == Err::cancelled) continue;
        std::string text;
        { LOCK; if (i.area->lastError == r) text = i.area->lastErrorText; }
        LOCK;
        i.work.clear();                                                           // what followed relied on it
        i.say(r, text);
    }
    settle(host, i.area);
    std::int32_t tables = host.tableCount();
    LOCK;
    if (i.tableCount != tables) { i.tableCount = tables; i.states.clear(); }
}
bool Editor::wantsFrame() const {
    LOCK;
    const auto& i = *impl_;
    if (i.frames > 0 || i.area->changes != i.shownChanges || i.area->document.version() != i.shownVersion) return true;
    if (!i.message.empty() && std::chrono::steady_clock::now() > i.messageUntil) return true;
    if (i.drag == EditorImpl::Drag::select || i.drag == EditorImpl::Drag::cells) return !i.cells.contains(i.last);
    return i.area->entry && i.focused && std::chrono::steady_clock::now() - i.caretSince > std::chrono::milliseconds(500);
}
bool Editor::takesText() const { LOCK; return impl_->takesText(); }
bool Editor::typing() const { LOCK; return impl_->area->entry || impl_->dialog || impl_->list == EditorImpl::controlList; }
bool Editor::usesKeyboard() const { LOCK; return impl_->dialog || impl_->list || impl_->menuOpen; }
std::optional<Rect> Editor::caret() const {                                       // before any typing: where the text will appear
    { LOCK; if (impl_->area->entry) return impl_->caretRect(); }
    Pos p;
    { LOCK; p = impl_->area->current; }
    auto r = cellRect(p);
    return r ? std::optional<Rect>({r->x + 3, r->y + 1, 1, std::max(1.0, r->height - 2)}) : std::nullopt;
}
std::string Editor::cursor() const { LOCK; return impl_->cursorName; }
std::string Editor::tooltip() const { LOCK; return impl_->tip; }
Rect Editor::cellsRect() const { LOCK; return impl_->cells; }
std::optional<Rect> Editor::cellRect(Pos p) const {
    LOCK;
    const auto& i = *impl_;
    std::size_t x = std::size_t(i.area->activeColumnPane), y = std::size_t(i.area->activeRowPane);
    if (x >= i.columnAt.size() || y >= i.rowAt.size() || !i.area->document.valid(p)) return {};
    Rect r = i.toView(x, y, i.area->document.cellRect({p.col, p.row, p.col, p.row})), c = i.pane(x, y);
    if (r.right() <= c.x || r.bottom() <= c.y || r.x >= c.right() || r.y >= c.bottom()) return {};
    return r;
}
bool Editor::dragging() const { LOCK; return impl_->drag == EditorImpl::Drag::cells && impl_->moved; }
bool Editor::dragCopies() const { LOCK; return impl_->modifiers & (command | control); }
std::optional<DropPlan> Editor::dropAt(const std::shared_ptr<Area>& from, Point p) {
    std::unique_lock<std::mutex> other;
    if (from && from != impl_->area) other = std::unique_lock(from->mutex);
    LOCK;
    auto& i = *impl_;
    auto h = i.locate(p);
    std::optional<DropPlan> plan;
    if (from) plan = i.dropAt(*from, h, p);
    else if (h.where == EditorImpl::Hit::cell && i.area->get(area::dropAllowed) & 1024) { bool ok = false; for (const auto& s : i.area->dropSignatures) ok |= s == "__OBJECT4D__"; if (ok) plan = DropPlan{4, h.at, h.dx, h.dy}; }
    i.plan = plan;
    if (from) { auto b = from->targets()[0]; i.planShape = {1, 1, b.right - b.left + 1, b.bottom - b.top + 1}; } else i.planShape = {1, 1, 1, 1};
    i.frames = std::max(i.frames, 1);
    return plan;
}
void Editor::endDrop() { LOCK; impl_->plan.reset(); impl_->frames = std::max(impl_->frames, 1); }
#undef LOCK

// ---- set-up ----------------------------------------------------------------------------------------------------------

EditorImpl::EditorImpl(std::shared_ptr<Area> a) : area(std::move(a)) {
    ImGuiContext* previous = ImGui::GetCurrentContext();
    imgui = ImGui::CreateContext();
    ImGui::SetCurrentContext(imgui);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.BackendRendererName = "4d-view-skia";
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
#if defined(__APPLE__)
    io.ConfigMacOSXBehaviors = true;
#endif
    loadPlatformFont(13);
    ImGui::SetCurrentContext(previous);
}
EditorImpl::~EditorImpl() {
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(imgui);
    if (pageTexture) removeTexture(pageTexture);
    ImGui::DestroyContext(imgui);
    ImGui::SetCurrentContext(previous == imgui ? nullptr : previous);
}
void EditorImpl::say(Err e, const std::string& text) {
    if (e == Err::ok || e == Err::cancelled) return;
    std::string k = "error." + std::to_string(int(e)), m = t(k);
    message = m == k ? errorMessage(e) : m;
    if (!text.empty() && text != message && text != errorMessage(e)) message += " " + text;
    messageUntil = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    frames = std::max(frames, 1);
}
void EditorImpl::send(std::int32_t c) { std::int32_t m = eventModifiers(modifiers); later([a = area, c, m](Host& h) { return userCommand(h, a, c, m); }); }
void EditorImpl::step(const char* label, std::function<Err(Area&)> fn) { later([a = area, label, fn = std::move(fn)](Host& h) { return editStep(h, a, label, fn); }); }
void EditorImpl::loadCatalog() {
    catalog = {};
    later([this](Host& h) {
        Catalog c;
        for (std::int32_t i = 1; i <= h.tableCount(); ++i) {
            Catalog::Table k{i, "", {}};
            for (std::int32_t f = 1; f <= h.fieldCount(i); ++f) if (auto n = h.fieldInfo({i, f})) { k.name = n.value.table; if (n.value.type != FieldInfo::Type::blob && n.value.type != FieldInfo::Type::object && n.value.type != FieldInfo::Type::other) k.fields.push_back({f, n.value}); }
            if (!k.fields.empty()) c.tables.push_back(std::move(k));
        }
        c.loaded = true;
        std::lock_guard g(area->mutex);
        catalog = std::move(c);
        frames = std::max(frames, 2);
        return Err::ok;
    });
}

// ---- geometry ------------------------------------------------------------------------------------------------------------

bool EditorImpl::small() const { return area->kind == Area::Kind::form && (width < 110 || height < 56); }
void EditorImpl::layout() {
    menuBar = bars = formula = nameBox = formulaText = columnHead = rowHead = cells = barV = barH = {};
    buttons.clear();
    columnAt.clear();
    rowAt.clear();
    if (small()) return;
    double y = 0;
    if (area->get(area::menuBar) && height > 90) { menuBar = {0, 0, width, 23}; y = 23; }
    // Toolbars side by side, and on a new line when there is no more room.
    static const std::vector<std::pair<std::int32_t, std::vector<std::pair<std::int32_t, int>>>> kBars{
        {area::standardBar, {{100, 0}, {101, 0}, {102, 0}, {0, 0}, {112, 0}, {114, 0}, {0, 0}, {125, 0}, {0, 0}, {3, 0}, {4, 0}, {5, 0}, {0, 0}, {1, 0}, {2, 0}, {0, 0}, {148, 0}, {132, 0}, {133, 0}, {0, 0}, {139, 62}}},
        {area::numbersBar, {{189, 0}, {190, 0}, {191, 0}, {192, 0}, {0, 0}, {160, 112}, {0, 0}, {199, 0}, {200, 0}, {201, 0}}},
        {area::styleBar, {{195, 92}, {193, 118}, {194, 46}, {196, 0}, {197, 0}, {198, 0}}},
        {area::bordersBar, {{203, 0}, {204, 0}, {205, 0}, {206, 0}, {207, 0}, {208, 0}, {0, 0}, {209, 52}, {210, 38}}},
    };
    double x = 4, top = y;
    bool any = false;
    for (const auto& [property, items] : kBars) {
        if (!area->get(property)) continue;
        double w = 8;
        for (auto [c, z] : items) w += !c ? 7 : z ? z + 3 : 25;
        if (any && x + w > width) { x = 4; y += 27; }
        any = true;
        double room = width - 2;
        for (auto [c, z] : items) {
            double b = !c ? 7 : z ? z : 24;
            if (x + b > room && c) { x = 4; y += 27; }                            // a bar wider than the area
            buttons.push_back({c, {x, y + 2, b, 23}, !c ? 2 : z ? 1 : 0});
            x += b + (!c ? 0 : z ? 3 : 1);
        }
        x += 8;
    }
    if (any) y += 27;
    if (y > height * 0.6) { buttons.clear(); y = top; }                           // the cells come first
    bars = {0, top, width, y - top};
    if (area->get(area::formulaBar) && height - y > 70) {
        double h = std::clamp(formulaHeight, 24.0, std::max(24.0, height / 3));
        formula = {0, y, width, h};
        double name = std::min(86.0, width * 0.25);
        nameBox = {4, y + 2, name, 20};
        double from = name + 8;
        for (std::int32_t c : {221, 222, 141}) { buttons.push_back({c == 141 ? -141 : c, {from, y + 1, 22, 22}, 0}); from += 23; }
        formulaText = {from + 2, y + 2, std::max(10.0, width - from - 6), h - 4};
        y += h;
    }
    double right = width, bottom = height;
    if (area->get(area::vertScrollbar) && width > 90) right -= 14;
    if (area->get(area::horScrollbar) && height - y > 60) bottom -= 14;
    double hw = area->get(area::rowHeaders) ? area->get(area::rowHeadersWidth) * k() : 0, hh = area->get(area::columnHeaders) ? area->get(area::columnHeadersHeight) * k() : 0;
    hw = std::min(hw, right * 0.6);
    hh = std::min(hh, std::max(0.0, bottom - y) * 0.6);
    cells = {hw, y + hh, std::max(1.0, right - hw), std::max(1.0, bottom - y - hh)};
    if (hh > 0) columnHead = {hw, y, cells.width, hh};
    if (hw > 0) rowHead = {0, y + hh, hw, cells.height};
    if (right < width) barV = {right, y, 14, bottom - y};
    if (bottom < height) barH = {0, bottom, right, 14};
    area->viewWidth = cells.width;
    area->viewHeight = cells.height;
    for (bool isRows : {false, true}) {
        double at = isRows ? cells.y : cells.x;
        for (const Pane& p : isRows ? area->rows : area->columns) { (isRows ? rowAt : columnAt).push_back(at); at += p.size; }
    }
    area->activeColumnPane = std::clamp(area->activeColumnPane, 0, std::int32_t(columnAt.size()) - 1);
    area->activeRowPane = std::clamp(area->activeRowPane, 0, std::int32_t(rowAt.size()) - 1);
}
Rect EditorImpl::pane(std::size_t i, std::size_t j) const {
    double r = i + 1 < columnAt.size() ? columnAt[i + 1] : cells.right(), b = j + 1 < rowAt.size() ? rowAt[j + 1] : cells.bottom();
    double x = std::min(columnAt[i], cells.right()), y = std::min(rowAt[j], cells.bottom());
    return {x, y, std::max(0.0, std::min(r, cells.right()) - x), std::max(0.0, std::min(b, cells.bottom()) - y)};
}
Range EditorImpl::visible(std::size_t i, std::size_t j) const {
    const Document& d = area->document;
    Rect r = pane(i, j);
    double x = area->columns[i].scroll, y = area->rows[j].scroll;
    return {d.columnAt(x), d.rowAt(y), d.columnAt(x + r.width / k()), d.rowAt(y + r.height / k())};
}
Rect EditorImpl::toView(std::size_t i, std::size_t j, const Rect& r) const { return {columnAt[i] + (r.x - area->columns[i].scroll) * k(), rowAt[j] + (r.y - area->rows[j].scroll) * k(), r.width * k(), r.height * k()}; }
std::size_t EditorImpl::paneIndex(bool isRows, double at) const { const auto& v = isRows ? rowAt : columnAt; std::size_t i = 0; while (i + 1 < v.size() && at >= v[i + 1]) ++i; return i; }
Pos EditorImpl::cellAt(std::size_t i, std::size_t j, Point p) const {
    const Document& d = area->document;
    Pos c{d.columnAt(area->columns[i].scroll + (p.x - columnAt[i]) / k()), d.rowAt(area->rows[j].scroll + (p.y - rowAt[j]) / k())};
    for (const Range& m : d.sheet().merged) if (m.contains(c)) return {m.left, m.top};
    return c;
}
Rect EditorImpl::splitHandle(bool isRows) const {
    if (isRows) return barV.height > 30 ? Rect{barV.x + 1, barV.y + 1, 12, 6} : Rect{};
    return barH.width > 60 ? Rect{barH.x + 1, barH.y + 1, 6, 12} : Rect{};
}
// The part of the scroll bar beside a pane. It covers the cells in use and a view more, as the whole sheet would leave a tiny thumb.
Rect EditorImpl::thumb(bool isRows, std::size_t i, double* unit) const {
    const Rect& bar = isRows ? barV : barH;
    if (bar.width <= 0 || (isRows ? area->rows : area->columns)[i].lockScroll) return {};
    Rect p = isRows ? pane(0, i) : pane(i, 0);
    double from = isRows ? p.y : p.x, size = (isRows ? p.height : p.width);
    if (size < 24) return {};
    const Document& d = area->document;
    Range u = d.used(false);
    double at = (isRows ? area->rows : area->columns)[i].scroll, room = size / k();
    double end = isRows ? d.rowTop(d.sheet().rows + 1) : d.columnLeft(d.sheet().columns + 1), used = u.left ? (isRows ? d.rowTop(u.bottom + 1) : d.columnLeft(u.right + 1)) : 0;
    double total = std::min(end + room / 2, std::max({used + room, at + room, room * 2}));
    double length = std::max(20.0, size * std::min(1.0, room / total));
    double per = (total - room) / std::max(1.0, size - length);                    // sheet pixels for one point of the bar
    if (unit) *unit = per;
    double t = from + (per > 0 ? at / per : 0);
    t = std::min(t, from + size - length);
    return isRows ? Rect{bar.x + 3, t, 8, length} : Rect{t, bar.y + 3, length, 8};
}

EditorImpl::Hit EditorImpl::locate(Point p) const {
    Hit h;
    const Document& d = area->document;
    for (std::size_t n = 0; n < buttons.size(); ++n) if (buttons[n].kind != 2 && buttons[n].box.contains(p)) { h.where = Hit::button; h.index = int(n); return h; }
    if (nameBox.contains(p)) { h.where = Hit::name; return h; }
    if (formulaText.contains(p)) { h.where = Hit::formula; return h; }
    if (formula.height > 0 && std::fabs(p.y - formula.bottom()) < 3) { h.where = Hit::formulaEdge; return h; }
    if (splitHandle(true).contains(p)) { h.where = Hit::newRows; return h; }
    if (splitHandle(false).contains(p)) { h.where = Hit::newColumns; return h; }
    if (columnAt.empty() || p.x < 0 || p.y < 0 || p.x >= width || p.y >= height) return h;
    h.i = paneIndex(false, p.x);
    h.j = paneIndex(true, p.y);
    if (p.y >= columnHead.y && p.y > formula.bottom() && p.x > cells.x) for (std::size_t n = 1; n < columnAt.size(); ++n) if (std::fabs(p.x - columnAt[n]) <= 3 && !area->columns[n - 1].lockSplitter) { h.where = Hit::splitColumns; h.index = int(n); return h; }
    if (p.y > cells.y) for (std::size_t n = 1; n < rowAt.size(); ++n) if (std::fabs(p.y - rowAt[n]) <= 3 && !area->rows[n - 1].lockSplitter) { h.where = Hit::splitRows; h.index = int(n); return h; }
    if (barV.width > 0 && p.x >= barV.x) { if (p.y >= cells.y && p.y < cells.bottom()) h.where = Hit::scrollV; return h; }
    if (barH.width > 0 && p.y >= barH.y) { if (p.x >= cells.x && p.x < cells.right()) h.where = Hit::scrollH; return h; }
    auto edge = [&](bool isRows, std::int32_t c) -> std::int32_t {                 // the line whose lower or right side is near
        double at = isRows ? toView(0, h.j, {0, d.rowTop(c), 0, 0}).y : toView(h.i, 0, {d.columnLeft(c), 0, 0, 0}).x, to = isRows ? toView(0, h.j, {0, d.rowTop(c + 1), 0, 0}).y : toView(h.i, 0, {d.columnLeft(c + 1), 0, 0, 0}).x, q = isRows ? p.y : p.x;
        if (to - q <= 4 && q - to <= 4) return c;
        if (q - at <= 3 && c > 1 && to - at > 10) return c - 1;
        return 0;
    };
    if (columnHead.contains(p)) {
        h.at = {d.columnAt(area->columns[h.i].scroll + (p.x - columnAt[h.i]) / k()), 0};
        h.where = Hit::columnHeader;
        if (area->get(area::resizableColumns)) if (std::int32_t c = edge(false, h.at.col)) { h.where = Hit::columnEdge; h.at.col = c; }
        return h;
    }
    if (rowHead.contains(p)) {
        h.at = {0, d.rowAt(area->rows[h.j].scroll + (p.y - rowAt[h.j]) / k())};
        h.where = Hit::rowHeader;
        if (area->get(area::resizableRows)) if (std::int32_t c = edge(true, h.at.row)) { h.where = Hit::rowEdge; h.at.row = c; }
        return h;
    }
    if (p.x < cells.x && p.y < cells.y && p.y >= columnHead.y && columnHead.height > 0 && rowHead.width > 0) { h.where = Hit::corner; return h; }
    if (!cells.contains(p)) return h;
    double x = area->columns[h.i].scroll + (p.x - columnAt[h.i]) / k(), y = area->rows[h.j].scroll + (p.y - rowAt[h.j]) / k();
    if (area->pictures && !area->entry) {
        const auto& v = d.sheet().pictures;
        auto box = [&](const FloatingPicture& f) { return Rect{d.columnLeft(f.anchor.col) + f.dx, d.rowTop(f.anchor.row) + f.dy, f.width, f.height}; };
        if (picture >= 0 && picture < int(v.size()) && !v[std::size_t(picture)].locked) {
            Rect b = toView(h.i, h.j, box(v[std::size_t(picture)]));
            for (int n = 0; n < 8; ++n) {
                static const double at[8][2] = {{0, 0}, {.5, 0}, {1, 0}, {1, .5}, {1, 1}, {.5, 1}, {0, 1}, {0, .5}};
                if (std::fabs(b.x + b.width * at[n][0] - p.x) <= 5 && std::fabs(b.y + b.height * at[n][1] - p.y) <= 5) { h.where = Hit::picture; h.index = picture; h.dx = n + 1; return h; }
            }
        }
        for (std::size_t n = v.size(); n-- > 0;) if (!v[n].background && box(v[n]).contains({x, y})) { h.where = Hit::picture; h.index = int(n); h.at = {d.columnAt(x), d.rowAt(y)}; return h; }
    }
    h.where = Hit::cell;
    h.at = cellAt(h.i, h.j, p);
    h.dx = x - d.columnLeft(h.at.col);
    h.dy = y - d.rowTop(h.at.row);
    return h;
}

// ---- selection ----------------------------------------------------------------------------------------------------------------

bool EditorImpl::allows(bool isRows) const { int m = area->get(area::selectMode); return isRows ? (m >= 1 && m <= 3) || m >= 8 : (m >= 4 && m <= 6) || m >= 8; }
Range EditorImpl::whole(bool isRows, std::int32_t a, std::int32_t b) const { const Sheet& s = area->document.sheet(); return isRows ? Range{1, std::min(a, b), s.columns, std::max(a, b)} : Range{std::min(a, b), 1, std::max(a, b), s.rows}; }
Range EditorImpl::between(Pos a, Pos b) const {
    int m = area->get(area::selectMode);
    if (m == 1 || m == 4 || m == 7) a = b;
    if (m >= 1 && m <= 3) return whole(true, a.row, b.row);
    if (m >= 4 && m <= 6) return whole(false, a.col, b.col);
    Range r{std::min(a.col, b.col), std::min(a.row, b.row), std::max(a.col, b.col), std::max(a.row, b.row)};
    for (bool again = true; again;) { again = false; for (const Range& k : area->document.sheet().merged) if (k.meets(r) && !r.contains(k)) { r = {std::min(r.left, k.left), std::min(r.top, k.top), std::max(r.right, k.right), std::max(r.bottom, k.bottom)}; again = true; } }
    return r;
}
int EditorImpl::triggerOf(int clicks, std::uint32_t m) const {
    int b = m & option ? 32 : m & (command | control) ? 128 : m & shift ? 512 : 8;
    return clicks >= 2 ? b * 2 : b;
}
Pos EditorImpl::next(Pos p, int dx, int dy) const {                              // over hidden lines and merged cells; stays at the edge
    const Document& d = area->document;
    Pos q = p;
    for (const Range& m : d.sheet().merged) if (m.contains(p)) { if (dx > 0) q.col = m.right; if (dy > 0) q.row = m.bottom; }
    do { q.col += dx; } while (dx && q.col >= 1 && q.col <= d.sheet().columns && !d.columnWidth(q.col));
    do { q.row += dy; } while (dy && q.row >= 1 && q.row <= d.sheet().rows && !d.rowHeight(q.row));
    if (!d.valid(q)) return p;
    for (const Range& m : d.sheet().merged) if (m.contains(q)) return {m.left, m.top};
    return q;
}
Pos EditorImpl::within(Pos p, int dx, int dy) const {
    std::vector<Range> v = area->selection.ranges();
    std::size_t i = 0;
    while (i < v.size() && !v[i].contains(p)) ++i;
    if (i == v.size()) return v.empty() ? p : Pos{v[0].left, v[0].top};
    bool forward = dx + dy > 0;
    Range r = v[i];
    if (dx) { p.col += dx; if (p.col > r.right) { p.col = r.left; ++p.row; } if (p.col < r.left) { p.col = r.right; --p.row; } }
    else { p.row += dy; if (p.row > r.bottom) { p.row = r.top; ++p.col; } if (p.row < r.top) { p.row = r.bottom; --p.col; } }
    if (r.contains(p)) return p;
    r = v[(i + (forward ? 1 : v.size() - 1)) % v.size()];
    return forward ? Pos{r.left, r.top} : Pos{r.right, r.bottom};
}

// ---- input -------------------------------------------------------------------------------------------------------------------------

bool EditorImpl::handle(const Input& e) {
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(imgui);
    struct Restore { ImGuiContext* c; ~Restore() { ImGui::SetCurrentContext(c); } } restore{previous};
    ImGuiIO& io = ImGui::GetIO();
    if (area->dialog) openDialog(std::exchange(area->dialog, 0));
    layout();
    bool used = true, overlay = dialog || list || menuOpen;
    modifiers = e.modifiers;
    using T = Input::Type;
    if (e.type != T::mouseMove || overlay || menuBar.contains(e.at)) frames = std::max(frames, 3);
    // ImGui swaps Ctrl and Cmd itself on macOS.
#if defined(__APPLE__)
    io.AddKeyEvent(ImGuiMod_Super, e.modifiers & command);
    io.AddKeyEvent(ImGuiMod_Ctrl, e.modifiers & control);
#else
    io.AddKeyEvent(ImGuiMod_Ctrl, e.modifiers & command);
#endif
    io.AddKeyEvent(ImGuiMod_Shift, e.modifiers & shift);
    auto toImGui = [&] { io.AddMousePosEvent(float(e.at.x * scale), float(e.at.y * scale)); };
    switch (e.type) {
        case T::mouseDown:
            toImGui();
            if (!e.right) io.AddMouseButtonEvent(0, true);
            if (!focused) { focused = true; io.AddFocusEvent(true); later([a = area](Host& h) { fire(h, a, {event::gettingFocus, 0, 0, 0, 0}); return Err::ok; }); }
            if (small()) { drag = Drag::chrome; break; }
            if (overlay || menuBar.contains(e.at)) { drag = Drag::chrome; if (!overlay && area->entry) finish(0, 0, false); }
            else mouseDown(e);
            break;
        case T::mouseMove:
            toImGui();
            last = e.at;
            if (drag == Drag::none) { if (overlay || menuBar.contains(e.at) || small()) { cursorName = "arrow"; tip.clear(); } else hover(e.at); }
            else if (drag != Drag::chrome) mouseMove(e);
            break;
        case T::mouseUp:
            toImGui();
            last = e.at;
            if (!e.right) io.AddMouseButtonEvent(0, false);
            if (small()) { if (drag == Drag::chrome) send(20); }
            else if (drag != Drag::none && drag != Drag::chrome) mouseUp(e);
            else if (e.right && !overlay && drag == Drag::none) mouseUp(e);
            drag = Drag::none;
            break;
        case T::wheel:
            if (overlay) { io.AddMouseWheelEvent(float(e.dx / 40), float(e.dy / 40)); break; }
            if (small()) return false;
            wheel(e);
            break;
        case T::magnify: if (!overlay && !small()) { magnified *= e.dy; zoomTo(area->get(area::zoom) * magnified, e.at); } break;
        case T::smartZoom: if (!overlay && !small()) smartZoom(e.at); break;
        case T::text:
            if (overlay) {
                if (e.modifiers & command) {                              // shortcuts of a field reach ImGui as keys
                    static const std::pair<char16_t, ImGuiKey> keys[] = {{u'a', ImGuiKey_A}, {u'c', ImGuiKey_C}, {u'v', ImGuiKey_V}, {u'x', ImGuiKey_X}, {u'z', ImGuiKey_Z}};
                    for (auto [c, n] : keys) if (!e.text.empty() && e.text[0] == c) { io.AddKeyEvent(n, true); io.AddKeyEvent(n, false); }
                } else {
                    for (std::size_t i = 0; i < e.text.size(); ++i) { char32_t c = e.text[i]; if (c >= 0xD800 && c < 0xDC00 && i + 1 < e.text.size()) c = 0x10000 + ((c - 0xD800) << 10) + (e.text[++i] - 0xDC00); io.AddInputCharacter(c); }
                    if (e.text == u" ") { io.AddKeyEvent(ImGuiKey_Space, true); io.AddKeyEvent(ImGuiKey_Space, false); }
                }
                break;
            }
            if (e.modifiers & command) { used = shortcut(e); break; }
            typed(e);
            break;
        case T::marked:
            if (overlay) { used = false; break; }
            if (!area->entry && !e.text.empty()) later([a = area](Host& h) { if (a->get(area::inputTrigger) & trigger::inputKey) { std::u16string none; beginEntry(h, a, &none, false); } return Err::ok; });
            later([this, e](Host&) {
                std::lock_guard g(area->mutex);
                if (!area->entry) return Err::ok;
                if (marked.empty() && !e.text.empty() && area->entry->anchor != area->entry->caret) insert(u"");      // replaces the selection
                marked = e.text;
                markedCaret = std::clamp<std::int32_t>(e.caretInMarked, 0, std::int32_t(marked.size()));
                frames = std::max(frames, 2);
                return Err::ok;
            });
            break;
        case T::key:
            if (overlay) {
                static const std::map<Key, ImGuiKey> keys{{Key::backspace, ImGuiKey_Backspace}, {Key::del, ImGuiKey_Delete}, {Key::left, ImGuiKey_LeftArrow}, {Key::right, ImGuiKey_RightArrow}, {Key::up, ImGuiKey_UpArrow}, {Key::down, ImGuiKey_DownArrow},
                    {Key::home, ImGuiKey_Home}, {Key::end, ImGuiKey_End}, {Key::pageUp, ImGuiKey_PageUp}, {Key::pageDown, ImGuiKey_PageDown}, {Key::enter, ImGuiKey_Enter}, {Key::keypadEnter, ImGuiKey_KeypadEnter}, {Key::escape, ImGuiKey_Escape}, {Key::tab, ImGuiKey_Tab}};
                if (auto i = keys.find(e.key); i != keys.end()) { io.AddKeyEvent(i->second, true); io.AddKeyEvent(i->second, false); }
                break;
            }
            used = key(e);
            break;
        case T::focusIn:
            io.AddFocusEvent(true);
            if (!focused) later([a = area](Host& h) { fire(h, a, {event::gettingFocus, 0, 0, 0, 0}); return Err::ok; });
            focused = true;
            break;
        case T::focusOut:
            io.AddFocusEvent(false);
            cancelDrag();
            if (area->entry) finish(0, 0, false);
            if (focused) later([a = area](Host& h) { fire(h, a, {event::losingFocus, 0, 0, 0, 0}); return Err::ok; });
            focused = false;
            break;
    }
    if (e.type != T::magnify) magnified = 1;
    return used;
}
void EditorImpl::hover(Point p) {
    Hit h = locate(p);
    std::string before = tip;
    tip.clear();
    cursorName = "arrow";
    switch (h.where) {
        case Hit::cell: {
            cursorName = "cross";
            if (area->entry && !area->entry->bar && entryBox().contains(p)) cursorName = "ibeam";
            else if (const Cell* c = area->document.cell(h.at); c && c->extra && c->extra->control.type) cursorName = "arrow";
            else if (area->get(area::dragTrigger) & triggerOf(1, modifiers) && area->selection.contains(h.at)) cursorName = "move";
            break;
        }
        case Hit::columnEdge: case Hit::splitColumns: case Hit::newColumns: cursorName = "resize-ew"; break;
        case Hit::rowEdge: case Hit::splitRows: case Hit::newRows: case Hit::formulaEdge: cursorName = "resize-ns"; break;
        case Hit::formula: cursorName = "ibeam"; break;
        case Hit::picture: cursorName = h.dx > 0 && h.index == picture && h.at.col == 0 ? "cross" : "move"; break;
        case Hit::button: { std::int32_t c = buttons[std::size_t(h.index)].command; tip = c == -141 ? t("bar.functions") : commandName(language, c); break; }
        default: break;
    }
    if (tip != before) frames = std::max(frames, 2);
}

// ---- mouse ------------------------------------------------------------------------------------------------------------------------------

void EditorImpl::cancelDrag() { if (drag == Drag::chrome) return; drag = Drag::none; preview.reset(); plan.reset(); waitingSelect = false; }
void EditorImpl::mouseDown(const Input& e) {
    start = last = e.at;
    moved = false;
    preview.reset();
    Hit h = locate(e.at);
    pressed = h;
    if (h.where == Hit::button && !e.right) {
        const Button& b = buttons[std::size_t(h.index)];
        drag = Drag::chrome;
        if (b.command == -141) { if (area->enterable) openList(functionList, {b.box.x, b.box.bottom()}); return; }
        if (!state(b.command).enabled) return;
        if (b.command == 209 || b.command == 210 || b.command == 139 || b.kind == 1) { openList(b.command, {b.box.x, b.box.bottom()}); return; }
        send(b.command);
        return;
    }
    if (h.where == Hit::name) { drag = Drag::chrome; send(129); return; }
    if (h.where == Hit::formula) {
        if (e.right) return;
        if (!area->entry) later([a = area](Host& h2) { beginEntry(h2, a, nullptr, true); return Err::ok; });
        later([this, e](Host&) { std::lock_guard g(area->mutex); if (area->entry) { area->entry->bar = true; if (e.clicks == 2) { setCaret(0, false); setCaret(std::int32_t(area->entry->text.size()), true); } else setCaret(entryIndex(e.at, true), e.modifiers & shift); } return Err::ok; });
        drag = Drag::text;
        return;
    }
    if (h.where == Hit::formulaEdge) { drag = Drag::formulaEdge; return; }
    if ((e.right && !menuBar.contains(e.at) && e.at.y < formula.bottom()) || (e.right && bars.contains(e.at))) { drag = Drag::chrome; openList(barMenu, e.at); return; }
    if (h.where == Hit::none) return;
    if (h.where == Hit::scrollV || h.where == Hit::scrollH) {
        bool isRows = h.where == Hit::scrollV;
        std::size_t n = isRows ? h.j : h.i;
        Rect m = thumb(isRows, n);
        if (m.width <= 0) return;
        double at = isRows ? e.at.y - m.y : e.at.x - m.x, size = isRows ? m.height : m.width;
        if (at < 0 || at > size) { scrollBy(isRows, n, (at < 0 ? -1 : 1) * area->paneSize(isRows, n) / k() * 0.9); scrolled = true; return; }
        grab = (isRows ? area->rows : area->columns)[n].scroll;
        drag = Drag::scroll;
        return;
    }
    if (h.where == Hit::newColumns || h.where == Hit::newRows || h.where == Hit::splitColumns || h.where == Hit::splitRows) {
        bool isRows = h.where == Hit::newRows || h.where == Hit::splitRows;
        if (h.where == Hit::splitColumns && e.clicks == 2) { area->columns.erase(area->columns.begin() + h.index); area->properties[area::vertPanes] = std::int32_t(area->columns.size()); ++area->changes; layout(); return; }
        if (h.where == Hit::splitRows && e.clicks == 2) { area->rows.erase(area->rows.begin() + h.index); area->properties[area::horPanes] = std::int32_t(area->rows.size()); ++area->changes; layout(); return; }
        drag = isRows ? Drag::splitRows : Drag::splitColumns;
        sizing = isRows ? e.at.y : e.at.x;
        return;
    }
    if (h.where == Hit::cell && area->entry && !e.right) {
        if (!area->entry->bar && entryBox().contains(e.at)) { if (e.clicks == 2) { const auto& s = area->entry->text; std::int32_t a = entryIndex(e.at, false), b = a; while (a > 0 && s[std::size_t(a - 1)] > u' ') --a; while (b < std::int32_t(s.size()) && s[std::size_t(b)] > u' ') ++b; setCaret(a, false); setCaret(b, true); } else setCaret(entryIndex(e.at, false), e.modifiers & shift); drag = Drag::text; return; }
        if (canPoint()) { anchor = h.at; point({h.at.col, h.at.row, h.at.col, h.at.row}); drag = Drag::reference; return; }
    }
    if (h.where == Hit::columnEdge || h.where == Hit::rowEdge) {
        bool isRows = h.where == Hit::rowEdge;
        std::int32_t n = isRows ? h.at.row : h.at.col;
        if (e.clicks == 2) { later([a = area, isRows, n](Host& host) { return resizeLines(host, a, isRows, n, isRows ? a->document.sheet().defaultHeight : a->document.sheet().defaultWidth); }); return; }
        drag = isRows ? Drag::rowSize : Drag::columnSize;
        double edge = isRows ? toView(0, h.j, {0, area->document.rowTop(n + 1), 0, 0}).y : toView(h.i, 0, {area->document.columnLeft(n + 1), 0, 0, 0}).x;
        grab = edge - (isRows ? e.at.y : e.at.x);
        sizing = edge;
        return;
    }
    // From here on 4D's method may refuse what follows.
    EventInfo info{e.right ? event::rightClicked : event::clicked, eventModifiers(e.modifiers), h.at.col, h.at.row, 0};
    if (h.where != Hit::cell && h.where != Hit::columnHeader && h.where != Hit::rowHeader && h.where != Hit::corner && h.where != Hit::picture) return;
    drag = Drag::control;                                                         // until press decides
    later([this, e, h, info](Host& host) {
        if (Err r = validateEntry(host, area); r != Err::ok) { drag = Drag::none; return r; }
        if (e.clicks == 1 || e.right) { if (fire(host, area, info)) { drag = Drag::none; return Err::ok; } }
        else if (fire(host, area, {event::doubleClicked, info.modifiers, info.column, info.row, 0})) { drag = Drag::none; return Err::ok; }
        std::lock_guard g(area->mutex);
        drag = Drag::none;
        frames = std::max(frames, 2);
        press(e, h);
        return Err::ok;
    });
}
void EditorImpl::press(const Input& e, const Hit& h) {
    area->activeColumnPane = std::int32_t(h.i);
    area->activeRowPane = std::int32_t(h.j);
    std::int32_t m = eventModifiers(e.modifiers);
    if (h.where != Hit::picture) picture = -1;
    if (h.where == Hit::cell) { pressCell(e, h); return; }
    if (h.where == Hit::picture) {
        if (picture != h.index || !(h.dx > 0)) { picture = h.index; pictureHandle = 0; } else pictureHandle = h.at.col == 0 ? int(h.dx) : 0;
        const FloatingPicture& f = area->document.sheet().pictures[std::size_t(picture)];
        if (e.clicks == 2 && !e.right) { openDialog(pictureDialog); return; }
        if (f.locked || !area->enterable || e.right) return;
        pictureFrom = pictureTo = {area->document.columnLeft(f.anchor.col) + f.dx, area->document.rowTop(f.anchor.row) + f.dy, f.width, f.height};
        drag = Drag::picture;
        return;
    }
    if (h.where == Hit::corner) {
        if (area->get(area::selectMode) < 8) return;
        Selection s;
        s.set(area->document.all());
        later([a = area, s, m](Host& host) { return changeSelection(host, a, s, m); });
        return;
    }
    bool isRows = h.where == Hit::rowHeader;
    std::int32_t n = isRows ? h.at.row : h.at.col;
    if (e.clicks == 2) { later([a = area, isRows, n](Host& host) { return autoSize(host, a, isRows, n, n); }); return; }
    if (!isRows && !e.right && area->get(area::headersSort) && !(e.modifiers & (shift | command))) {
        int s = area->get(area::headersSort), order = s == 1 ? (area->sortedColumn == n && area->sortOrder == 2 ? 3 : 2) : s;
        if (area->document.sheet().dynamic.active()) { later([a = area, n, order](Host& host) { return sortColumn(host, a, n, order); }); return; }
    }
    if (!allows(isRows)) return;
    int mode = area->get(area::selectMode);
    Range r = whole(isRows, n, n);
    if (e.right && area->selection.contains(r)) return;
    if (area->get(area::dragTrigger) & triggerOf(e.clicks, e.modifiers) && area->selection.contains(r) && mayDrag(*area)) { drag = Drag::cells; waitingSelect = true; later([this, h, m](Host& host) { if (startDrag(host, area, h.at, h.dx, h.dy, m)) drag = Drag::none; return Err::ok; }); return; }
    Selection s;
    bool add = e.modifiers & (command | control) && (mode == 3 || mode == 6 || mode == 9);
    if (e.modifiers & shift && mode != 1 && mode != 4) { r = whole(isRows, isRows ? area->current.row : area->current.col, n); s.set(r); }
    else {
        anchor = {isRows ? 1 : n, isRows ? n : 1};
        if (add) { s = area->selection; if (s.contains(r)) s.remove(r); else s.add(r); } else s.set(r);
    }
    base = add ? area->selection : Selection{};
    Pos to{isRows ? area->document.columnAt(area->columns[h.i].scroll) : n, isRows ? n : area->document.rowAt(area->rows[h.j].scroll)};
    bool keep = e.modifiers & shift;
    later([a = area, to, s, m, keep](Host& host) { if (!keep) if (Err x = goTo(host, a, to, m, false); x != Err::ok) return x; return changeSelection(host, a, s, m); });
    if (!e.right) drag = Drag::select;
}
void EditorImpl::pressCell(const Input& e, const Hit& h) {
    std::int32_t m = eventModifiers(e.modifiers);
    Pos p = h.at;
    Document& d = area->document;
    int g = triggerOf(e.clicks, e.modifiers), mode = area->get(area::selectMode);
    if (e.right) { if (!area->selection.contains(p) && !(area->current == p)) later([a = area, p, m](Host& host) { return goTo(host, a, p, m); }); return; }
    if (const Cell* c = d.cell(p); c && c->extra && c->extra->control.type && area->enterable && !(e.modifiers & (option | command))) {
        controlAt = p;
        int type = c->extra->control.type;
        std::string name = c->extra->control.variable;
        if (type <= 3) { drag = Drag::control; later([a = area, p, m](Host& host) { return goTo(host, a, p, m); }); return; }
        controlText = d.display(p);
        Rect r = toView(h.i, h.j, d.cellRect({p.col, p.row, p.col, p.row}));
        Point at{r.x, r.bottom()};
        later([this, name, p, at, m](Host& host) {
            if (Err x = goTo(host, area, p, m); x != Err::ok) return x;
            { std::lock_guard g2(area->mutex); if (!area->document.allowsVariable(name)) return Err::untrusted; }
            std::vector<std::string> v;
            std::int32_t n = std::min(10000, host.arraySize(name));
            if (n > 0) for (const Value& x : host.readArray(name, 1, n).items) { Style none; std::lock_guard g2(area->mutex); v.push_back(area->document.displayValue(x, none)); }
            std::lock_guard g2(area->mutex);
            controlItems = std::move(v);
            openList(controlList, at);
            return Err::ok;
        });
        return;
    }
    if (area->get(area::inputTrigger) & g) {
        later([a = area, p, m](Host& host) { if (Err x = goTo(host, a, p, m); x != Err::ok) return x; beginEntry(host, a, nullptr, false); return Err::ok; });
        return;
    }
    if (area->get(area::dragTrigger) & g && area->selection.contains(p) && mayDrag(*area)) {
        drag = Drag::cells;
        waitingSelect = true;                                                     // a click without a move selects as usual
        later([this, h, m](Host& host) { if (startDrag(host, area, h.at, h.dx, h.dy, m)) drag = Drag::none; return Err::ok; });
        return;
    }
    if (!(area->get(area::selectTrigger) & g)) return;
    if (e.modifiers & shift && mode != 1 && mode != 4 && mode != 7 && mode) {
        anchor = area->current;
        base = {};
        Selection s;
        s.set(between(anchor, p));
        later([a = area, s, m](Host& host) { return changeSelection(host, a, s, m); });
    } else if (e.modifiers & (command | control) && (mode == 3 || mode == 6 || mode == 9)) {
        anchor = p;
        Range r = between(p, p);
        base = area->selection;
        if (base.empty()) base.set(between(area->current, area->current));
        Selection s = base;
        // Edit > Move: the cells to move, then the cell to move them to.
        area->moveSource = base.ranges().size() == 1 ? base.ranges()[0] : Range{};
        area->moveTarget = p;
        if (s.contains(r)) { s.remove(r); base = s; } else s.add(r);
        later([a = area, p, s, m](Host& host) { if (Err x = goTo(host, a, p, m, false); x != Err::ok) return x; return changeSelection(host, a, s, m); });
    } else {
        anchor = p;
        base = {};
        bool gain = area->get(area::inputTrigger) & trigger::inputGain;
        later([a = area, p, m, gain](Host& host) { if (Err x = goTo(host, a, p, m); x != Err::ok) return x; if (gain) beginEntry(host, a, nullptr, false); return Err::ok; });
    }
    if (mode) drag = Drag::select;
}
std::optional<DropPlan> EditorImpl::dropAt(Area& from, const Hit& h, Point p) const {
    if (!mayDrop(from, *area) || columnAt.empty()) return {};
    if (h.where != Hit::cell && h.where != Hit::columnHeader && h.where != Hit::rowHeader && h.where != Hit::corner) return {};
    Range s = from.targets()[0];
    const Sheet& f = from.document.sheet();
    bool rows_ = s.left == 1 && s.right == f.columns, columns_ = s.top == 1 && s.bottom == f.rows;
    DropPlan d;
    d.at = {std::max(1, h.at.col), std::max(1, h.at.row)};
    d.dx = h.dx;
    d.dy = h.dy;
    if (rows_ && columns_) { d.action = 1; d.at = {1, 1}; return d; }
    int mode = area->get(area::dropMode);
    // Near an edge between two cells: insert there.
    Rect c = toView(h.i, h.j, area->document.cellRect({d.at.col, d.at.row, d.at.col, d.at.row}));
    double left = p.x - c.x, right = c.right() - p.x, top = p.y - c.y, bottom = c.bottom() - p.y;
    double nearX = std::min(left, right), nearY = std::min(top, bottom);
    bool insert = mode == 1 || (mode == 0 && (rows_ ? nearY < 5 : columns_ ? nearX < 5 : std::min(nearX, nearY) < 4));
    if (insert) {
        if (rows_ || (!columns_ && nearY <= nearX)) { if (bottom < top) ++d.at.row; } else if (right < left) ++d.at.col;
        if (!area->document.valid(d.at)) return {};
        d.action = rows_ ? 5 : columns_ ? 7 : nearY <= nearX ? 2 : 3;
    } else d.action = rows_ ? 6 : columns_ ? 8 : 4;
    return d;
}
void EditorImpl::mouseMove(const Input& e) {
    if (std::hypot(e.at.x - start.x, e.at.y - start.y) > 3) moved = true;
    frames = std::max(frames, 1);
    auto inSheet = [&] { return Point{std::clamp(e.at.x, cells.x, cells.right() - 1), std::clamp(e.at.y, cells.y, cells.bottom() - 1)}; };
    switch (drag) {
        case Drag::select: case Drag::reference: {
            if (!moved && !preview) break;
            Point p = inSheet();
            Pos c = cellAt(paneIndex(false, p.x), paneIndex(true, p.y), p);
            if (drag == Drag::reference) { point(between(anchor, c)); break; }
            Range r = pressed.where == Hit::columnHeader ? whole(false, anchor.col, c.col) : pressed.where == Hit::rowHeader ? whole(true, anchor.row, c.row) : between(anchor, c);
            Selection s = base;
            s.add(r);
            if (!preview && r == between(anchor, anchor) && pressed.where == Hit::cell) break;
            preview = s;
            break;
        }
        case Drag::cells: if (moved) { cursorName = "move"; plan = dropAt(*area, locate(e.at), e.at); Range b = area->targets()[0]; planShape = {1, 1, b.right - b.left + 1, b.bottom - b.top + 1}; } break;
        case Drag::columnSize: sizing = e.at.x + grab; break;
        case Drag::rowSize: sizing = e.at.y + grab; break;
        case Drag::splitColumns: sizing = e.at.x; break;
        case Drag::splitRows: sizing = e.at.y; break;
        case Drag::formulaEdge: formulaHeight = std::clamp(e.at.y - formula.y, 24.0, height / 3); layout(); break;
        case Drag::scroll: {
            bool isRows = pressed.where == Hit::scrollV;
            std::size_t n = isRows ? pressed.j : pressed.i;
            double per = 0;
            thumb(isRows, n, &per);
            double before = (isRows ? area->rows : area->columns)[n].scroll;
            area->scrollTo(isRows, n, grab + (isRows ? e.at.y - start.y : e.at.x - start.x) * per);
            scrolled |= before != (isRows ? area->rows : area->columns)[n].scroll;
            break;
        }
        case Drag::text: if (area->entry) setCaret(entryIndex(e.at, area->entry->bar), true); break;
        case Drag::picture: {
            double dx = (e.at.x - start.x) / k(), dy = (e.at.y - start.y) / k();
            Rect r = pictureFrom;
            if (!pictureHandle) { r.x = std::max(0.0, r.x + dx); r.y = std::max(0.0, r.y + dy); }
            else {
                int n = pictureHandle - 1;
                bool l = n == 0 || n == 6 || n == 7, R = n >= 2 && n <= 4, T = n <= 2, B = n >= 4 && n <= 6;
                if (l) { dx = std::min(dx, r.width - 4); r.x += dx; r.width -= dx; }
                if (R) r.width = std::max(4.0, r.width + dx);
                if (T) { dy = std::min(dy, r.height - 4); r.y += dy; r.height -= dy; }
                if (B) r.height = std::max(4.0, r.height + dy);
                if (e.modifiers & shift && (n % 2 == 0) && pictureFrom.width > 0) r.height = r.width * pictureFrom.height / pictureFrom.width;
            }
            pictureTo = r;
            break;
        }
        default: break;
    }
}
void EditorImpl::mouseUp(const Input& e) {
    std::int32_t m = eventModifiers(e.modifiers);
    auto done = std::exchange(drag, Drag::none);
    frames = std::max(frames, 2);
    if (e.right) {
        Hit h = locate(e.at);
        if (h.where == Hit::cell || h.where == Hit::columnHeader || h.where == Hit::rowHeader || h.where == Hit::corner || h.where == Hit::picture)
            later([this, h, m, at = e.at](Host& host) { if (!fire(host, area, {event::contextualClick, m, h.at.col, h.at.row, 0})) { std::lock_guard g(area->mutex); openList(h.where == Hit::columnHeader || h.where == Hit::rowHeader ? headerMenu : cellMenu, at); } return Err::ok; });
        return;
    }
    switch (done) {
        case Drag::select: if (preview) { Selection s = *preview; preview.reset(); later([a = area, s, m](Host& host) { return changeSelection(host, a, s, m); }); } break;
        case Drag::cells: {
            auto p = std::exchange(plan, std::nullopt);
            if (!moved) { if (pressed.where == Hit::cell) later([a = area, at = pressed.at, m](Host& host) { return goTo(host, a, at, m); }); break; }
            bool copy = e.modifiers & (command | control);
            if (p) later([a = area, p, copy, m](Host& host) { return drop(host, a, a, *p, copy, m); });
            break;
        }
        case Drag::columnSize: case Drag::rowSize: {
            bool isRows = done == Drag::rowSize;
            if (!moved) break;
            std::int32_t n = isRows ? pressed.at.row : pressed.at.col;
            double from = isRows ? toView(0, pressed.j, {0, area->document.rowTop(n), 0, 0}).y : toView(pressed.i, 0, {area->document.columnLeft(n), 0, 0, 0}).x;
            std::int32_t size = std::int32_t(std::lround(std::max(0.0, ((isRows ? e.at.y : e.at.x) + grab - from) / k())));
            later([a = area, isRows, n, size](Host& host) { return resizeLines(host, a, isRows, n, size); });
            break;
        }
        case Drag::splitColumns: case Drag::splitRows: {
            bool isRows = done == Drag::splitRows;
            auto& v = isRows ? area->rows : area->columns;
            const auto& at = isRows ? rowAt : columnAt;
            double to = isRows ? e.at.y : e.at.x, end = isRows ? cells.bottom() : cells.right(), begin = isRows ? cells.y : cells.x;
            if (pressed.where == Hit::newRows || pressed.where == Hit::newColumns) {
                if (!moved || to < begin + 12 || to > end - 12) break;
                std::size_t n = paneIndex(isRows, to);
                double size = to - at[n];
                if (size < 8) break;
                Pane first = v[n], second = v[n];
                first.size = std::int32_t(size);
                second.size = n + 1 < v.size() ? v[n].size - first.size : 0;
                second.lockScroll = second.lockSplitter = false;
                v[n] = first;
                v.insert(v.begin() + std::ptrdiff_t(n) + 1, second);
                area->scrollTo(isRows, n + 1, first.scroll + size / k() + (isRows ? 0 : 0));
            } else {
                std::size_t n = std::size_t(pressed.index);
                double low = at[n - 1], high = n + 1 < at.size() ? at[n + 1] : end;
                if (to < low + 8 || to > high - 8) { v[n - 1].size += v[n].size; v.erase(v.begin() + std::ptrdiff_t(n)); if (v.size() == n) v.back().size = 0; }      // to the edge: gone
                else { double d = to - at[n]; v[n - 1].size += std::int32_t(d); if (n + 1 < v.size()) v[n].size -= std::int32_t(d); }
            }
            area->properties[isRows ? area::horPanes : area::vertPanes] = std::int32_t(v.size());
            ++area->changes;
            layout();
            break;
        }
        case Drag::picture: {
            if (!moved || picture < 0) break;
            Rect r = pictureTo;
            step("undo.picture", [n = std::size_t(picture), r](Area& a) {
                auto& v = a.document.edit().pictures;
                if (n >= v.size()) return Err::ok;
                FloatingPicture& f = v[n];
                f.anchor = {a.document.columnAt(r.x), a.document.rowAt(r.y)};
                f.dx = r.x - a.document.columnLeft(f.anchor.col);
                f.dy = r.y - a.document.rowTop(f.anchor.row);
                f.width = r.width;
                f.height = r.height;
                return Err::ok;
            });
            break;
        }
        case Drag::control: {
            Hit h = locate(e.at);
            if (controlAt.col && h.where == Hit::cell && h.at == controlAt) later([a = area, p = controlAt](Host& host) { return pressControl(host, a, p); });
            controlAt = {};
            break;
        }
        default: break;
    }
}

// ---- scrolling and zoom -----------------------------------------------------------------------------------------------------------------------

void EditorImpl::scrollBy(bool isRows, std::size_t n, double pixels) {
    auto& p = (isRows ? area->rows : area->columns)[n];
    if (p.lockScroll) return;
    area->scrollTo(isRows, n, p.scroll + pixels);
}
void EditorImpl::wheel(const Input& e) {
    if (e.modifiers & (command | control)) { wheelY += e.dy; if (std::fabs(wheelY) >= 2) { double f = std::exp(wheelY / 200); wheelY = 0; zoomTo(area->get(area::zoom) * f, e.at); } return; }
    if (columnAt.empty()) return;
    bool over = cells.contains(e.at);
    for (bool isRows : {true, false}) {
        double& rest = isRows ? wheelY : wheelX;
        double by = -(isRows ? e.dy : e.dx);
        if (!by) continue;
        std::size_t n = over ? paneIndex(isRows, isRows ? e.at.y : e.at.x) : std::size_t(isRows ? area->activeRowPane : area->activeColumnPane);
        auto& v = isRows ? area->rows : area->columns;
        if (v[n].lockScroll) { std::size_t m = n; while (m < v.size() && v[m].lockScroll) ++m; if (m == v.size()) continue; n = m; }      // over frozen lines: the ones that move
        if ((by > 0) != (rest > 0)) rest = 0;
        rest += by / k();
        double from = v[n].scroll, line = isRows ? area->document.rowHeight(area->document.rowAt(from)) : area->document.columnWidth(area->document.columnAt(from));
        if (rest > 0 && rest < line) continue;
        if (rest < 0 && from > 0) { std::int32_t c = isRows ? area->document.rowAt(from - 1) : area->document.columnAt(from - 1); double size = isRows ? area->document.rowHeight(c) : area->document.columnWidth(c); if (-rest < size) continue; }
        area->scrollTo(isRows, n, from + rest + (rest < 0 ? 0.5 : 0));
        double went = v[n].scroll - from;
        rest = went ? rest - went : 0;
        if (std::fabs(rest) > 400) rest = 0;
        scrolled |= went != 0;
    }
}
void EditorImpl::zoomTo(double percent, Point at) {
    int z = std::clamp(int(std::lround(percent)), 25, 1000);
    if (z == area->get(area::zoom) || columnAt.empty()) return;
    magnified = 1;
    std::size_t i = paneIndex(false, at.x), j = paneIndex(true, at.y);
    double x = area->columns[i].scroll + (at.x - columnAt[i]) / k(), y = area->rows[j].scroll + (at.y - rowAt[j]) / k();
    area->properties[area::zoom] = z;
    layout();
    if (!area->columns[i].lockScroll) area->scrollTo(false, i, x - (at.x - columnAt[i]) / k());      // the point under the pointer stays, up to a cell
    if (!area->rows[j].lockScroll) area->scrollTo(true, j, y - (at.y - rowAt[j]) / k());
    ++area->changes;
    zoomed = true;
}
void EditorImpl::smartZoom(Point at) {                                          // 100% and the zoom at which the selection fits
    if (area->get(area::zoom) != 100) { zoomTo(100, at); return; }
    Range s = area->selection.empty() ? Range{} : area->selection.bounds();
    if (!s.left || s.single()) s = area->document.used();
    if (!s.left) return;
    Rect r = area->document.cellRect(s);
    if (r.width < 1 || r.height < 1) return;
    zoomTo(std::min(cells.width / r.width, cells.height / r.height) * 97, at);
    area->scrollTo(false, std::size_t(area->activeColumnPane), r.x);
    area->scrollTo(true, std::size_t(area->activeRowPane), r.y);
}
void EditorImpl::autoScroll() {                                                 // while a selection is drawn beyond the edge
    if ((drag != Drag::select && drag != Drag::cells) || cells.contains(last) || columnAt.empty()) return;
    auto now = std::chrono::steady_clock::now();
    if (now - lastScroll < std::chrono::milliseconds(50)) return;
    lastScroll = now;
    std::size_t i = std::size_t(area->activeColumnPane), j = std::size_t(area->activeRowPane);
    const Document& d = area->document;
    auto one = [&](bool isRows, bool on) {
        std::size_t n = isRows ? j : i;
        if ((isRows ? area->rows : area->columns)[n].lockScroll) return;
        double s = (isRows ? area->rows : area->columns)[n].scroll;
        std::int32_t c = isRows ? d.rowAt(s) : d.columnAt(s);
        area->scrollTo(isRows, n, isRows ? d.rowTop(std::max(1, on ? c + 1 : c - 1)) : d.columnLeft(std::max(1, on ? c + 1 : c - 1)));
        scrolled = true;
    };
    if (pressed.where != Hit::columnHeader) { if (last.y >= cells.bottom()) one(true, true); else if (last.y < cells.y) one(true, false); }
    if (pressed.where != Hit::rowHeader) { if (last.x >= cells.right()) one(false, true); else if (last.x < cells.x) one(false, false); }
    if (drag == Drag::select) { Input e{Input::Type::mouseMove}; e.at = last; e.modifiers = modifiers; mouseMove(e); }
}

// ---- keys --------------------------------------------------------------------------------------------------------------------------------------

static std::int32_t characterOf(const Input& e) {                               // as 4D numbers them
    if (e.type == Input::Type::text) return e.text.empty() ? 0 : std::int32_t(e.text[0]);
    switch (e.key) {
        case Key::home: return 1; case Key::keypadEnter: return 3; case Key::end: return 4; case Key::backspace: return 8; case Key::tab: return 9;
        case Key::pageUp: return 11; case Key::pageDown: return 12; case Key::enter: return 13; case Key::escape: return 27;
        case Key::left: return 28; case Key::right: return 29; case Key::up: return 30; case Key::down: return 31; case Key::del: return 127;
        default: return 0;
    }
}
bool EditorImpl::key(const Input& e) {
    if (e.key == Key::none) return false;
    if (e.key == Key::escape && !area->entry && drag == Drag::none && picture < 0) return false;                 // 4D may close the window
    EventInfo info{event::keyboard, eventModifiers(e.modifiers), area->current.col, area->current.row, characterOf(e)};
    later([this, e, info](Host& host) { if (!fire(host, area, info)) { std::lock_guard g(area->mutex); act(e); } return Err::ok; });
    return true;
}
void EditorImpl::act(const Input& e) {
    frames = std::max(frames, 2);
    if (drag != Drag::none && drag != Drag::chrome) { if (e.key == Key::escape) cancelDrag(); return; }
    if (area->entry) { entryKey(e); return; }
    Pos p = area->current;
    bool extend = e.modifiers & shift, far = e.modifiers & (command | control);
    Range u = area->document.used();
    std::size_t j = std::size_t(area->activeRowPane), i = std::size_t(area->activeColumnPane);
    auto arrow = [&](int dx, int dy) {
        Pos from = extend && !area->selection.empty() ? [&] { Range b = area->selection.ranges().back(); return Pos{b.left == p.col ? b.right : b.left, b.top == p.row ? b.bottom : b.top}; }() : p;
        Pos to = next(from, dx, dy);
        if (far && u.left) {                                                      // to the edge of the cells that are filled
            const Document& d = area->document;
            to = from;
            bool on = d.contentAt(from) && d.contentAt(next(from, dx, dy));
            for (std::int64_t n = 0; n < kMaxRows; ++n) {
                Pos q = next(to, dx, dy);
                if (q == to || (dx > 0 && to.col > u.right) || (dy > 0 && to.row > u.bottom)) { if (!on) { if (dx > 0) to.col = d.sheet().columns; if (dy > 0) to.row = d.sheet().rows; } break; }
                if (on && !d.contentAt(q)) break;
                to = q;
                if (!on && d.contentAt(q)) break;
            }
        }
        move(to, extend, e.modifiers, trigger::selectArrow);
    };
    switch (e.key) {
        case Key::left: arrow(-1, 0); break;
        case Key::right: arrow(1, 0); break;
        case Key::up: arrow(0, -1); break;
        case Key::down: arrow(0, 1); break;
        case Key::tab: case Key::enter: {
            int d = extend ? -1 : 1, bit = e.key == Key::tab ? trigger::selectTab : trigger::selectReturn;
            bool inside = !area->selection.empty() && !(area->selection.ranges().size() == 1 && area->selection.ranges()[0].single()) && area->get(area::selectMode) >= 7;
            if (inside || !(area->get(area::selectTrigger) & bit)) { Pos q = within(p, e.key == Key::tab ? d : 0, e.key == Key::tab ? 0 : d); later([a = area, q, m = eventModifiers(e.modifiers)](Host& host) { return goTo(host, a, q, m, false); }); }
            else move(next(p, e.key == Key::tab ? d : 0, e.key == Key::tab ? 0 : d), false, e.modifiers, bit);
            break;
        }
        case Key::keypadEnter: if (area->get(area::inputTrigger) & trigger::inputEnter) later([a = area](Host& host) { beginEntry(host, a, nullptr, false); return Err::ok; }); break;
        case Key::edit: if (area->get(area::inputTrigger)) later([a = area](Host& host) { beginEntry(host, a, nullptr, false); return Err::ok; }); break;
        case Key::home: move(far ? Pos{1, 1} : Pos{1, p.row}, extend, e.modifiers, trigger::selectArrow); break;
        case Key::end: move(!u.left ? p : far ? Pos{u.right, u.bottom} : Pos{u.right, p.row}, extend, e.modifiers, trigger::selectArrow); break;
        case Key::pageUp: case Key::pageDown: {
            if (rowAt.empty()) break;
            Range v = visible(i, j);
            std::int32_t n = std::max(1, v.bottom - v.top) * (e.key == Key::pageUp ? -1 : 1);
            Pos to{p.col, std::clamp(p.row + n, 1, area->document.sheet().rows)};
            area->scrollTo(true, j, area->document.rowTop(std::clamp(v.top + n, 1, area->document.sheet().rows)));
            scrolled = true;
            move(to, extend, e.modifiers, trigger::selectArrow);
            break;
        }
        case Key::backspace: case Key::del:
            if (picture >= 0) { step("undo.clear", [n = std::size_t(picture)](Area& a) { auto& v = a.document.edit().pictures; if (n < v.size() && !v[n].locked) v.erase(v.begin() + std::ptrdiff_t(n)); return Err::ok; }); picture = -1; break; }
            if (area->enterable) later([a = area](Host& host) { return clearCells(host, a, partValues | partFormulas); });
            break;
        case Key::escape: picture = -1; break;
        default: break;
    }
}
void EditorImpl::move(Pos to, bool extend, std::uint32_t mods, int bit) {
    std::int32_t m = eventModifiers(mods);
    int mode = area->get(area::selectMode);
    if (extend && mode && mode != 1 && mode != 4 && mode != 7) {
        Selection s;
        s.set(between(area->current, to));
        later([a = area, s, to, m](Host& host) { Err e = changeSelection(host, a, s, m); std::lock_guard g(a->mutex); a->reveal(to); ++a->changes; return e; });
        return;
    }
    bool select = area->get(area::selectTrigger) & bit, gain = area->get(area::inputTrigger) & trigger::inputGain;
    if (!select && bit == trigger::selectArrow) return;
    later([a = area, to, m, gain](Host& host) { if (Err e = goTo(host, a, to, m); e != Err::ok) return e; if (gain) beginEntry(host, a, nullptr, false); return Err::ok; });
}
bool EditorImpl::shortcut(const Input& e) {
    if (e.text.empty()) return false;
    char16_t c = e.text[0];
    if (c >= u'A' && c <= u'Z') c = char16_t(c + 32);
    bool up = e.modifiers & shift;
    if (area->entry) {                                                            // inside the cell being edited
        Entry& n = *area->entry;
        std::int32_t a = std::min(n.anchor, n.caret), b = std::max(n.anchor, n.caret);
        if (c == u'a') { n.anchor = 0; n.caret = std::int32_t(n.text.size()); ++area->changes; return true; }
        if (c == u'c' || c == u'x') {
            if (a == b) return true;
            Host::Clipboard clip;
            clip.text = toUtf8(std::u16string_view(n.text).substr(std::size_t(a), std::size_t(b - a)));
            later([clip](Host& host) { host.writeClipboard(clip); return Err::ok; });
            if (c == u'x') insert(u"");
            return true;
        }
        if (c == u'v') { later([this](Host& host) { auto k = host.readClipboard(); while (!k.text.empty() && (k.text.back() == '\r' || k.text.back() == '\n')) k.text.pop_back(); std::lock_guard g(area->mutex); if (area->entry) insert(toUtf16(k.text)); return Err::ok; }); return true; }
        if (c == u'z') return true;
    }
    std::int32_t n = 0;
    switch (c) {
        case u'z': n = up ? 2 : 1; break;
        case u'y': n = 2; break;
        case u'x': n = 3; break;
        case u'c': n = 4; break;
        case u'v': n = up ? 123 : 5; break;
        case u'a': n = 7; break;
        case u'n': n = 100; break;
        case u'o': n = 101; break;
        case u's': n = up ? 103 : 102; break;
        case u'p': n = 114; break;
        case u'f': n = 125; break;
        case u'g': n = up ? 129 : 126; break;
        case u'b': n = 196; break;
        case u'i': n = 197; break;
        case u'u': n = 198; break;
        case u'm': if (!up) return false; n = 140; break;
        case u'd': n = 134; break;
        case u'r': n = 135; break;
        case u'+': case u'=': zoomTo(area->get(area::zoom) * 1.25, {cells.x, cells.y}); return true;
        case u'-': zoomTo(area->get(area::zoom) / 1.25, {cells.x, cells.y}); return true;
        case u'0': zoomTo(100, {cells.x, cells.y}); return true;
        default: return false;
    }
    send(n);
    return true;
}
void EditorImpl::typed(const Input& e) {
    if (e.text.empty() || e.text[0] < 32) return;
    EventInfo info{event::keyboard, eventModifiers(e.modifiers), area->current.col, area->current.row, characterOf(e)};
    later([this, e, info](Host& host) {
        if (fire(host, area, info)) { std::lock_guard g(area->mutex); marked.clear(); return Err::ok; }
        bool begin;
        { std::lock_guard g(area->mutex); begin = !area->entry && area->get(area::inputTrigger) & trigger::inputKey; if (begin) picture = -1; }
        std::u16string none;
        if (begin) beginEntry(host, area, &none, false);
        std::lock_guard g(area->mutex);
        marked.clear();
        if (area->entry) { if (begin) area->reveal(area->entry->at); insert(e.text); }
        return Err::ok;
    });
}

// ---- entry ----------------------------------------------------------------------------------------------------------------------------------------

bool EditorImpl::takesText() const {
    if (!focused || small()) return false;
    if (dialog || list || menuOpen || area->entry) return true;
    return area->enterable && area->get(area::inputTrigger) & trigger::inputKey && !area->document.locked(area->current);
}
render::Look EditorImpl::entryLook() const {
    render::Look l = render::lookOf(area->document, area->document.style(area->entry->at));
    if (area->entry->bar) { l = {}; l.size = 13; } else l.size *= k();
    l.face &= ~(render::shadow | render::outline);
    l.color = dark ? 0xF2F2F2 : 0x1C1C1E;
    return l;
}
std::u16string EditorImpl::entryText(std::int32_t* caret) const {
    const Entry& e = *area->entry;
    std::u16string s = e.text;
    s.insert(std::size_t(e.caret), marked);
    if (caret) *caret = e.caret + (marked.empty() ? 0 : markedCaret);
    return s;
}
Rect EditorImpl::entryBox() const {                                              // grows with the text, up to the edge of the pane
    Pos at = area->entry->at;
    std::size_t i = std::size_t(area->activeColumnPane), j = std::size_t(area->activeRowPane);
    if (i >= columnAt.size() || j >= rowAt.size()) return {};
    Range c{at.col, at.row, at.col, at.row};
    for (const Range& m : area->document.sheet().merged) if (m.contains(at)) c = m;
    Rect r = toView(i, j, area->document.cellRect(c)), p = pane(i, j);
    render::Look l = entryLook();
    if (area->entry->bar) l.size = 12 * k();
    render::Size s = render::measure(entryText() + u"x", l);
    double most = std::max(r.width, p.right() - r.x - 2);
    r.width = std::clamp(s.width + 8, r.width, most);
    s = render::measure(entryText() + u"x", l, r.width - 6);
    r.height = std::max(r.height, std::min(s.height + 3, std::max(r.height, p.bottom() - r.y)));
    return r;
}
std::int32_t EditorImpl::entryIndex(Point p, bool bar) const {
    if (!area->entry) return 0;
    Rect b = bar ? formulaText : entryBox();
    std::int32_t i = render::hitText(area->entry->text, entryLook(), std::max(1.0, b.width - 6), {p.x - b.x - 3, p.y - b.y - 1 + (bar ? barScroll : 0)});
    return i;
}
std::optional<Rect> EditorImpl::caretRect() const {
    if (!area->entry || columnAt.empty()) return {};
    Rect b = area->entry->bar ? formulaText : entryBox();
    std::int32_t c;
    std::u16string s = entryText(&c);
    Rect r = render::caretRect(s, entryLook(), std::max(1.0, b.width - 6), c);
    return Rect{b.x + 3 + r.x, b.y + 1 + r.y - (area->entry->bar ? barScroll : 0), 1, r.height};
}
void EditorImpl::insert(std::u16string_view s) {
    Entry& e = *area->entry;
    std::int32_t a = std::min(e.anchor, e.caret), b = std::max(e.anchor, e.caret);
    std::u16string clean;
    for (char16_t c : s) if (c >= 32 || c == u'\n' || c == u'\r' || c == u'\t') clean += c == u'\r' ? u'\n' : c;
    if (e.text.size() + clean.size() > 32000) return;
    e.text.replace(std::size_t(a), std::size_t(b - a), clean);
    e.anchor = e.caret = a + std::int32_t(clean.size());
    reference = {-1, -1};
    caretSince = std::chrono::steady_clock::now();
    ++area->changes;
}
void EditorImpl::erase(bool forward, bool word) {
    Entry& e = *area->entry;
    if (e.anchor == e.caret) {
        std::int32_t to = forward ? render::clusterEnd(e.text, std::min(e.caret + 1, std::int32_t(e.text.size()))) : render::clusterStart(e.text, std::max(0, e.caret - 1));
        if (word) { to = e.caret; auto at = [&](std::int32_t i) { return e.text[std::size_t(i)] <= u' '; }; if (forward) { while (to < std::int32_t(e.text.size()) && at(to)) ++to; while (to < std::int32_t(e.text.size()) && !at(to)) ++to; } else { while (to > 0 && at(to - 1)) --to; while (to > 0 && !at(to - 1)) --to; } }
        e.anchor = to;
    }
    insert(u"");
}
void EditorImpl::setCaret(std::int32_t i, bool extend) {
    Entry& e = *area->entry;
    e.caret = std::clamp(i, 0, std::int32_t(e.text.size()));
    if (!extend) e.anchor = e.caret;
    reference = {-1, -1};
    caretSince = std::chrono::steady_clock::now();
    ++area->changes;
}
bool EditorImpl::canPoint() const {
    const Entry& e = *area->entry;
    if (e.text.empty() || e.text[0] != u'=' || e.anchor != e.caret || !marked.empty()) return false;
    if (reference.first >= 0 && reference.second == e.caret) return true;           // points somewhere else instead
    std::int32_t i = e.caret;
    while (i > 0 && e.text[std::size_t(i - 1)] == u' ') --i;
    static const std::u16string kBefore = u"=(;,+-*/\\^&|<>#%\u00F7:";
    return i > 0 && kBefore.find(e.text[std::size_t(i - 1)]) != std::u16string::npos;
}
void EditorImpl::point(const Range& r) {
    Entry& e = *area->entry;
    Node n;
    n.op = r.single() ? Op::cell : Op::range;
    n.a = {r.left, r.top, false, false};
    n.b = {r.right, r.bottom, false, false};
    Formula f;
    f.root = n;
    std::u16string s = toUtf16(printFormula(f, Dialect::view));
    std::int32_t from = reference.first >= 0 ? reference.first : e.caret, to = reference.first >= 0 ? reference.second : e.caret;
    e.anchor = from;
    e.caret = to;
    insert(s);
    reference = {from, e.caret};
}
void EditorImpl::finish(int dx, int dy, bool enter) {
    marked.clear();
    std::int32_t m = eventModifiers(modifiers);
    later([this, dx, dy, m, enter](Host& host) {
        if (Err e = validateEntry(host, area); e != Err::ok) return e;
        Pos p;
        bool gain, inside;
        {
            std::lock_guard g(area->mutex);
            frames = std::max(frames, 2);
            if (!dx && !dy) return Err::ok;
            const auto& r = area->selection.ranges();
            inside = !enter && !r.empty() && !(r.size() == 1 && r[0].single()) && area->selection.contains(area->current) && area->get(area::selectMode) >= 7;
            p = inside ? within(area->current, dx, dy) : next(area->current, dx, dy);
            gain = area->get(area::inputTrigger) & trigger::inputGain;
        }
        if (Err e = goTo(host, area, p, m, !inside); e != Err::ok) return e;
        if (gain) beginEntry(host, area, nullptr, false);
        return Err::ok;
    });
}
bool EditorImpl::entryKey(const Input& e) {
    Entry& n = *area->entry;
    bool extend = e.modifiers & shift;
    std::int32_t size = std::int32_t(n.text.size());
    int arrows = area->get(area::arrowKeys);
    auto line = [&](int by) -> bool {                                             // false: there is no line above or below
        Rect b = n.bar ? formulaText : entryBox();
        double w = std::max(1.0, b.width - 6);
        Rect c = render::caretRect(n.text, entryLook(), w, n.caret);
        double y = c.y + c.height * (by > 0 ? 1.5 : -0.5);
        if (y < 0 || y > render::measure(n.text, entryLook(), w).height) return false;
        setCaret(render::hitText(n.text, entryLook(), w, {c.x, y}), extend);
        return true;
    };
    auto word = [&](int by) { std::int32_t i = n.caret; auto blank = [&](std::int32_t k) { return n.text[std::size_t(k)] <= u' '; }; if (by > 0) { while (i < size && blank(i)) ++i; while (i < size && !blank(i)) ++i; } else { while (i > 0 && blank(i - 1)) --i; while (i > 0 && !blank(i - 1)) --i; } return i; };
    switch (e.key) {
        case Key::escape: marked.clear(); send(221); break;
        case Key::enter: {
            int cr = area->get(area::carriageReturn);
            bool ctrl = e.modifiers & (command | control);
            if (cr == 1 || (cr & 2 && ctrl) || (cr & 4 && extend)) { insert(u"\n"); break; }
            finish(0, extend ? -1 : 1, false);
            break;
        }
        case Key::tab: finish(extend ? -1 : 1, 0, false); break;
        case Key::keypadEnter: { int m = area->get(area::enterMode); finish(m == 1 ? 1 : 0, m == 2 ? 1 : 0, true); break; }
        case Key::backspace: erase(false, e.modifiers & option); break;
        case Key::del: erase(true, e.modifiers & option); break;
        case Key::left:
            if (n.caret == 0 && n.anchor == 0 && !extend && (arrows == 0 || arrows == 2)) { finish(-1, 0, false); break; }
            setCaret(e.modifiers & option ? word(-1) : !extend && n.anchor != n.caret ? std::min(n.anchor, n.caret) : render::clusterStart(n.text, std::max(0, n.caret - 1)), extend);
            break;
        case Key::right:
            if (n.caret == size && n.anchor == size && !extend && (arrows == 0 || arrows == 2)) { finish(1, 0, false); break; }
            setCaret(e.modifiers & option ? word(1) : !extend && n.anchor != n.caret ? std::max(n.anchor, n.caret) : render::clusterEnd(n.text, std::min(size, n.caret + 1)), extend);
            break;
        case Key::up: if (!line(-1)) { if (!extend && (arrows == 0 || arrows == 1)) finish(0, -1, false); else setCaret(0, extend); } break;
        case Key::down: if (!line(1)) { if (!extend && (arrows == 0 || arrows == 1)) finish(0, 1, false); else setCaret(size, extend); } break;
        case Key::home: setCaret(0, extend); break;
        case Key::end: setCaret(size, extend); break;
        default: return false;
    }
    return true;
}

}  // namespace pv::ui
