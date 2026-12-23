// The menu and toolbar commands of 4D View: one registry for menus, buttons and PV EXECUTE COMMAND.
#include "Internal.h"
#include <algorithm>

namespace pv {
using namespace detail;

namespace {
const std::vector<std::int32_t> kDialogs{105, 109, 111, 112, 118, 123, 125, 127, 129, 131, 136, 139, 154, 160, 170, 173, 176, 187, 188, 193, 194, 195, 202, 209, 210, 213, 214, 215, 217, 218, 219, 235};
bool isDialog(std::int32_t c) { return std::find(kDialogs.begin(), kDialogs.end(), c) != kDialogs.end(); }
struct Toggle { std::int32_t command, property; };
const Toggle kToggles[] = {{140, area::menuBar}, {141, area::formulaBar}, {145, area::vertScrollbar}, {146, area::horScrollbar}, {150, area::standardBar}, {151, area::numbersBar}, {152, area::styleBar}, {153, area::bordersBar}, {142, area::columnHeaders}, {143, area::rowHeaders}};
const char* kScientific = "&6";
const char* kPercent = "[x]0%";
const char* kMoney = "$###,##0.00;$(###,##0.00)";

bool all(const Area& a, std::int32_t property, std::int32_t value) {
    for (const Range& r : a.targets()) if (a.document.rangeProperty(r, property) != value) return false;
    return true;
}
Range move(const Area& a) {                                                       // the cells that Edit > Move takes
    if (!a.moveSource.left || !a.selection.contains(a.moveSource) || !a.selection.contains(a.moveTarget)) return {};
    std::int64_t n = 0;
    for (const Range& r : a.selection.ranges()) n += r.count();
    return n == a.moveSource.count() + 1 ? a.moveSource : Range{};
}
}  // namespace

Err clearCells(Host& host, const AreaPtr& area, int parts) {
    Pos one;
    {
        std::lock_guard g(area->mutex);
        auto t = area->targets();
        if (t.size() == 1 && t[0].single()) one = {t[0].left, t[0].top};
        area->document.begin("undo.clear");
        for (const Range& r : t) if (Err e = area->document.clear(r, parts, true); e != Err::ok) { area->document.rollback(); return e; }
        ++area->changes;
    }
    host.redraw(*area);
    if (parts & (partValues | partFormulas)) if (fire(host, area, {event::cellValueChanged, 0, one.col, one.row, 0})) takeBack(host, area);
    return Err::ok;
}

bool isDialogCommand(std::int32_t c) { return isDialog(c); }
const std::vector<std::int32_t>& allCommands() {
    static const auto v = [] {
        std::vector<std::int32_t> c{1, 2, 3, 4, 5, 7, 20};
        for (auto [a, b] : {std::pair{100, 136}, {139, 156}, {160, 160}, {170, 170}, {173, 189}, {190, 212}, {213, 215}, {217, 219}, {221, 222}, {230, 235}}) for (int i = a; i <= b; ++i) c.push_back(i);
        return c;
    }();
    return v;
}
std::string commandName(const std::string& language, std::int32_t c) { return tr(language, ("cmd." + std::to_string(c)).c_str()); }

CommandState commandState(Host& host, Area& a, std::int32_t c) {
    CommandState s;
    const auto& known = allCommands();
    s.known = std::find(known.begin(), known.end(), c) != known.end();
    if (!s.known) return s;
    Document& d = a.document;
    const Sheet& t = d.sheet();
    s.enabled = !a.disabled.count(c);
    auto needs = [&](bool ok) { s.enabled = s.enabled && ok; };
    for (const Toggle& k : kToggles) if (k.command == c) s.checked = a.get(k.property) != 0;
    switch (c) {
        case 1: needs(d.canUndo()); break;
        case 2: needs(d.canRedo()); break;
        case 20: needs(a.kind != Area::Kind::offscreen); break;
        case 104: needs(a.kind == Area::Kind::form); break;
        case 107: case 108: needs(t.exportArea.left != 0); break;
        case 116: case 117: needs(t.print.area.left != 0); break;
        case 119: s.checked = d.automatic; break;
        case 122: needs(!a.repeatProperties.empty() || a.repeatCommand); break;
        case 124: needs(move(a).left != 0); break;
        case 126: needs(!a.find.text.empty()); break;
        case 128: needs(!a.find.text.empty()); break;
        case 144: s.checked = a.get(area::horGrid) || a.get(area::vertGrid); break;
        case 147: s.checked = a.pageBreaks; break;
        case 148: s.checked = a.references; break;
        case 149: s.checked = a.pictures; break;
        case 183: s.checked = all(a, prop::hidden, 1); break;
        case 185: s.checked = all(a, prop::locked, 1); break;
        case 189: case 190: case 191: case 192: s.checked = all(a, prop::horizontal, c - 189); break;
        case 196: case 197: case 198: s.checked = all(a, c == 196 ? prop::bold : c == 197 ? prop::italic : prop::underline, 1); break;
        case 199: case 200: case 201: { std::int32_t f = d.formatId(c == 199 ? kScientific : c == 200 ? kPercent : kMoney, false); s.checked = f && all(a, prop::formatNum, f); break; }
        case 211: s.checked = a.current.col > 1 && t.columnDims.at(a.current.col).breakBefore; needs(a.current.col > 1); break;
        case 212: s.checked = a.current.row > 1 && t.rowDims.at(a.current.row).breakBefore; needs(a.current.row > 1); break;
        case 213: case 214: case 217: case 218: needs(host.tableCount() > 0); break;
        case 221: case 222: needs(a.entry.has_value()); break;
        default: break;
    }
    return s;
}

Err userCommand(Host& host, const AreaPtr& area, std::int32_t c, std::int32_t modifiers) {
    std::string method;
    {
        std::lock_guard g(area->mutex);
        CommandState s = commandState(host, *area, c);
        if (!s.known) return Err::invalidCommand;
        if (!s.enabled) return Err::ok;
        if (auto i = area->commandMethods.find(c); i != area->commandMethods.end()) method = i->second;
    }
    if (!method.empty() && host.callMethod(method, {{area->id}, {c}, {modifiers}})) return Err::ok;       // the method replaces the command
    return runCommand(host, area, c, true);
}

Err runCommand(Host& host, const AreaPtr& area, std::int32_t c, bool user) {
    CommandState state;
    {
        std::lock_guard g(area->mutex);
        state = commandState(host, *area, c);
        if (!state.known) return Err::invalidCommand;
        if (!state.enabled) return Err::ok;
    }
    if (c != 221 && c != 1 && c != 2 && !(c >= 140 && c <= 153)) if (Err e = validateEntry(host, area); e != Err::ok) return e;
    if (c == 105 && host.interactive()) {
        Range part;
        { std::lock_guard g(area->mutex); part = area->document.sheet().exportArea; if (!part.left) part = {}; }
        Range none{};
        std::int32_t f = 100;
        auto path = host.chooseFile(true, "", f);
        if (!path) { host.setSystem(false, nullptr); return path.error == Err::cancelled ? Err::ok : path.error; }
        return saveFile(host, area, path.value, true, f == 0 ? 100 : f, part.left ? &part : &none);
    }
    if (isDialog(c)) {
        if (!host.interactive() || area->kind == Area::Kind::offscreen) return Err::unavailable;
        { std::lock_guard g(area->mutex); area->dialog = c; ++area->changes; }
        host.redraw(*area);
        return Err::ok;
    }
    auto locked = [&](auto fn) { { std::lock_guard g(area->mutex); fn(*area); ++area->changes; } host.redraw(*area); return Err::ok; };
    auto step = [&](const char* label, auto fn, bool asks = false) {                    // asks: changed() follows, and needs the step
        {
            std::lock_guard g(area->mutex);
            area->document.begin(label);
            if (Err e = fn(*area); e != Err::ok) { area->document.rollback(); return e; }
            if (!area->document.allowUndo && !asks) area->document.clearUndo();
            area->repeatCommand = c;
            area->repeatProperties.clear();
            ++area->changes;
        }
        host.redraw(*area);
        return Err::ok;
    };
    auto style = [&](std::int32_t p, std::int32_t v) { return applyProperties(host, area, {{p, v}}); };
    // The rows or columns that the selection touches.
    auto lines = [&](Area& a, bool rows) { std::vector<std::pair<std::int32_t, std::int32_t>> v; for (const Range& r : a.targets()) v.push_back(rows ? std::pair{r.top, r.bottom} : std::pair{r.left, r.right}); std::sort(v.begin(), v.end()); std::vector<std::pair<std::int32_t, std::int32_t>> m; for (auto [x, y] : v) { if (!m.empty() && x <= m.back().second + 1) m.back().second = std::max(m.back().second, y); else m.push_back({x, y}); } return m; };
    auto dims = [&](bool rows, auto fn) { return step("undo.size", [&](Area& a) { for (auto [x, y] : lines(a, rows)) a.document.changeDims(rows, x, y, fn); return Err::ok; }); };
    for (const Toggle& k : kToggles) if (k.command == c) return locked([&](Area& a) { a.properties[std::size_t(k.property)] ^= 1; });
    auto frame = [&](std::initializer_list<int> edges) {
        BorderFrame f;
        std::lock_guard g(area->mutex);
        for (int i : edges) f.e[std::size_t(i)] = {area->borderKind, area->borderColor};
        return f;
    };
    // New and Open can be undone. Where undo is off, the changes would be gone: ask, as when the area closes.
    auto offerSave = [&] {
        std::string path;
        std::int32_t format;
        {
            std::lock_guard g(area->mutex);
            if (area->document.allowUndo || !area->document.modified || !area->get(area::savingDialog) || !host.interactive()) return Err::ok;
            path = area->path;
            format = area->format;
        }
        std::string l = host.language();
        if (!host.confirm(tr(l, "app.saveChanges"), tr(l, "app.save"), tr(l, "app.dontSave"))) return Err::ok;
        if (Err e = saveFile(host, area, path, true, format); e != Err::ok) return e;
        std::lock_guard g(area->mutex);
        return area->document.modified ? Err::cancelled : Err::ok;                      // the dialog for the file was cancelled
    };
    switch (c) {
        case 1: case 2: {
            cancelEntry(area);
            return undoStep(host, area, c == 2);
        }
        case 3: return copyCells(host, area, true);
        case 4: return copyCells(host, area, false);
        case 5: return pasteSpecial(host, area, partAll);
        case 7: { Selection s; { std::lock_guard g(area->mutex); s.set(area->document.all()); } return changeSelection(host, area, s); }
        case 20: return host.fullScreen(area);
        case 100: {
            if (Err e = offerSave(); e != Err::ok) return e;
            return locked([&](Area& a) {
                Document d;
                d.automatic = a.document.automatic;
                d.allowedVariables = a.document.allowedVariables;
                d.allowedMethods = a.document.allowedMethods;
                d.allowedCommands = a.document.allowedCommands;
                std::int32_t columns, rows;
                { std::lock_guard k(globalMutex()); columns = pluginSettings().v[2]; rows = pluginSettings().v[3]; }
                d.reset(columns, rows);
                a.replaceDocument(std::move(d), user || a.document.canUndo() ? "undo.new" : nullptr);        // as for other changes by code
                a.document.modified = false;
                a.path.clear();
                a.warnings.clear();
                a.sheets.clear();
                a.selection.clear();
                a.current = a.previous = {1, 1};
                a.columns = a.rows = {Pane{}};
                a.activeColumnPane = a.activeRowPane = 0;
                a.sortedColumn = a.sortOrder = 0;
                a.fitDocument();
            });
        }
        case 101: if (Err e = offerSave(); e != Err::ok) return e; { std::lock_guard g(area->mutex); user |= area->document.canUndo(); } return openFile(host, area, "", false, user);
        case 102: { std::string p; std::int32_t f; { std::lock_guard g(area->mutex); p = area->path; f = area->format; } return saveFile(host, area, p, true, f); }
        case 103: return saveFile(host, area, "", true, 0);
        case 104: { auto b = exportBytes(host, area, 0, nullptr); return b ? host.saveTemplate(area, b.value) : b.error; }
        case 106: return step("undo.area", [&](Area& a) { a.document.edit().exportArea = a.selection.empty() ? a.targets()[0] : a.selection.bounds(); return Err::ok; });
        case 107: return step("undo.area", [&](Area& a) { a.document.edit().exportArea = {}; return Err::ok; });
        case 115: return step("undo.area", [&](Area& a) { a.document.edit().print.area = a.selection.empty() ? a.targets()[0] : a.selection.bounds(); return Err::ok; });
        case 116: return step("undo.area", [&](Area& a) { a.document.edit().print.area = {}; return Err::ok; });
        case 108: case 117: { Range r; { std::lock_guard g(area->mutex); r = c == 108 ? area->document.sheet().exportArea : area->document.sheet().print.area; } if (Err e = goTo(host, area, {r.left, r.top}); e != Err::ok) return e; Selection s; s.set(r); return changeSelection(host, area, s); }
        case 110: { PrintSetup p; { std::lock_guard g(area->mutex); p = area->document.sheet().print; } Err e = host.pageSetup(p); if (e != Err::ok) return e == Err::cancelled ? Err::ok : e; return step("undo.print", [&](Area& a) { a.document.edit().print = p; return Err::ok; }); }
        case 113: return printArea(host, area, true);
        case 114: return printArea(host, area, false);
        case 119: return locked([&](Area& a) { a.document.automatic = !a.document.automatic; if (a.document.automatic) a.document.recalculate(false); });
        case 120: refreshLinks(host, area); return locked([&](Area& a) { bool was = a.document.automatic; a.document.automatic = true; a.document.recalculate(true); Range u = a.document.used(); if (!was && u.left) { std::vector<Pos> v; a.document.sheet().grid.each(u, [&](Pos p, const Cell& k) { if (k.formula) v.push_back(p); }); for (Pos p : v) a.document.value(p); } a.document.automatic = was; });
        case 121: settle(host, area); return step("undo.freeze", [&](Area& a) { a.document.freezeReferences(); return Err::ok; });
        case 122: { std::vector<std::pair<std::int32_t, std::int32_t>> v; std::int32_t k; { std::lock_guard g(area->mutex); v = area->repeatProperties; k = area->repeatCommand; } return v.empty() ? runCommand(host, area, k) : applyProperties(host, area, v); }
        case 124: return step("undo.move", [&](Area& a) {
            Range from = move(a);
            Pos to = a.moveTarget;
            if (Err e = a.document.move(from, to); e != Err::ok) return e;
            a.previous = a.current;
            a.current = to;
            a.selection.set({to.col, to.row, to.col + from.right - from.left, to.row + from.bottom - from.top});
            a.moveSource = {};
            return Err::ok;
        });
        case 126: case 128: {
            Area::Find f;
            Pos at;
            { std::lock_guard g(area->mutex); f = area->find; at = area->current; }
            if (c == 128) {                                                              // the current cell when it matches, then on to the next one
                if (findCell(host, area, f, at, false) == at) {
                    { std::lock_guard g(area->mutex); area->document.begin("undo.replace"); }
                    if (Err e = replaceCell(host, area, f, at); e != Err::ok) { takeBack(host, area); if (e != Err::readOnly && e != Err::locked) return e; }
                    else changed(host, area, at.col, at.row);
                }
            }
            Pos p = findCell(host, area, f, at, true);
            if (!p.col) p = findCell(host, area, f, {1, 1}, false);                      // from the top again
            if (!p.col) { host.beep(); return Err::ok; }
            return goTo(host, area, p);
        }
        case 130: { Range u; { std::lock_guard g(area->mutex); u = area->document.used(); } return goTo(host, area, u.left ? Pos{u.right, u.bottom} : Pos{1, 1}); }
        case 132: case 133: {
            Range r;
            std::int32_t key;
            bool isDynamic;
            { std::lock_guard g(area->mutex); r = area->targets()[0]; key = std::clamp(area->current.col, r.left, r.right); isDynamic = area->document.sheet().dynamic.contains({key, 1}); }
            if (isDynamic || r.top == r.bottom) return sortColumn(host, area, key, c - 130);
            return step("undo.sort", [&](Area& a) { return a.document.sort(r, true, {{key, c == 132}}); });
        }
        case 134: case 135: {
            if (Err e = step("undo.fill", [&](Area& a) { for (const Range& r : a.targets()) if (Err x = a.document.fill(r, c == 134); x != Err::ok) return x; return Err::ok; }, true); e != Err::ok) return e;
            return changed(host, area, 0, 0);
        }
        case 144: return locked([&](Area& a) { a.properties[area::horGrid] = a.properties[area::vertGrid] = !state.checked; });
        case 147: return locked([&](Area& a) { a.pageBreaks = !a.pageBreaks; });
        case 148: return locked([&](Area& a) { a.references = !a.references; });
        case 149: return locked([&](Area& a) { a.pictures = !a.pictures; });
        case 155: case 156: return step("undo.insert", [&](Area& a) { auto v = lines(a, c == 156); for (auto i = v.rbegin(); i != v.rend(); ++i) if (Err e = a.document.insert(c == 156, i->first, i->second - i->first + 1); e != Err::ok) return e; return Err::ok; });
        case 174: case 177: { bool rows = c == 177; std::vector<std::pair<std::int32_t, std::int32_t>> v; { std::lock_guard g(area->mutex); v = lines(*area, rows); } for (auto [x, y] : v) if (Err e = autoSize(host, area, rows, x, y); e != Err::ok) return e; return Err::ok; }
        case 175: case 178: return dims(c == 178, [](Dimension& d) { d.size = -1; });
        case 179: case 181: return dims(c == 181, [](Dimension& d) { d.hidden = true; });
        case 180: case 182: return dims(c == 182, [](Dimension& d) { d.hidden = false; if (!d.size) d.size = -1; });
        case 183: case 184: return style(prop::hidden, c == 183);
        case 185: case 186: return style(prop::locked, c == 185);
        case 189: case 190: case 191: case 192: return style(prop::horizontal, c - 189);
        case 196: return style(prop::bold, !state.checked);
        case 197: return style(prop::italic, !state.checked);
        case 198: return style(prop::underline, !state.checked);
        case 199: case 200: case 201: { std::int32_t f; { std::lock_guard g(area->mutex); f = state.checked ? 0 : area->document.formatId(c == 199 ? kScientific : c == 200 ? kPercent : kMoney); } return style(prop::formatNum, f); }
        case 203: return applyBorders(host, area, frame({3}));
        case 204: return applyBorders(host, area, frame({0, 1, 2, 3}));
        case 205: return applyBorders(host, area, frame({0, 2, 5}));
        case 206: return applyBorders(host, area, frame({1, 3, 4}));
        case 207: return applyBorders(host, area, frame({0, 1, 2, 3, 4, 5}));
        case 208: { BorderFrame f; for (Edge& e : f.e) e = {0, 0}; return applyBorders(host, area, f); }
        case 211: case 212: return step("undo.break", [&](Area& a) { std::int32_t i = c == 212 ? a.current.row : a.current.col; a.document.changeDims(c == 212, i, i, [&](Dimension& d) { d.breakBefore = !state.checked; }); return Err::ok; });
        case 221: cancelEntry(area); host.redraw(*area); return Err::ok;
        case 222: return Err::ok;                                                        // done above
        case 230: return clearCells(host, area, partFormulas);
        case 231: return clearCells(host, area, partValues);
        case 232: return clearCells(host, area, partFormats);
        case 233: return clearCells(host, area, partBorders);
        case 234: return clearCells(host, area, partAll);
        default: return Err::unavailable;
    }
}

}  // namespace pv
