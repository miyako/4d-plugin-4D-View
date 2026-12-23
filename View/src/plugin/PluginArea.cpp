// The spreadsheet area in forms, windows and printed forms.
// The event handling and its workarounds come from 4D Chart and 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT);
// see THIRD-PARTY-NOTICES/4D-Chart.txt.
#include "SdkHost.h"
#include "../commands/Internal.h"
#include "../render/Render.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

namespace pv::plugin {

namespace {

using Clock = std::chrono::steady_clock;
constexpr PA_long32 kCurrentFormWindow = 827, kSetWindowTitle = 213, kGetWindowTitle = 450;
const std::string kWindowObject = "pv_window";    // an area object with this name is an external window's

struct View final : TextInputClient {
    std::int32_t ref = 0;                         // the reference 4D keeps for this area
    std::shared_ptr<Area> area;
    std::unique_ptr<ui::Editor> editor;
    std::unique_ptr<TextInput> input;
    Rect rect;                                    // in the window
    std::int32_t table = 0, field = 0;            // the BLOB field that keeps the document
    std::int32_t window = 0, process = 0;
    bool fullWindow = false, printing = false, reading = false, buttonDown = false, right = false, focused = false;
    int clicks = 0;
    Clock::time_point clicked{};
    Point at, clickedAt;
    std::uint32_t modifiers = 0;
    char16_t high = 0;                            // first half of a surrogate pair
    Bytes pixels;
    std::string cursor;
    std::weak_ptr<View> over;                     // the other area that dragged cells are above
    std::optional<DropPlan> plan;                 // and where they would go
    bool outside = false;                         // the drag went on as one of 4D's

    ~View() override { if (input) input->end(); }
    void send(ui::Input e) { editor->handle(e); }
    void insertText(std::u16string_view s) override { ui::Input e{ui::Input::Type::text}; e.text = s; send(std::move(e)); }
    void setMarkedText(std::u16string_view s, std::int32_t caret) override { ui::Input e{ui::Input::Type::marked}; e.text = s; e.caretInMarked = caret; send(std::move(e)); }
    void unmarkText() override { setMarkedText({}, 0); }
    void key(ui::Key k, std::uint32_t m) override { ui::Input e{ui::Input::Type::key}; e.key = k; e.modifiers = m; send(std::move(e)); }
    std::optional<Rect> caret() override { return editor->caret(); }
    bool editing() override { return editor->typing(); }
    void focusLost() override { focused = false; send(ui::Input{ui::Input::Type::focusOut}); }
};
using ViewPtr = std::shared_ptr<View>;            // events nest: a view may be closed by a method it calls

std::mutex gViews;
std::map<std::int32_t, ViewPtr> views;
struct FullWindow { std::shared_ptr<Area> opening; PA_Dial4D dialog = nullptr; AreaId area = 0; std::int32_t process = 0; } gFull;
std::weak_ptr<View> gDragged;                     // cells that left their window as a drag of 4D

PA_Event* rawEvent(PA_PluginParameters p) { return reinterpret_cast<PA_Event**>(p->fParameters)[0]; }
std::uint32_t modifiersOf(const PA_Event* e) {
    short f = e ? e->fModifiers : 0;
    return (f & 0x0100 ? ui::command : 0u) | (f & 0x0200 ? ui::shift : 0u) | (f & 0x0800 ? ui::option : 0u) | (f & 0x1000 ? ui::control : 0u);
}
std::int32_t eventModifiers(std::uint32_t m) { return (m & ui::shift ? 512 : 0) | (m & ui::option ? 2048 : 0) | (m & (ui::command | ui::control) ? 4096 : 0); }
ViewPtr viewFor(PA_PluginParameters p) {
    std::lock_guard g(gViews);
    auto i = views.find(std::int32_t(reinterpret_cast<std::intptr_t>(PA_GetAreaReference(p))));
    return i == views.end() ? nullptr : i->second;
}
bool open(const View& v) { std::lock_guard g(gViews); return views.count(v.ref) != 0; }
Rect rectOf(PA_PluginParameters p) {
    PA_Rect r = PA_GetAreaRect(p);
    return {double(r.fLeft), double(r.fTop), std::max(1.0, double(r.fRight - r.fLeft)), std::max(1.0, double(r.fBottom - r.fTop))};
}
double portHeight(PA_PluginParameters p) { PA_Rect r = PA_GetAreaPortBounds(p); return r.fBottom - r.fTop; }

// ---- records and templates ----------------------------------------------------------------------------------------------

// The field that holds the document of an area named Budget: the BLOB Budget_, in the form's table.
void findField(View& v) {
    if (v.table < 1 || v.area->name.empty()) return;
    for (std::int32_t f = 1, n = host().fieldCount(v.table); f <= n; ++f) {
        auto i = host().fieldInfo({v.table, f});
        if (i && sameName(i.value.field, v.area->name + "_")) { if (i.value.type == FieldInfo::Type::blob) v.field = f; return; }
    }
}
bool load(View& v, const Bytes& b) {
    Err e = loadBytes(host(), v.area, b, "", true);
    if (e != Err::ok) reportError(host(), v.area, e);
    return e == Err::ok;
}
void startDocument(View& v) {
    if (auto b = host().readTemplate(v.area->name); b && load(v, *b)) return;
    std::lock_guard g(v.area->mutex);
    v.area->document.modified = false;
}
void loadRecord(View& v) {
    if (!v.field) { refreshLinks(host(), v.area); return; }
    short t = short(v.table), f = short(v.field);
    Bytes b(std::size_t(std::max<PA_long32>(0, PA_GetBlobField(t, f, nullptr))));
    if (!b.empty()) PA_GetBlobField(t, f, b.data());
    if (!b.empty() && load(v, b)) return;
    { std::lock_guard g(v.area->mutex); Area& a = *v.area; auto s = std::pair{a.document.sheet().columns, a.document.sheet().rows}; a.document.reset(s.first, s.second); a.fitDocument(); ++a.changes; }        // a new record
    startDocument(v);
}
void saveRecord(View& v) {
    validateEntry(host(), v.area);
    bool modified, ask;
    std::string path;
    { std::lock_guard g(v.area->mutex); modified = v.area->document.modified; ask = v.area->get(area::savingDialog) != 0; path = v.area->path; }
    if (v.field) {
        if (!modified && PA_GetBlobField(short(v.table), short(v.field), nullptr) > 0) return;
        auto b = exportBytes(host(), v.area, 0, nullptr);
        if (b) PA_SetBlobField(short(v.table), short(v.field), b.value.data(), PA_long32(b.value.size()));
        if (!b || PA_GetLastError() != eER_NoErr) { reportError(host(), v.area, b ? Err::field : b.error); return; }
        std::lock_guard g(v.area->mutex);
        v.area->document.modified = false;
    } else if (modified && ask) {
        { std::lock_guard g(v.area->mutex); v.area->document.modified = false; }        // asked once
        if (!host().interactive()) return;
        std::string l = host().language();
        if (host().confirm(tr(l, "app.saveChanges"), tr(l, "app.save"), tr(l, "app.dontSave")))
            if (Err e = saveFile(host(), v.area, path, true, v.area->format); e != Err::ok) reportError(host(), v.area, e);
    }
}

// ---- life ------------------------------------------------------------------------------------------------------------------

void openArea(PA_PluginParameters p, bool window) {
    auto v = std::make_shared<View>();
    std::shared_ptr<Area> shown = std::exchange(gFull.opening, nullptr);
    v->fullWindow = shown != nullptr;
    std::string name, object;
    if (!shown) {
        if (PA_Unistring* n = PA_GetAreaObjectName(p); n && PA_GetUnistringLength(n) > 0) object = utf8(*n);
        if (PA_Unistring* n = PA_GetAreaName(p); n && PA_GetUnistringLength(n) > 0) name = utf8(*n);
        if (object == kWindowObject) window = true;
    }
    v->area = shown ? shown : Registry::shared().create(window ? Area::Kind::window : Area::Kind::form);
    if (!v->area) return;
    v->ref = shown ? -1000 - v->area->id : v->area->id;
    v->process = PA_GetCurrentProcessNumber();
    v->editor = std::make_unique<ui::Editor>(v->area);
    v->editor->setLanguage(host().language());
    v->input = TextInput::create();
    v->rect = rectOf(p);
    // Read the properties from the event: PA_GetPluginProperties also marks it handled, and the area
    // then never sees the mouse.
    if (auto* q = reinterpret_cast<PA_PluginProperties*>(rawEvent(p)->fMessage); q && !window) {
        v->printing = q->fPrintingMode != 0;
        v->reading = q->fPageMode == 2;
        v->table = q->fTable;
    }
    PA_SetAreaReference(p, reinterpret_cast<void*>(std::intptr_t(v->ref)));       // 4D puts it in the area's variable
    { std::lock_guard g(gViews); views[v->ref] = v; }
    if (shown) return;
    {
        std::lock_guard g(v->area->mutex);
        detail::applyDefaultSize(*v->area);
        v->area->name = name.empty() ? object : name;
        if (v->reading) v->area->enterable = false;
        v->area->document.modified = false;
    }
    findField(*v);
    if (v->field && PA_RecordNumber(short(v->table)) != -1) loadRecord(*v);
    else if (!window) startDocument(*v);
    if (tracing()) std::fprintf(stderr, "PV area %d '%s' table %d field %d printing %d window %d\n", v->ref, v->area->name.c_str(), v->table, v->field, v->printing, window);
}
void closeArea(PA_PluginParameters p, const ViewPtr& v) {
    v->input->end();
    { std::lock_guard g(gViews); views.erase(v->ref); }
    if (!v->fullWindow) Registry::shared().destroy(v->area->id);
    PA_SetAreaReference(p, nullptr);
}

// ---- drawing ------------------------------------------------------------------------------------------------------------------

void* contextOf(PA_PluginParameters p) {
    if (void* c = reinterpret_cast<void*>(rawEvent(p)->fMessage)) return c;
    PA_PluginProperties q{};
    PA_GetPluginProperties(p, &q);
#if defined(_WIN32)
    return q.fWinHDC;
#else
    return q.fMacPort;
#endif
}
void update(PA_PluginParameters p, View& v) {
    void* c = contextOf(p);
    if (!c) return;
    v.rect = rectOf(p);
    DrawTarget t{c, v.rect, portHeight(p)};
    double scale = backingScale(t);
    int w = int(std::ceil(v.rect.width * scale)), h = int(std::ceil(v.rect.height * scale));
    v.pixels.resize(std::size_t(w) * std::size_t(h) * 4);
    v.editor->setViewport(v.rect.width, v.rect.height, scale);
    v.editor->setTheme(darkMode(), highContrast());
    v.editor->render(v.pixels.data(), w, h, std::size_t(w) * 4);
    present(t, v.pixels.data(), w, h, std::size_t(w) * 4);
}
// 4D prints a form with a new instance of its areas: the cells that fit in the object, in the light theme.
Range fitting(Area& a, double width, double height) {
    Document& d = a.document;
    Range u = d.used(false);                                                       // borders and colors too
    if (!u.right) return {};
    Range r{1, 1, 1, 1};
    while (r.right < u.right && d.columnLeft(r.right + 2) <= width) ++r.right;
    while (r.bottom < u.bottom && d.rowTop(r.bottom + 2) <= height) ++r.bottom;
    return r;
}
void paintPrinted(const DrawTarget& t, View& v) {
    for (int i = 0; i < 50 && !settle(host(), v.area); ++i) {}
    Renderer* draw = renderer();
    if (!draw) return;
    std::lock_guard g(v.area->mutex);
    Range r = fitting(*v.area, t.area.width, t.area.height);
    if (!r.left) return;
    Rect cells = v.area->document.cellRect(r);
    DrawTarget part = t;
    part.area.width = std::min(t.area.width, cells.width);
    part.area.height = std::min(t.area.height, cells.height);
    if (t.printing) if (auto pdf = draw->picture(*v.area, r, 103, 1); pdf && presentPdf(part, pdf.value)) return;
    auto png = draw->picture(*v.area, r, 104, t.printing ? 300.0 / 72 : backingScale(t));
    if (!png) return;
    render::Pixels q = render::pixels(png.value);
    if (q.width) present(part, q.bgra.data(), q.width, q.height, std::size_t(q.width) * 4);
}
bool printEvent(PA_PluginParameters p, const ViewPtr& v, PA_AreaEvent e) {
    switch (e) {
        case eAE_Deinit: return false;
        case eAE_LoadRecord: loadRecord(*v); return true;
        case eAE_TestPrintSize: return true;
        case eAE_GetPrintSize: rawEvent(p)->fMessage = PA_long32(std::ceil(rectOf(p).height)); return true;
        case eAE_PrintBand: case eAE_Update:
            if (void* c = reinterpret_cast<void*>(rawEvent(p)->fMessage)) { refreshLinks(host(), v->area); paintPrinted({c, rectOf(p), portHeight(p), true}, *v); }
            return true;
        default: PA_DontTakeEvent(p); return true;
    }
}
void designPicture(PA_PluginParameters p) {                                       // the form editor
    void* c = contextOf(p);
    if (!c) return;
    DrawTarget t{c, rectOf(p), portHeight(p)};
    auto a = std::make_shared<Area>();
    a->document.reset(100, 500);
    a->document.setText({1, 1}, "4D View");
    a->document.setProperty({1, 1, 1, 1}, prop::bold, 1);
    ui::Editor e(a);
    double scale = backingScale(t);
    int w = int(std::ceil(t.area.width * scale)), h = int(std::ceil(t.area.height * scale));
    Bytes b(std::size_t(w) * std::size_t(h) * 4);
    e.setLanguage(host().language());
    e.setViewport(t.area.width, t.area.height, scale);
    e.render(b.data(), w, h, std::size_t(w) * 4);
    present(t, b.data(), w, h, std::size_t(w) * 4);
}

// ---- input ---------------------------------------------------------------------------------------------------------------------

ui::Key keyOf(PA_KeyCode c, PA_Unichar ch) {
    using K = ui::Key;
    if (ch == 3) return K::keypadEnter;
    switch (c) {
        case KEY_BACKSPACE: return K::backspace;
        case KEY_DELETE: return K::del;
        case KEY_LEFT: return K::left;
        case KEY_RIGHT: return K::right;
        case KEY_UP: return K::up;
        case KEY_DOWN: return K::down;
        case KEY_HOME: return K::home;
        case KEY_END: return K::end;
        case KEY_PAGEUP: return K::pageUp;
        case KEY_PAGEDOWN: return K::pageDown;
        case KEY_ENTER: return K::keypadEnter;
        case KEY_RETURN: return K::enter;
        case KEY_ESCAPE: return K::escape;
        case KEY_TAB: return K::tab;
        case KEY_F2: return K::edit;
        default: break;
    }
    return ch == 8 ? K::backspace : ch == 127 ? K::del : ch == 13 ? K::enter : ch == 27 ? K::escape : ch == 9 ? K::tab : K::none;
}
void keyDown(PA_PluginParameters p, View& v) {
    PA_Unichar ch = 0;
    PA_KeyCode code = KEY_OTHER;
    char alt = 0, command = 0, shift = 0;
    PA_GetKey(p, &ch, &code, &alt, &command, &shift);
    v.modifiers = modifiersOf(rawEvent(p)) | (command ? ui::command : 0u) | (alt ? ui::option : 0u) | (shift ? ui::shift : 0u);
    ui::Input e{ui::Input::Type::key};
    e.modifiers = v.modifiers;
    e.key = keyOf(code, ch);
    bool taken = false;
    if (e.key != ui::Key::none) taken = v.editor->handle(e);
    else if (ch >= 0x20) {
        if (ch >= 0xD800 && ch < 0xDC00) { v.high = char16_t(ch); return; }
        e.type = ui::Input::Type::text;
        if (char16_t high = std::exchange(v.high, u'\0'); high && ch >= 0xDC00 && ch < 0xE000) e.text += high;
        e.text += char16_t(ch);
        taken = v.editor->handle(e);
    }
    if (!taken) PA_DontTakeEvent(p);
}
void syncTextInput(View& v) {
    if (v.focused && v.editor->takesText()) v.input->begin(v, v.rect);
    else if (v.input->active()) v.input->end();
}
std::int32_t commandOf(PA_AreaEvent e) {
    switch (e) {
        case eAE_UndoCommand: return 1;
        case eAE_RedoCommand: return 2;
        case eAE_CutCommand: return 3;
        case eAE_CopyCommand: return 4;
        case eAE_PasteCommand: return 5;
        case eAE_ClearCommand: return 6;
        default: return 7;
    }
}
void editCommand(View& v, PA_AreaEvent e) {
    if (v.editor->typing()) {                                                     // the text being typed, as the shortcut does it
        static const char16_t letters[] = u" zZxcv a";
        std::int32_t c = commandOf(e);
        ui::Input i{ui::Input::Type::text};
        if (c == 6) { i.type = ui::Input::Type::key; i.key = ui::Key::del; }
        else { i.text = std::u16string(1, c == 2 ? u'z' : letters[c]); i.modifiers = ui::command | (c == 2 ? ui::shift : 0u); }
        v.send(std::move(i));
        return;
    }
    std::int32_t c = commandOf(e);
    if (Err r = c == 6 ? clearCells(host(), v.area, partValues | partFormulas) : userCommand(host(), v.area, c, 0); r != Err::ok && r != Err::cancelled) reportError(host(), v.area, r);
}

// ---- drag and drop ------------------------------------------------------------------------------------------------------------

ViewPtr neighbour(const View& v, Point inWindow) {                               // another area of the same window
    std::lock_guard g(gViews);
    for (auto& [ref, o] : views) if (o.get() != &v && !o->printing && o->process == v.process && o->window == v.window && o->rect.contains(inWindow)) return o;
    return nullptr;
}
void leaveNeighbour(View& v) { if (auto o = v.over.lock()) o->editor->endDrop(); v.over.reset(); v.plan.reset(); }
void followDrag(View& v) {
    if (!v.editor->dragging()) { leaveNeighbour(v); return; }
    Point w{v.rect.x + v.at.x, v.rect.y + v.at.y};
    ViewPtr o = v.rect.contains(w) ? nullptr : neighbour(v, w);
    if (v.over.lock() != o) leaveNeighbour(v);
    v.over = o;
    if (o) v.plan = o->editor->dropAt(v.area, {w.x - o->rect.x, w.y - o->rect.y});
}
// Somewhere that is no area: a drag of 4D, so that other objects of the form get their events.
bool leaveAsDrag(const ViewPtr& v) {
    Point w{v->rect.x + v->at.x, v->rect.y + v->at.y};
    if (v->outside || !v->editor->dragging() || v->rect.contains(w) || !v->over.expired()) return false;
    { std::lock_guard g(v->area->mutex); if (!(v->area->get(area::dragAllowed) & 1024)) return false; }
    v->outside = true;
    gDragged = v;
    ui::Input up{ui::Input::Type::key};                                          // the drag inside the area is over
    up.key = ui::Key::escape;
    v->send(up);
    PA_DragAndDrop(short(w.x), short(w.y), 0, PA_Rect{});
    gDragged.reset();
    v->outside = false;
    v->buttonDown = false;
    return true;
}
std::optional<DropPlan> planFor(PA_PluginParameters p, View& v) {
    PA_Rect r{};
    short x = 0, y = 0;
    PA_GetDragPositions(p, &r, &x, &y);
    v.rect = rectOf(p);
    v.at = {x - v.rect.x, y - v.rect.y};
    auto from = gDragged.lock();
    return v.editor->dropAt(from ? from->area : nullptr, v.at);
}
void dropped(PA_PluginParameters p, const ViewPtr& v) {
    auto plan = planFor(p, *v);
    v->editor->endDrop();
    if (!plan) return;
    auto from = gDragged.lock();
    if (!from) {
        PA_DragAndDropInfo i = PA_GetDragAndDropInfo(p);
        std::lock_guard g(v->area->mutex);
        v->area->dropInfo.fill(0);
        v->area->dropInfo[0] = i.fFromProcess;
        v->area->dragSource = i.fVariableName[0] ? std::string(i.fInterProcess ? "<>" : "") + std::string(i.fVariableName, std::size_t(std::find(std::begin(i.fVariableName), std::end(i.fVariableName), 0) - i.fVariableName)) : std::string();
    }
    if (Err e = drop(host(), from ? from->area : nullptr, v->area, *plan, (modifiersOf(rawEvent(p)) & (ui::command | ui::control)) != 0, eventModifiers(modifiersOf(rawEvent(p)))); e != Err::ok && e != Err::cancelled) reportError(host(), v->area, e);
}

}  // namespace

void areaEvent(PA_PluginParameters p) {
    PA_AreaEvent event = PA_GetAreaEvent(p);
    if (tracing() && event != eAE_Idle && event != eAE_Cursor && event != eAE_EndExecutionCycle && event != eAE_UpdateEditCommands) std::fprintf(stderr, "PV sdk %d\n", int(event));
    switch (event) {
        case eAE_InitArea: case eAE_InitAdvancedProperties:                      // forms send the second, windows the first
            if (!viewFor(p)) openArea(p, event == eAE_InitArea);
            return;
        case eAE_DesignUpdate: designPicture(p); return;
        case eAE_IsFocusable: PA_SetAreaFocusable(p, 1); return;
        default: break;
    }
    ViewPtr v = viewFor(p);
    if (!v) { PA_DontTakeEvent(p); return; }
    if (v->printing && printEvent(p, v, event)) return;
    UserAction user;
    if (!v->window && !v->fullWindow) v->window = std::int32_t(run4D(kCurrentFormWindow).toNumber());
    auto mouse = [&](ui::Input::Type type) {
        ui::Input e{type};
        short x = 0, y = 0;
        PA_GetClick(p, &x, &y);
        v->rect = rectOf(p);
        e.at = v->at = {x - v->rect.x, y - v->rect.y};
        e.modifiers = v->modifiers = modifiersOf(rawEvent(p));
        return e;
    };
    using T = ui::Input::Type;
    auto released = [&](ui::Input e) {
        v->buttonDown = false;
        e.right = std::exchange(v->right, false);
        auto to = v->over.lock();
        auto plan = std::exchange(v->plan, std::nullopt);
        bool copy = v->editor->dragCopies();
        if (to) { ui::Input stop{T::key}; stop.key = ui::Key::escape; v->send(stop); }                  // nothing moves in this area
        else v->send(e);
        leaveNeighbour(*v);
        if (to && plan) {
            if (Err r = drop(host(), v->area, to->area, *plan, copy, eventModifiers(e.modifiers)); r != Err::ok && r != Err::cancelled) reportError(host(), to->area, r);
        }
    };
    bool redraw = false;
    switch (event) {
        case eAE_Deinit: closeArea(p, v); return;
        case eAE_Update: update(p, *v); return;                                  // methods run on the next event, not while drawing
        case eAE_Scroll: case eAE_ShowHide: case eAE_PageChange: v->rect = rectOf(p); redraw = true; break;
        case eAE_MouseDown: {
            ui::Input e = mouse(T::mouseDown);
            auto now = Clock::now();
            bool near = std::fabs(e.at.x - v->clickedAt.x) < 4 && std::fabs(e.at.y - v->clickedAt.y) < 4 && now - v->clicked < std::chrono::milliseconds(450);
            v->clicks = near ? v->clicks + 1 : 1;
            v->clicked = now;
            v->clickedAt = e.at;
            e.clicks = v->clicks;
            e.right = v->right = rightButtonDown() || (e.modifiers & ui::control
#if defined(_WIN32)
                && false
#endif
            );
            v->buttonDown = true;
            v->send(e);
            redraw = true;
            break;
        }
        case eAE_MouseUp: if (v->buttonDown) released(mouse(T::mouseUp)); redraw = true; break;
        case eAE_Cursor:
            v->send(mouse(T::mouseMove));
            followDrag(*v);
            if (v->rect.contains({v->rect.x + v->at.x, v->rect.y + v->at.y}) || v->buttonDown) setCursor(v->editor->cursor());
            break;
        case eAE_MouseWheel: { ui::Input e = mouse(T::wheel); (e.modifiers & ui::shift ? e.dx : e.dy) = PA_GetMouseWheelIncrement(p) * 30.0; v->send(e); redraw = true; break; }
        case eAE_KeyDown: case eAE_AutoKey: keyDown(p, *v); redraw = true; break;
        case eAE_Select: if (!v->focused) { v->focused = true; v->send(ui::Input{T::focusIn}); } redraw = true; break;
        case eAE_Deselect:
            if (v->input->ownsFocus()) break;                                    // our own input view took the focus
            if (v->focused) { v->focused = false; v->send(ui::Input{T::focusOut}); }
            redraw = true;
            break;
        case eAE_UndoCommand: case eAE_RedoCommand: case eAE_CutCommand: case eAE_CopyCommand: case eAE_PasteCommand:
        case eAE_ClearCommand: case eAE_SelectAllCommand: editCommand(*v, event); redraw = true; break;
        case eAE_UpdateEditCommands: {
            bool typing = v->editor->typing();
            std::lock_guard g(v->area->mutex);
            auto on = [&](std::int32_t c) { return char(typing || commandState(host(), *v->area, c).enabled); };
            PA_UpdateEditMenu(on(1), on(2), on(3), on(4), on(5), on(3), on(7));
            break;
        }
        case eAE_AllowDrop: case eAE_Drag: {
            bool may = planFor(p, *v).has_value();
            if (event == eAE_AllowDrop) PA_AllowDrop(p, may);
            redraw = true;
            break;
        }
        case eAE_Drop: dropped(p, v); redraw = true; break;
        case eAE_LoadRecord: if (!v->fullWindow) loadRecord(*v); redraw = true; break;
        case eAE_SaveRecord: if (!v->fullWindow) saveRecord(*v); break;
        case eAE_EndExecutionCycle: refreshLinks(host(), v->area); break;
        case eAE_Idle: break;
        default: PA_DontTakeEvent(p); return;
    }
    if (v->buttonDown && event != eAE_MouseDown && !mouseButtonDown() && !rightButtonDown()) {      // 4D does not always send the mouse up
        ui::Input up{T::mouseUp};
        up.at = v->at;
        up.modifiers = v->modifiers;
        released(up);
        redraw = true;
    }
    leaveAsDrag(v);
    if (!open(*v)) return;
    v->editor->run(host());
    if (!open(*v)) return;                                                       // closed by a method
    syncTextInput(*v);
    if (redraw || v->editor->wantsFrame()) PA_RequestRedraw(p);
}

Err SdkHost::fullScreen(const std::shared_ptr<Area>& area) {
    if (!area || !interactive()) return Err::unavailable;
    if (gFull.dialog) {                                                           // the command also returns to the form
        if (gFull.area != area->id || gFull.process != process()) return Err::unavailable;
        PA_Dial4DCancelValidate(gFull.dialog, 0);
        return Err::ok;
    }
    { std::lock_guard g(gViews); if (!views.count(area->id)) return Err::unavailable; }                  // offscreen
    std::u16string form = u"view_window", title;
    { std::lock_guard g(area->mutex); title = toUtf16(!area->title.empty() ? area->title : area->name.empty() ? "4D View" : area->name); }
    gFull = {area, nullptr, area->id, process()};
    PA_Dial4D d = PA_OpenDialog(PA_NewDialog(), unichars(form), unichars(title), 1);
    gFull.opening.reset();
    if (tracing()) std::fprintf(stderr, "PV full window %p error %d\n", static_cast<void*>(d), int(PA_GetLastError()));
    if (!d) { gFull = {}; return Err::unavailable; }
    gFull.dialog = d;
    PA_Unichar variable[256] = {};
    while (PA_ModalDialog(d, variable) == 0) {}
    PA_CloseDialog(d);
    gFull = {};
    return Err::ok;
}
static std::int32_t windowOf(const Area& a) { std::lock_guard g(gViews); auto i = views.find(a.id); return i == views.end() ? 0 : i->second->window; }
std::string SdkHost::windowTitle(const Area& a) {
    std::int32_t w = windowOf(a);
    if (!w) return a.title;
    std::vector<Var> v;
    v.push_back(Var::number(w));
    return run4D(kGetWindowTitle, v).toText();
}
void SdkHost::setWindowTitle(const Area& a, const std::string& title) {
    std::int32_t w = windowOf(a);
    if (!w) return;
    std::vector<Var> v;
    v.push_back(Var::text(title));
    v.push_back(Var::number(w));
    run4D(kSetWindowTitle, v);
}

void stop() {
    { std::lock_guard g(gViews); views.clear(); }
    Registry::shared().clear();
}

}  // namespace pv::plugin
