// The dialogs of the editor. Each loads its values when it opens and applies them as one undo step.
#include "EditorImpl.h"
#include "ImGuiSkia.h"
#include "core/Format.h"
#include "core/Text.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace pv::ui {
namespace {
int grow(ImGuiInputTextCallbackData* d) { if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto* s = static_cast<std::string*>(d->UserData); s->resize(std::size_t(d->BufTextLen)); d->Buf = s->data(); } return 0; }
const char* kStyleKeys[][2] = {{"backEven", "11"}, {"backOdd", "12"}, {"textEven", "13"}, {"textOdd", "14"}, {"zeroEven", "15"}, {"zeroOdd", "16"}, {"minusEven", "17"}, {"minusOdd", "18"}};
const char* kEdges[] = {"edge.left", "edge.top", "edge.right", "edge.bottom", "edge.innerHor", "edge.innerVert"};
const char* kHeaders[] = {"print.headerLeft", "print.headerCenter", "print.headerRight", "print.footerLeft", "print.footerCenter", "print.footerRight"};
std::string styleKey(std::int32_t p) { return "style." + std::to_string(p); }
bool mixed(std::int32_t p, std::int32_t v) {
    if (p >= prop::backEven && p <= prop::minusOdd) return false;
    if (p == prop::horizontal || p == prop::vertical || p == prop::rotation) return v == 255;
    if (p == prop::basedOn || (p >= prop::formatAlpha && p <= prop::formatPicture) || p == prop::font || p == prop::size) return v == 65535;
    return v == 2;
}
}  // namespace

// ---- rows of a dialog ---------------------------------------------------------------------------------------------------

void EditorImpl::label(const char* key) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(t(key).c_str());
    ImGui::SameLine(float(150 * scale));
}
bool EditorImpl::typedText(const char* id, std::string& s, double w, int flags) {
    ImGui::SetNextItemWidth(float(w * scale));
    return ImGui::InputText(id, s.data(), s.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, grow, &s);
}
bool EditorImpl::textRow(const char* key, double w, bool lines) {
    label(key);
    std::string id = std::string("##") + key, &s = text[key];
    bool c = lines ? ImGui::InputTextMultiline(id.c_str(), s.data(), s.capacity() + 1, {float(w * scale), float(60 * scale)}, ImGuiInputTextFlags_CallbackResize, grow, &s) : typedText(id.c_str(), s, w);
    if (c) touched.insert(key);
    return c;
}
bool EditorImpl::comboRow(const char* key, const std::vector<std::string>& items, int first) {
    label(key);
    std::int32_t& v = choice[key];
    int i = v == kMixed ? -1 : v - first;
    ImGui::SetNextItemWidth(float(220 * scale));
    bool changed = false;
    if (ImGui::BeginCombo((std::string("##") + key).c_str(), i >= 0 && i < int(items.size()) ? items[std::size_t(i)].c_str() : "")) {
        for (int n = 0; n < int(items.size()); ++n) { if (pick(items[std::size_t(n)], n == i, n)) { v = n + first; touched.insert(key); changed = true; } if (n == i) ImGui::SetItemDefaultFocus(); }
        ImGui::EndCombo();
    }
    return changed;
}
bool EditorImpl::checkRow(const char* key) {
    std::int32_t& v = choice[key];
    bool on = v == 1, mix = v == kMixed;
    if (mix) ImGui::PushItemFlag(ImGuiItemFlags_MixedValue, true);
    bool c = ImGui::Checkbox((t(key) + "##" + key).c_str(), &on);
    if (mix) ImGui::PopItemFlag();
    if (c) { v = mix ? 1 : on; touched.insert(key); }
    return c;
}
void EditorImpl::colorRow(const char* key, bool automatic) {
    std::int32_t& v = choice[key];
    std::int32_t c = v == kMixed ? -1 : v;
    ImVec4 k{float(std::max(0, c) >> 16 & 255) / 255.f, float(std::max(0, c) >> 8 & 255) / 255.f, float(std::max(0, c) & 255) / 255.f, 1};
    ImGui::PushID(key);
    if (c >= 0) { if (ImGui::ColorButton("##open", k, ImGuiColorEditFlags_NoTooltip, {float(74 * scale), float(18 * scale)})) ImGui::OpenPopup("##colors"); }
    else if (ImGui::Button((c == -3 ? t("color.none") : std::string("-")).c_str(), {float(74 * scale), 0})) ImGui::OpenPopup("##colors");
    if (ImGui::BeginPopup("##colors")) { if (palette(key, c, automatic)) { v = c; touched.insert(key); ImGui::CloseCurrentPopup(); } else if (c >= 0) v = c; ImGui::EndPopup(); }
    ImGui::PopID();
}
void EditorImpl::formatRow(const char* key) {                                     // a format to type, or one of the document's
    label(key);
    std::string& s = text[key];
    if (typedText((std::string("##") + key).c_str(), s, 192)) touched.insert(key);
    ImGui::SameLine(0, 2);
    if (ImGui::BeginCombo((std::string("##list") + key).c_str(), "", ImGuiComboFlags_NoPreview)) {
        if (ImGui::Selectable(t("format.general").c_str(), s.empty())) { s.clear(); touched.insert(key); }
        for (const auto& [id, f] : area->document.sheet().formats) if (pick(f, s == f, id)) { s = f; touched.insert(key); }
        ImGui::EndCombo();
    }
}
bool EditorImpl::tableRow(const char* key) {
    label(key);
    std::int32_t& v = choice[key];
    std::string now;
    if (!v && !catalog.tables.empty()) v = catalog.tables[0].number;
    for (const auto& k : catalog.tables) if (k.number == v) now = k.name;
    ImGui::SetNextItemWidth(float(220 * scale));
    bool c = false;
    if (ImGui::BeginCombo((std::string("##") + key).c_str(), now.c_str())) { for (const auto& k : catalog.tables) if (ImGui::Selectable((k.name + "##" + std::to_string(k.number)).c_str(), k.number == v)) { c = v != k.number; v = k.number; } ImGui::EndCombo(); }
    return c;
}
bool EditorImpl::fieldRow(const char* key, const char* tableKey, bool none) {
    label(key);
    std::int32_t& v = choice[key];
    const Catalog::Table* table = nullptr;
    for (const auto& k : catalog.tables) if (k.number == choice[tableKey]) table = &k;
    std::string now = none && !v ? "-" : "";
    if (table) { bool found = none && !v; for (const auto& f : table->fields) if (f.first == v) { now = f.second.field; found = true; } if (!found && !table->fields.empty()) { v = none ? 0 : table->fields[0].first; now = none ? "-" : table->fields[0].second.field; } }
    ImGui::SetNextItemWidth(float(220 * scale));
    bool c = false;
    if (ImGui::BeginCombo((std::string("##") + key).c_str(), now.c_str())) {
        if (none && ImGui::Selectable("-", !v)) { v = 0; c = true; }
        if (table) for (const auto& f : table->fields) if (ImGui::Selectable((f.second.field + "##" + std::to_string(f.first)).c_str(), f.first == v)) { v = f.first; c = true; }
        ImGui::EndCombo();
    }
    return c;
}
std::optional<std::int32_t> EditorImpl::numberOf(const char* key, double least, double most) {
    char* end = nullptr;
    const std::string& s = text[key];
    double v = std::strtod(s.c_str(), &end);
    if (s.empty() || *end || !(v >= least && v <= most)) { message = t("message.number") + " " + t(key) + ": " + std::to_string(int(least)) + " - " + std::to_string(int(most)); messageUntil = std::chrono::steady_clock::now() + std::chrono::seconds(5); return {}; }
    return std::int32_t(std::lround(v));
}
std::string EditorImpl::fieldName(FieldRef f) const {
    for (const auto& k : catalog.tables) if (k.number == f.table) for (const auto& q : k.fields) if (q.first == f.field) return "[" + k.name + "]" + q.second.field;
    return "[" + std::to_string(f.table) + "]" + std::to_string(f.field);
}

// ---- the style pages, for cells and for style sheets -----------------------------------------------------------------------------

void EditorImpl::loadStyle(const std::function<std::int32_t(std::int32_t)>& get) {
    for (std::int32_t p = 0; p < prop::count; ++p) {
        if (p == 5 || p == prop::face) continue;
        std::int32_t v = get(p);
        choice[styleKey(p)] = mixed(p, v) ? kMixed : v;
    }
    auto of = [&](std::int32_t p, auto fn) { std::int32_t v = choice[styleKey(p)]; return v == kMixed ? std::string() : fn(v); };
    text["style.19"] = of(prop::font, [&](std::int32_t v) { return area->document.fontName(v); });
    text["style.20"] = of(prop::size, [&](std::int32_t v) { return std::to_string(v); });
    for (std::int32_t p : {prop::formatAlpha, prop::formatNum, prop::formatBool}) text[styleKey(p)] = of(p, [&](std::int32_t v) { return area->document.formatText(v); });
    touched.clear();
}
std::vector<std::pair<std::int32_t, std::int32_t>> EditorImpl::changedStyle() {
    std::vector<std::pair<std::int32_t, std::int32_t>> v;
    Document& d = area->document;
    for (std::int32_t p = 0; p < prop::count; ++p) {
        std::string k = styleKey(p);
        if (!touched.count(k)) continue;
        if (p == prop::font) { if (!trim(text[k]).empty()) v.push_back({p, d.fontId(trim(text[k]))}); }
        else if (p == prop::size) { if (int n = std::atoi(text[k].c_str()); n >= 1 && n <= 1000) v.push_back({p, n}); }
        else if (p == prop::formatAlpha || p == prop::formatNum || p == prop::formatBool) v.push_back({p, text[k].empty() ? 0 : d.formatId(text[k])});
        else if (choice[k] != kMixed) v.push_back({p, choice[k]});
    }
    return v;
}
void EditorImpl::styleRows() {
    if (!ImGui::BeginTabBar("##pages")) return;
    auto page = [&](const char* key) { return ImGui::BeginTabItem((t(key) + "###" + key).c_str()); };
    ImVec2 room{float(400 * scale), float(268 * scale)};
    if (page("page.font")) {
        ImGui::BeginChild("##p", room);
        label("style.19");
        if (typedText("##font", text["style.19"], 220)) touched.insert("style.19");
        const auto& all = render::families();
        std::string low = touched.count("style.19") ? lower(text["style.19"]) : "";
        if (ImGui::BeginListBox("##fonts", {float(376 * scale), float(112 * scale)})) {
            std::vector<const std::string*> some;
            for (const auto& s : all) if (low.empty() || lower(s).find(low) != std::string::npos) some.push_back(&s);
            ImGuiListClipper clip;
            clip.Begin(int(some.size()));
            while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) if (ImGui::Selectable(some[std::size_t(i)]->c_str(), sameName(*some[std::size_t(i)], text["style.19"]))) { text["style.19"] = *some[std::size_t(i)]; touched.insert("style.19"); }
            ImGui::EndListBox();
        }
        textRow("style.20", 60);
        for (int p = prop::bold; p <= prop::extended; ++p) { checkRow(styleKey(p).c_str()); if ((p - prop::bold) % 3 != 2 && p != prop::extended) ImGui::SameLine(float((p - prop::bold) % 3 == 0 ? 130 : 260) * float(scale)); }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (page("page.color")) {
        ImGui::BeginChild("##p", room);
        ImGui::Dummy({0, 0});
        ImGui::SameLine(float(150 * scale)); ImGui::TextUnformatted(t("color.even").c_str());
        ImGui::SameLine(float(250 * scale)); ImGui::TextUnformatted(t("color.odd").c_str());
        static const char* names[] = {"color.background", "color.text", "color.zero", "color.minus"};
        for (int i = 0; i < 4; ++i) { label(names[i]); colorRow(("style." + std::string(kStyleKeys[i * 2][1])).c_str(), i == 0); ImGui::SameLine(float(250 * scale)); colorRow(("style." + std::string(kStyleKeys[i * 2 + 1][1])).c_str(), i == 0); }
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (page("page.alignment")) {
        ImGui::BeginChild("##p", room);
        comboRow("style.29", {t("align.default"), t("align.left"), t("align.center"), t("align.right")});
        comboRow("style.30", {t("align.default"), t("align.top"), t("align.middle"), t("align.bottom")});
        comboRow("style.31", {"0\xC2\xB0", "90\xC2\xB0", "180\xC2\xB0", "270\xC2\xB0"});
        checkRow("style.33");
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (page("page.format")) {
        ImGui::BeginChild("##p", room);
        formatRow("style.7");
        formatRow("style.6");
        formatRow("style.8");
        static std::vector<std::string> dates;
        static std::string datesIn;
        if (datesIn != language) {
            dates.clear();
            datesIn = language;
            double at = std::floor(area->document.time());
            for (int i = 0; i <= 21; ++i) { Style s = Document::defaults(); s.v[prop::formatDateTime] = i; dates.push_back(std::to_string(i) + "   " + area->document.displayValue(Value::ofDateTime(at), s)); }
        }
        comboRow("style.9", dates);
        std::vector<std::string> pictures{t("format.general")};
        for (int i = 1; i <= 6; ++i) pictures.push_back(t("mapping." + std::to_string(i)));
        comboRow("style.10", pictures);
        checkRow("style.32");
        ImGui::Spacing();
        label("format.sample");
        Style s = Document::defaults();
        if (std::string f = text["style.7"]; !f.empty()) s.v[prop::formatNum] = area->document.formatId(f, false);
        std::string sample;
        for (double n : {1234.567, 0.0, -1234.567}) sample += (sample.empty() ? "" : "      ") + (text["style.7"].empty() || s.get(prop::formatNum) ? area->document.displayValue(Value::of(n), s) : formatNumber(n, text["style.7"]));
        ImGui::TextUnformatted(sample.c_str());
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (page("page.attributes")) {
        ImGui::BeginChild("##p", room);
        for (std::int32_t p : {prop::locked, prop::hidden, prop::spellcheck, prop::usePictureHeight}) checkRow(styleKey(p).c_str());
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}
void EditorImpl::loadSheet() {
    Style s;
    std::int32_t id = sheetNow;
    for (int depth = 0; depth < 16; ++depth) {
        auto i = std::find_if(sheets.begin(), sheets.end(), [&](const StyleSheet& x) { return x.id == id; });
        if (i == sheets.end()) break;
        s.over(i->style);
        if (i->style.has(prop::basedOn) && i->style.get(prop::basedOn) != id) id = i->style.get(prop::basedOn);
        else if (id != -1 && !i->builtIn) id = -1;
        else break;
    }
    Style d = Document::defaults();
    loadStyle([&](std::int32_t p) { return s.has(p) ? s.get(p) : d.get(p); });
}
void EditorImpl::keepSheet() { auto v = changedStyle(); for (StyleSheet& s : sheets) if (s.id == sheetNow) for (auto [p, x] : v) s.style.set(p, x); touched.clear(); }

// ---- opening -------------------------------------------------------------------------------------------------------------------------

void EditorImpl::closeDialog() {
    dialog = 0;
    text.clear();
    choice.clear();
    touched.clear();
    rows.clear();
    sheets.clear();
    pages = {};
    if (pageTexture) { removeTexture(pageTexture); pageTexture = 0; }
    pageShown = -1;
    frames = std::max(frames, 3);
}
void EditorImpl::openDialog(std::int32_t c) {
    if (c == 139 || c == 160 || (c >= 193 && c <= 195) || c == 209 || c == 210) {   // these are lists
        Point at{cells.x + 8, cells.y + 8};
        for (const Button& b : buttons) if (b.command == c) at = {b.box.x, b.box.bottom()};
        openList(c, at);
        return;
    }
    closeDialog();
    dialog = c;
    dialogNew = true;
    dialogFrames = 3;
    row = -1;
    Document& d = area->document;
    const Sheet& s = d.sheet();
    auto n = [](double v) { return std::to_string(std::int32_t(std::lround(v))); };
    Range target = area->targets()[0];
    switch (c) {
        case 109: text = {{"info.title", s.info.title}, {"info.subject", s.info.subject}, {"info.author", s.info.author}, {"info.company", s.info.company}, {"info.comment", s.info.comment}}; break;
        case 111:
            for (std::size_t i = 0; i < 6; ++i) text[kHeaders[i]] = s.print.headers[i];
            text["print.left"] = n(s.print.v[0]); text["print.top"] = n(s.print.v[1]); text["print.right"] = n(s.print.v[2]); text["print.bottom"] = n(s.print.v[3]);
            text["print.columns"] = s.print.v[4] ? columnName(s.print.v[4]) + ":" + columnName(std::max(s.print.v[4], s.print.v[5])) : "";
            text["print.rows"] = s.print.v[6] ? n(s.print.v[6]) + ":" + n(std::max(s.print.v[6], s.print.v[7])) : "";
            text["print.scale"] = n(s.print.v[20]);
            text["print.copies"] = n(s.print.v[21]);
            choice = {{"print.titles", s.print.v[8]}, {"print.centered", s.print.v[9]}, {"print.adjust", s.print.v[10]}, {"print.frame", s.print.v[11]}, {"print.grid", s.print.v[12]}, {"print.orientation", s.print.v[19]}, {"print.color", s.print.v[23]}};
            break;
        case 112: pages = render::paginate(*area); pageAsked = 0; pageZoom = 0; break;
        case 118:
            for (auto [k, p] : {std::pair{"pref.vertScroll", area::vertScrollbar}, {"pref.horScroll", area::horScrollbar}, {"pref.horGrid", area::horGrid}, {"pref.vertGrid", area::vertGrid}, {"pref.sizeColumns", area::resizableColumns}, {"pref.sizeRows", area::resizableRows}}) choice[k] = area->get(p) != 0;
            choice["pref.pictures"] = area->pictures;
            text["pref.columns"] = n(s.columns);
            text["pref.rows"] = n(s.rows);
            break;
        case 123: case 235: choice = {{"part.values", 1}, {"part.formulas", 1}, {"part.formats", 1}, {"part.borders", 1}}; break;
        case 125: case 127: text = {{"find.text", area->find.text}, {"find.replacement", area->find.replacement}}; choice = {{"find.in", !area->find.values}, {"find.whole", area->find.whole}}; break;
        case 129: case 170:
            for (const NamedRange& r : s.names) rows.push_back({r.name + "   " + cellName({r.range.left, r.range.top}) + (r.range.single() ? "" : ":" + cellName({r.range.right, r.range.bottom})), {}, r.name});
            if (c == 170) { std::string k = d.nameAt(area->current); text["name.name"] = k.substr(0, k.find(';')); } else text["goto.cell"] = "";
            break;
        case 131:
            choice["sort.lines"] = 0;
            for (int i = 0; i < 4; ++i) { text["sort.key" + n(i + 1)] = i ? "" : columnName(std::clamp(area->current.col, target.left, target.right)); choice["sort.descending" + n(i + 1)] = 0; }
            break;
        case 136: case 154: choice["shift"] = 0; break;
        case 173: text["size.width"] = n(d.columnWidth(target.left)); break;
        case 176: text["size.height"] = n(d.rowHeight(target.top)); break;
        case 187: { auto all = area->targets(); loadStyle([&](std::int32_t p) { std::int32_t v = d.rangeProperty(all[0], p); for (std::size_t i = 1; i < all.size(); ++i) if (d.rangeProperty(all[i], p) != v) return (p >= prop::backEven && p <= prop::minusOdd) ? kMixed : p == prop::horizontal || p == prop::vertical || p == prop::rotation ? 255 : p == prop::basedOn || (p >= prop::formatAlpha && p <= prop::formatPicture) || p == prop::font || p == prop::size ? 65535 : 2; return v; }); break; }
        case 188: sheets = s.sheets; nextSheet = s.nextSheet; sheetNow = -1; if (std::int32_t k = d.style(area->current).get(prop::basedOn); d.styleSheet(k)) sheetNow = k; loadSheet(); break;
        case 202: {
            auto edge = [&](std::size_t i) -> std::pair<std::int32_t, std::int32_t> {
                bool side = i == 0 || i == 2 || i == 5;
                std::int32_t from = side ? target.top : target.left, to = side ? target.bottom : target.right;
                std::vector<std::int32_t> at;
                if (i == 5) for (std::int32_t x = target.left; x < target.right && at.size() < 60; ++x) at.push_back(x);
                else if (i == 4) for (std::int32_t y = target.top; y < target.bottom && at.size() < 60; ++y) at.push_back(y);
                else at.push_back(i == 0 ? target.left - 1 : i == 1 ? target.top - 1 : i == 2 ? target.right : target.bottom);
                std::optional<Edge> one;
                for (std::int32_t a : at) for (std::int32_t b = from; b <= std::min(to, from + 200); ++b) { Edge e = side ? d.bordersAt({a, b}).right : d.bordersAt({b, a}).bottom; if (e.style < 0) e = {}; if (e.style < 0) e.style = 0; if (!one) one = e; else if (!(*one == e)) return {kMixed, kMixed}; }
                return one ? std::pair{one->style, one->color} : std::pair{0, 0};
            };
            for (std::size_t i = 0; i < 6; ++i) { auto [k, color] = edge(i); choice[kEdges[i]] = k; choice[std::string(kEdges[i]) + ".color"] = color; }
            break;
        }
        case 213: loadCatalog(); choice = {{"import.direction", 0}, {"import.text", 0}}; break;
        case 214: loadCatalog(); choice = {{"report.detail", 1}, {"report.insert", 0}}; break;
        case 215: {
            loadCatalog();
            const Cell* k = d.cell(area->current);
            const Link* l = k && k->extra ? &k->extra->link : nullptr;
            choice["link.kind"] = l && l->kind == Link::Kind::field ? 0 : l && l->kind == Link::Kind::variable ? 1 : tableCount ? 0 : 1;
            if (l) { text["link.variable"] = l->variable; choice["data.table"] = l->table; choice["data.field"] = l->field; }
            s.grid.each(d.all(), [&](Pos p, const Cell& x) { if (x.extra && x.extra->link.kind != Link::Kind::none && rows.size() < 5000) rows.push_back({cellName(p), {p.col, p.row, x.extra->link.table, x.extra->link.field}, x.extra->link.variable}); });
            break;
        }
        case 217: loadCatalog(); choice["link.kind"] = 0; break;
        case 218: case 219:
            if (c == 218) loadCatalog();
            for (const DynamicColumn& k : s.dynamic.columns) if ((k.kind == DynamicColumn::Kind::array) == (c == 219)) rows.push_back({k.variable, {k.table, k.field, k.type, std::int32_t(k.kind)}, k.kind == DynamicColumn::Kind::calculated ? k.method : k.variable});
            if (s.dynamic.master) choice["data.table"] = s.dynamic.master;
            break;
        case pictureDialog: {
            if (picture < 0) { dialog = 0; return; }
            const FloatingPicture& f = s.pictures[std::size_t(picture)];
            text = {{"picture.column", columnName(f.anchor.col)}, {"picture.row", n(f.anchor.row)}, {"picture.dx", n(f.dx)}, {"picture.dy", n(f.dy)}, {"picture.width", n(f.width)}, {"picture.height", n(f.height)}};
            choice = {{"picture.mapping", f.mapping}, {"picture.background", f.background}, {"picture.locked", f.locked}, {"picture.fixed", f.fixedSize}};
            break;
        }
        default: closeDialog(); break;
    }
}

// ---- drawing ---------------------------------------------------------------------------------------------------------------------------

void EditorImpl::previewBody() {
    int count = int(pages.pages.size());
    auto button = [&](const char* key, bool on) { ImGui::BeginDisabled(!on); bool b = ImGui::Button(t(key).c_str()); ImGui::EndDisabled(); ImGui::SameLine(); return b; };
    if (button("preview.previous", pageAsked > 0)) --pageAsked;
    if (button("preview.next", pageAsked + 1 < count)) ++pageAsked;
    ImGui::Text("%d / %d", count ? pageAsked + 1 : 0, count);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(float(110 * scale));
    std::string now = pageZoom ? std::to_string(int(pageZoom * 100)) + "%" : t("preview.whole");
    if (ImGui::BeginCombo("##zoom", now.c_str())) { if (ImGui::Selectable(t("preview.whole").c_str(), !pageZoom)) pageZoom = 0; for (double z : {0.5, 0.75, 1.0, 1.5, 2.0, 3.0}) if (ImGui::Selectable((std::to_string(int(z * 100)) + "%").c_str(), pageZoom == z)) pageZoom = z; ImGui::EndCombo(); }
    ImGui::SameLine();
    if (ImGui::Button(commandName(language, 114).c_str())) { closeDialog(); send(114); return; }
    ImGui::SameLine();
    if (ImGui::Button(t("button.close").c_str())) { closeDialog(); return; }
    ImVec2 room = ImGui::GetContentRegionAvail();
    ImGui::BeginChild("##page", room, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    room = ImGui::GetContentRegionAvail();
    if (count) {
        double z = pageZoom ? pageZoom * scale : std::max(0.05, std::min(double(room.x - 4) / pages.width, double(room.y - 4) / pages.height));
        if (pageShown != pageAsked || std::fabs(z - pageScale) > 1e-6) {
            int w = 0, h = 0;
            if (pageTexture) { removeTexture(pageTexture); pageTexture = 0; }
            if (auto b = render::pageImage(*area, pages, std::size_t(pageAsked), z, &w, &h)) { pageTexture = addTexture(b.value.data(), w, h); pageSize = {float(w), float(h)}; }
            pageShown = pageAsked;
            pageScale = z;
        }
        if (pageTexture) { ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (room.x - pageSize.x) / 2)); ImGui::Image(ImTextureID(pageTexture), {pageSize.x, pageSize.y}); }
    } else ImGui::TextUnformatted(t("preview.empty").c_str());
    ImGui::EndChild();
}

void EditorImpl::dialogBody() {
    Document& d = area->document;
    auto list = [&](const char* id, double w, double h, auto draw) { if (ImGui::BeginListBox(id, {float(w * scale), float(h * scale)})) { for (int i = 0; i < int(rows.size()); ++i) { ImGui::PushID(i); draw(i); ImGui::PopID(); } ImGui::EndListBox(); } };
    auto radio = [&](const char* key, std::initializer_list<const char*> labels, bool inLine = true) { int i = 0; for (const char* s : labels) { if (i && inLine) ImGui::SameLine(); if (ImGui::RadioButton((t(s) + "##" + key).c_str(), choice[key] == i)) choice[key] = i; ++i; } };
    auto off = [&](bool disabled, auto fn) { ImGui::BeginDisabled(disabled); fn(); ImGui::EndDisabled(); };
    auto removeRow = [&](const char* all) { off(row < 0 || row >= int(rows.size()), [&] { if (ImGui::Button(t("button.delete").c_str())) { rows.erase(rows.begin() + row); row = -1; touched.insert("rows"); } }); if (all) { ImGui::SameLine(); off(rows.empty(), [&] { if (ImGui::Button(t(all).c_str())) { rows.clear(); row = -1; touched.insert("rows"); } }); } };
    switch (dialog) {
        case 109: {
            for (const char* k : {"info.title", "info.subject", "info.author", "info.company"}) textRow(k, 260);
            textRow("info.comment", 260, true);
            Style s = Document::defaults();
            for (auto [k, v] : {std::pair{"info.created", d.sheet().info.created}, {"info.modified", d.sheet().info.modified}}) { label(k); ImGui::TextUnformatted(v ? d.displayValue(Value::ofDateTime(v), s).c_str() : "-"); }
            break;
        }
        case 111:
            if (!ImGui::BeginTabBar("##pages")) break;
            if (ImGui::BeginTabItem((t("print.headers") + "###h").c_str())) { for (const char* k : kHeaders) textRow(k, 260); ImGui::TextDisabled("%s", t("print.codes").c_str()); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem((t("print.options") + "###o").c_str())) { for (const char* k : {"print.titles", "print.grid", "print.frame", "print.centered", "print.adjust"}) checkRow(k); comboRow("print.orientation", {t("print.portrait"), t("print.landscape")}); comboRow("print.color", {t("print.blackWhite"), t("print.inColor")}, 2); textRow("print.scale", 60); textRow("print.copies", 60); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem((t("print.margins") + "###m").c_str())) { for (const char* k : {"print.left", "print.top", "print.right", "print.bottom"}) textRow(k, 60); ImGui::TextDisabled("%s", t("print.points").c_str()); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem((t("print.repeat") + "###r").c_str())) { textRow("print.columns", 90); textRow("print.rows", 90); ImGui::TextDisabled("%s", t("print.repeatHint").c_str()); ImGui::EndTabItem(); }
            ImGui::EndTabBar();
            break;
        case 118:
            ImGui::SeparatorText(t("pref.scrollBars").c_str()); checkRow("pref.vertScroll"); ImGui::SameLine(float(170 * scale)); checkRow("pref.horScroll");
            ImGui::SeparatorText(t("pref.size").c_str()); textRow("pref.columns", 80); textRow("pref.rows", 80);
            ImGui::SeparatorText(t("pref.grid").c_str()); checkRow("pref.horGrid"); ImGui::SameLine(float(170 * scale)); checkRow("pref.vertGrid");
            ImGui::SeparatorText(t("pref.graphics").c_str()); checkRow("pref.pictures");
            ImGui::SeparatorText(t("pref.resize").c_str()); checkRow("pref.sizeColumns"); ImGui::SameLine(float(170 * scale)); checkRow("pref.sizeRows");
            break;
        case 123: case 235: for (const char* k : {"part.values", "part.formulas", "part.formats", "part.borders"}) checkRow(k); break;
        case 125: case 127:
            if (dialogNew) ImGui::SetKeyboardFocusHere();
            textRow("find.text", 260);
            if (dialog == 127) textRow("find.replacement", 260);
            label("find.in"); radio("find.in", {"part.values", "part.formulas"});
            checkRow("find.whole");
            break;
        case 129:
            if (dialogNew) ImGui::SetKeyboardFocusHere();
            textRow("goto.cell", 180);
            list("##names", 340, 130, [&](int i) { if (ImGui::Selectable(rows[std::size_t(i)].label.c_str(), row == i)) { row = i; text["goto.cell"] = rows[std::size_t(i)].s; } });
            break;
        case 170:
            if (dialogNew) ImGui::SetKeyboardFocusHere();
            textRow("name.name", 180);
            list("##names", 340, 130, [&](int i) { if (ImGui::Selectable(rows[std::size_t(i)].label.c_str(), row == i)) { row = i; text["name.name"] = rows[std::size_t(i)].s; } });
            if (row >= 0 && row < int(rows.size())) { if (ImGui::Button(t("button.delete").c_str())) { names_.push_back(rows[std::size_t(row)].s); rows.erase(rows.begin() + row); row = -1; text["name.name"].clear(); } } else off(true, [&] { ImGui::Button(t("button.delete").c_str()); });
            break;
        case 131:
            label("sort.lines"); radio("sort.lines", {"sort.rows", "sort.columns"});
            for (int i = 1; i <= 4; ++i) { std::string k = std::to_string(i); textRow(("sort.key" + k).c_str(), 70); ImGui::SameLine(); std::int32_t& v = choice["sort.descending" + k]; bool on = v; if (ImGui::Checkbox((t("sort.descending") + "##" + k).c_str(), &on)) v = on; }
            break;
        case 136: radio("shift", {"shift.up", "shift.left"}, false); break;
        case 154: radio("shift", {"shift.down", "shift.right"}, false); break;
        case 173: case 176: if (dialogNew) ImGui::SetKeyboardFocusHere(); textRow(dialog == 173 ? "size.width" : "size.height", 80); break;
        case 187: styleRows(); break;
        case 188: {
            auto title = [&](const StyleSheet& s) { std::string k = "sheet." + std::to_string(s.id); return s.builtIn && t(k) != k ? t(k) : s.name; };
            std::string now;
            for (const auto& s : sheets) if (s.id == sheetNow) now = title(s);
            label("sheet.for");
            ImGui::SetNextItemWidth(float(220 * scale));
            if (ImGui::BeginCombo("##sheet", now.c_str())) { for (const auto& s : sheets) if (ImGui::Selectable((title(s) + "##" + std::to_string(s.id)).c_str(), s.id == sheetNow)) { keepSheet(); sheetNow = s.id; loadSheet(); break; } ImGui::EndCombo(); }
            bool builtIn = sheetNow < 0;
            typedText("##sheetName", text["sheet.name"], 150);
            std::string wanted = trim(text["sheet.name"]);
            bool taken = wanted.empty();
            for (const auto& s : sheets) taken |= sameName(s.name, wanted) || sameName(title(s), wanted);
            ImGui::SameLine(); off(taken, [&] { if (ImGui::Button(t("button.new").c_str())) { keepSheet(); sheets.push_back({nextSheet, wanted, {}, false}); sheetNow = nextSheet++; loadSheet(); text["sheet.name"].clear(); } });
            ImGui::SameLine(); off(taken || builtIn, [&] { if (ImGui::Button(t("button.rename").c_str())) { for (auto& s : sheets) if (s.id == sheetNow) s.name = wanted; text["sheet.name"].clear(); } });
            ImGui::SameLine(); off(builtIn, [&] { if (ImGui::Button(t("button.delete").c_str())) { std::erase_if(sheets, [&](const StyleSheet& s) { return s.id == sheetNow; }); for (auto& s : sheets) if (s.style.has(prop::basedOn) && s.style.get(prop::basedOn) == sheetNow) s.style.clear(prop::basedOn); sheetNow = -1; loadSheet(); } });
            styleRows();
            break;
        }
        case 202: {
            static const char* kinds[] = {"border.none", "1", "2", "3", "4", "5", "6", "1-1-1", "2-1-1", "1-1-2", "2-1-2", "2-2-2", "2-3-2", "1/4", "1/2"};
            for (auto [key, on] : {std::pair{"border.removeAll", 0}, {"border.outline", 1}, {"border.all", 2}}) { if (on || std::strcmp(key, "border.removeAll")) ImGui::SameLine(); if (ImGui::Button(t(key).c_str())) for (int i = 0; i < 6; ++i) if (!on || i < 4 || on == 2) { choice[kEdges[i]] = on ? area->borderKind : 0; choice[std::string(kEdges[i]) + ".color"] = area->borderColor; touched.insert(kEdges[i]); } }
            for (const char* k : kEdges) {
                label(k);
                std::int32_t& v = choice[k];
                ImGui::SetNextItemWidth(float(120 * scale));
                if (ImGui::BeginCombo((std::string("##") + k).c_str(), v == kMixed ? "-" : v == 0 ? t(kinds[0]).c_str() : kinds[std::clamp(v, 0, 14)])) { for (int i = 0; i < 15; ++i) if (ImGui::Selectable(i ? kinds[i] : t(kinds[0]).c_str(), v == i)) { v = i; touched.insert(k); } ImGui::EndCombo(); }
                ImGui::SameLine();
                colorRow((std::string(k) + ".color").c_str(), false);
            }
            break;
        }
        case 213:
            if (tableRow("data.table")) rows.clear();
            fieldRow("data.field", "data.table");
            if (ImGui::Button(t("button.add").c_str()) && choice["data.field"]) rows.push_back({"", {choice["data.table"], choice["data.field"]}, ""});
            ImGui::SameLine(); removeRow(nullptr);
            list("##fields", 380, 100, [&](int i) { const auto& r = rows[std::size_t(i)]; if (ImGui::Selectable(fieldName({r.v[0], r.v[1]}).c_str(), row == i)) row = i; });
            comboRow("import.direction", {t("import.down"), t("import.right")});
            checkRow("import.text");
            break;
        case 214:
            textRow("report.title");
            if (tableRow("data.table")) rows.clear();
            fieldRow("report.break", "data.table");
            comboRow("report.detail", {t("report.detail0"), t("report.detail1"), t("report.detail2")});
            fieldRow("data.field", "data.table");
            if (ImGui::Button(t("button.add").c_str()) && choice["data.field"]) rows.push_back({"", {choice["data.table"], choice["data.field"], -1}, ""});
            ImGui::SameLine(); removeRow(nullptr);
            list("##fields", 400, 110, [&](int i) {
                auto& r = rows[std::size_t(i)];
                if (ImGui::Selectable(fieldName({r.v[0], r.v[1]}).c_str(), row == i, ImGuiSelectableFlags_AllowOverlap, {float(230 * scale), 0})) row = i;
                ImGui::SameLine(float(240 * scale));
                ImGui::SetNextItemWidth(float(130 * scale));
                if (ImGui::BeginCombo("##op", t("operator." + std::to_string(r.v[2])).c_str())) { for (int o = -1; o <= 4; ++o) if (ImGui::Selectable(t("operator." + std::to_string(o)).c_str(), o == r.v[2])) r.v[2] = o; ImGui::EndCombo(); }
            });
            checkRow("report.insert");
            break;
        case 215:
            ImGui::TextUnformatted((t("link.cell") + " " + cellName(area->current)).c_str());
            radio("link.kind", {"link.field", "link.variable"});
            if (choice["link.kind"] == 0) { tableRow("data.table"); fieldRow("data.field", "data.table"); } else textRow("link.variable");
            if (ImGui::Button(t("button.add").c_str())) {
                bool f = choice["link.kind"] == 0;
                std::string v = trim(text["link.variable"]);
                if (f ? choice["data.field"] != 0 : !v.empty()) { Pos p = area->current; std::erase_if(rows, [&](const Row& r) { return r.v[0] == p.col && r.v[1] == p.row; }); rows.push_back({cellName(p), {p.col, p.row, f ? choice["data.table"] : 0, f ? choice["data.field"] : 0}, f ? "" : v}); touched.insert("rows"); }
            }
            ImGui::SameLine(); removeRow("button.deleteAll");
            list("##links", 400, 120, [&](int i) { const auto& r = rows[std::size_t(i)]; if (ImGui::Selectable((r.label + "   " + (r.v[3] ? fieldName({r.v[2], r.v[3]}) : r.s)).c_str(), row == i)) row = i; });
            break;
        case 217:
            radio("link.kind", {"link.field", "link.expression"});
            if (choice["link.kind"] == 0) { tableRow("data.table"); fieldRow("data.field", "data.table"); } else textRow("picture.expression", 260);
            break;
        case 218: case 219:
            if (dialog == 218) { if (tableRow("data.table") && !rows.empty()) { rows.clear(); touched.insert("rows"); } fieldRow("data.field", "data.table"); } else textRow("link.array");
            if (ImGui::Button(t("button.add").c_str())) {
                std::string v = trim(text["link.array"]);
                if (dialog == 218 ? choice["data.field"] != 0 : !v.empty()) { rows.push_back(dialog == 218 ? Row{"", {choice["data.table"], choice["data.field"], 0, std::int32_t(DynamicColumn::Kind::field)}, ""} : Row{v, {0, 0, 0, std::int32_t(DynamicColumn::Kind::array)}, v}); text["link.array"].clear(); touched.insert("rows"); }
            }
            ImGui::SameLine(); removeRow("button.deleteAll");
            list("##columns", 400, 140, [&](int i) { const auto& r = rows[std::size_t(i)]; if (ImGui::Selectable((columnName(i + 1) + "   " + (r.v[3] == std::int32_t(DynamicColumn::Kind::field) ? fieldName({r.v[0], r.v[1]}) : r.s)).c_str(), row == i)) row = i; });
            break;
        case pictureDialog: {
            for (const char* k : {"picture.column", "picture.row", "picture.dx", "picture.dy", "picture.width", "picture.height"}) textRow(k, 80);
            std::vector<std::string> v;
            for (int i = 1; i <= 6; ++i) v.push_back(t("mapping." + std::to_string(i)));
            comboRow("picture.mapping", v, 1);
            for (const char* k : {"picture.background", "picture.locked", "picture.fixed"}) checkRow(k);
            break;
        }
        default: break;
    }
}

void EditorImpl::drawDialog() {
    ImVec2 all = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({all.x / 2, all.y / 2}, dialogFrames > 0 ? ImGuiCond_Always : ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSizeConstraints({std::min(all.x, float(220 * scale)), 0}, {std::max(40.f, all.x - float(8 * scale)), std::max(40.f, all.y - float(8 * scale))});
    int flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    if (dialog == 112) ImGui::SetNextWindowSize({all.x * 0.94f, all.y * 0.94f}, ImGuiCond_Always); else flags |= ImGuiWindowFlags_AlwaysAutoResize;
    if (dialogNew) ImGui::SetNextWindowFocus();
    std::string title = dialog == pictureDialog ? t("picture.attributes") : commandName(language, dialog);
    while (title.ends_with(".")) title.pop_back();
    static const std::pair<int, const char*> parents[] = {{154, "menu.insert"}, {187, "menu.style"}, {202, "menu.style"}, {173, "menu.columns"}, {176, "menu.rows"}, {218, "menu.linkedColumns"}, {219, "menu.linkedColumns"}, {235, "menu.clear"}};
    for (auto [c, k] : parents) if (c == dialog) title = t(k) + " - " + title;
    bool open = true;
    std::int32_t was = dialog;
    if (ImGui::Begin((title + "###dialog" + std::to_string(dialog)).c_str(), &open, flags)) {
        if (dialog == 112) previewBody();
        else {
            dialogBody();
            ImGui::Separator();
            bool enter = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) && dialog != 109;
            if (dialog == 125 || dialog == 127) {
                if (ImGui::Button(t(dialog == 125 ? "button.find" : "button.replace").c_str()) || enter) { choice["all"] = 0; if (applyDialog()) closeDialog(); }
                ImGui::SameLine();
                if (dialog && ImGui::Button(t(dialog == 125 ? "button.selectAll" : "button.replaceAll").c_str())) { choice["all"] = 1; if (applyDialog()) closeDialog(); }
            } else if (ImGui::Button(t("button.ok").c_str(), {float(80 * scale), 0}) || enter) { if (applyDialog()) closeDialog(); }
            ImGui::SameLine();
            if (dialog && ImGui::Button(t("button.cancel").c_str(), {float(80 * scale), 0})) closeDialog();
        }
        if (dialog && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) closeDialog();
    }
    ImGui::End();
    if (!open) closeDialog();
    if (dialog == was) dialogNew = false;
    if (dialogFrames > 0) { --dialogFrames; frames = std::max(frames, 2); }
}

// ---- applying ---------------------------------------------------------------------------------------------------------------------------------

static Err replaceAll(Host& host, const AreaPtr& a, const Area::Find& f, int& count) {
    { std::lock_guard g(a->mutex); a->document.begin("undo.replace"); }
    std::vector<Pos> found;
    for (Pos p = findCell(host, a, f, {1, 1}, false); p.col; p = findCell(host, a, f, p, true)) found.push_back(p);      // first all of them: what is written may match again
    Pos last;
    for (Pos p : found) {
        Err e = replaceCell(host, a, f, p);
        if (e == Err::ok) { ++count; last = p; continue; }
        if (e != Err::readOnly && e != Err::locked) { std::lock_guard g(a->mutex); a->document.rollback(); return e; }
    }
    if (!count) { std::lock_guard g(a->mutex); a->document.rollback(); host.beep(); return Err::ok; }
    if (count > 1) last = {};
    if (fire(host, a, {event::cellValueChanged, 0, last.col, last.row, 0})) { std::lock_guard g(a->mutex); a->document.rollback(); ++a->changes; }
    return Err::ok;
}

bool EditorImpl::applyDialog() {
    Document& d = area->document;
    auto on = [&](const char* k) { return choice[k] == 1; };
    auto complain = [&](const char* key) { message = t(key); messageUntil = std::chrono::steady_clock::now() + std::chrono::seconds(5); return false; };
    switch (dialog) {
        case 109: step("undo.info", [v = text](Area& a) { Information& i = a.document.edit().info; i.title = v.at("info.title"); i.subject = v.at("info.subject"); i.author = v.at("info.author"); i.company = v.at("info.company"); i.comment = v.at("info.comment"); return Err::ok; }); return true;
        case 111: {
            PrintSetup p = d.sheet().print;
            for (std::size_t i = 0; i < 6; ++i) p.headers[i] = text[kHeaders[i]];
            static const std::pair<const char*, int> margins[] = {{"print.left", 0}, {"print.top", 1}, {"print.right", 2}, {"print.bottom", 3}};
            for (auto [k, i] : margins) { auto v = numberOf(k, 0, 2000); if (!v) return false; p.v[std::size_t(i)] = *v; }
            auto s = numberOf("print.scale", 10, 1000), c = numberOf("print.copies", 1, 999);
            if (!s || !c) return false;
            p.v[20] = *s; p.v[21] = *c;
            for (bool isRows : {false, true}) {
                std::string v = trim(text[isRows ? "print.rows" : "print.columns"]), a = v.substr(0, v.find(':')), b = v.find(':') == std::string::npos ? a : v.substr(v.find(':') + 1);
                std::int32_t x = 0, y = 0;
                if (!v.empty()) { x = isRows ? std::atoi(a.c_str()) : columnNumber(trim(a)); y = isRows ? std::atoi(b.c_str()) : columnNumber(trim(b)); if (x < 1 || y < x || y > (isRows ? d.sheet().rows : d.sheet().columns)) return complain("print.repeatHint"); }
                p.v[isRows ? 6 : 4] = x; p.v[isRows ? 7 : 5] = y;
            }
            p.v[8] = on("print.titles"); p.v[9] = on("print.centered"); p.v[10] = on("print.adjust"); p.v[11] = on("print.frame"); p.v[12] = on("print.grid");
            if (p.v[19] != choice["print.orientation"]) { p.v[19] = choice["print.orientation"]; if ((p.v[13] > p.v[14]) != (p.v[19] == 1)) std::swap(p.v[13], p.v[14]); }
            p.v[23] = choice["print.color"];
            step("undo.print", [p](Area& a) { a.document.edit().print = p; return Err::ok; });
            return true;
        }
        case 118: {
            auto c = numberOf("pref.columns", 1, kMaxColumns), r = numberOf("pref.rows", 1, kMaxRows);
            if (!c || !r) return false;
            for (auto [k, p] : {std::pair{"pref.vertScroll", area::vertScrollbar}, {"pref.horScroll", area::horScrollbar}, {"pref.horGrid", area::horGrid}, {"pref.vertGrid", area::vertGrid}, {"pref.sizeColumns", area::resizableColumns}, {"pref.sizeRows", area::resizableRows}}) if (touched.count(k)) area->properties[std::size_t(p)] = on(k);
            area->pictures = on("pref.pictures");
            ++area->changes;
            if (*c != d.sheet().columns || *r != d.sheet().rows) step("undo.size", [c = *c, r = *r](Area& a) { Err e = a.document.resize(c, r); if (e == Err::ok) a.fitDocument(); return e; });
            return true;
        }
        case 123: case 235: {
            int parts = on("part.values") * partValues | on("part.formulas") * partFormulas | on("part.formats") * partFormats | on("part.borders") * partBorders;
            bool clear = dialog == 235;
            if (parts) later([a = area, parts, clear](Host& h) { return clear ? clearCells(h, a, parts) : pasteSpecial(h, a, parts); });
            return true;
        }
        case 125: case 127: {
            if (text["find.text"].empty()) return complain("find.empty");
            Area::Find f{text["find.text"], text["find.replacement"], choice["find.in"] == 0, on("find.whole")};
            area->find = f;
            ++area->changes;
            if (!choice["all"]) { later([a = area, c = dialog == 125 ? 126 : 128](Host& h) { return runCommand(h, a, c); }); return true; }
            if (dialog == 127) later([this, f](Host& h) { int n = 0; Err e = replaceAll(h, area, f, n); std::lock_guard g(area->mutex); if (e == Err::ok) { message = t("message.replaced") + " " + std::to_string(n); messageUntil = std::chrono::steady_clock::now() + std::chrono::seconds(4); frames = std::max(frames, 2); } return e; });
            else later([a = area, f](Host& h) {
                Selection s;
                Pos first;
                int n = 0;
                for (Pos p = findCell(h, a, f, {1, 1}, false); p.col && n < 10000; p = findCell(h, a, f, p, true), ++n) { if (!first.col) first = p; s.add({p.col, p.row, p.col, p.row}); }
                if (!first.col) { h.beep(); return Err::ok; }
                if (Err e = goTo(h, a, first); e != Err::ok) return e;
                return changeSelection(h, a, s);
            });
            return true;
        }
        case 129: {
            std::string w = trim(text["goto.cell"]);
            if (w.empty()) return complain("goto.unknown");
            Range r;
            if (auto i = d.name(w); i != d.sheet().names.end()) r = i->range;
            else if (auto f = parseFormula(w, Dialect::view, d.sheet().columns, d.sheet().rows); f && f->root.op == Op::cell) r = {f->root.a.col, f->root.a.row, f->root.a.col, f->root.a.row};
            else if (f && f->root.op == Op::range) r = {std::min(f->root.a.col, f->root.b.col), std::min(f->root.a.row, f->root.b.row), std::max(f->root.a.col, f->root.b.col), std::max(f->root.a.row, f->root.b.row)};
            if (!r.left || !d.valid(r)) return complain("goto.unknown");
            later([a = area, r](Host& h) { if (Err e = goTo(h, a, {r.left, r.top}); e != Err::ok || r.single()) return e; Selection s; s.set(r); return changeSelection(h, a, s); });
            return true;
        }
        case 170: {
            std::string n = trim(text["name.name"]);
            std::vector<std::string> gone = std::move(names_);
            names_.clear();
            Pos p = area->current;
            if (n.empty() && gone.empty()) return true;
            step("undo.name", [n, gone, p](Area& a) {
                if (!gone.empty()) { std::erase_if(a.document.edit().names, [&](const NamedRange& r) { return std::any_of(gone.begin(), gone.end(), [&](const std::string& s) { return sameName(s, r.name); }); }); a.document.replaced(); }
                if (n.empty() || a.document.name(n) != a.document.sheet().names.end()) return Err::ok;
                return a.document.setName(p, n, false);
            });
            return true;
        }
        case 131: {
            Range r = area->targets()[0];
            if (r.single() || r == d.all()) { Range u = d.used(); if (!u.left) return true; r = u; }
            bool byColumns = choice["sort.lines"] == 0;
            std::vector<Document::SortKey> keys;
            for (int i = 1; i <= 4; ++i) {
                std::string n = std::to_string(i), v = trim(text["sort.key" + n]);
                if (v.empty()) continue;
                std::int32_t k = byColumns ? columnNumber(v) : std::atoi(v.c_str());
                if (k < (byColumns ? r.left : r.top) || k > (byColumns ? r.right : r.bottom)) return complain("sort.outside");
                keys.push_back({k, !choice["sort.descending" + n]});
            }
            if (keys.empty()) return complain("sort.outside");
            step("undo.sort", [r, byColumns, keys](Area& a) { return a.document.sort(r, byColumns, keys); });
            return true;
        }
        case 136: case 154: {
            bool vertical = choice["shift"] == 0, del = dialog == 136;
            auto v = area->targets();
            std::sort(v.begin(), v.end(), [&](const Range& a, const Range& b) { return vertical ? a.top > b.top : a.left > b.left; });      // from the far end
            step(del ? "undo.delete" : "undo.insert", [v, vertical, del](Area& a) { for (const Range& r : v) if (Err e = del ? a.document.deleteCells(r, vertical) : a.document.insertCells(r, vertical); e != Err::ok) return e; return Err::ok; });
            return true;
        }
        case 173: case 176: {
            bool isRows = dialog == 176;
            auto v = numberOf(isRows ? "size.height" : "size.width", 0, 10000);
            if (!v) return false;
            step("undo.size", [t = area->targets(), isRows, v = *v](Area& a) { for (const Range& r : t) a.document.setSize(isRows, isRows ? r.top : r.left, isRows ? r.bottom : r.right, v); return Err::ok; });
            return true;
        }
        case 187: { auto v = changedStyle(); if (!v.empty()) later([a = area, v](Host& h) { return applyProperties(h, a, v); }); return true; }
        case 188: keepSheet(); step("undo.format", [v = sheets, n = nextSheet](Area& a) { a.document.edit().sheets = v; a.document.edit().nextSheet = n; a.document.replaced(); return Err::ok; }); return true;
        case 202: {
            BorderFrame f;
            bool any = false;
            for (std::size_t i = 0; i < 6; ++i) { std::string k = kEdges[i]; if ((touched.count(k) || touched.count(k + ".color")) && choice[k] != kMixed) { f.e[i] = {choice[k], choice[k + ".color"] == kMixed ? 0 : choice[k + ".color"]}; any = true; } }
            if (any) later([a = area, f](Host& h) { return applyBorders(h, a, f); });
            return true;
        }
        case 213: {
            if (rows.empty() && choice["data.field"]) rows.push_back({"", {choice["data.table"], choice["data.field"]}, ""});
            if (rows.empty()) return true;
            std::vector<FieldRef> v;
            for (const Row& r : rows) v.push_back({r.v[0], r.v[1]});
            later([a = area, at = area->current, down = choice["import.direction"] == 0, asText = on("import.text"), v](Host& h) { return importFields(h, a, at, down, asText, v[0].table, v); });
            return true;
        }
        case 214: {
            if (rows.empty()) return complain("report.fields");
            Report r;
            r.at = area->current;
            r.master = choice["data.table"];
            r.breakField = {r.master, choice["report.break"]};
            for (const Row& k : rows) { r.fields.push_back({k.v[0], k.v[1]}); r.operators.push_back(k.v[2]); }
            r.insert = on("report.insert");
            r.detail = choice["report.detail"];
            r.title = text["report.title"];
            later([a = area, r](Host& h) { return makeReport(h, a, r); });
            return true;
        }
        case 215: {
            if (!touched.count("rows")) return true;
            later([a = area, v = rows](Host& h) {
                Err e = editStep(h, a, "undo.link", [&](Area& x) {
                    std::set<Pos> keep;
                    for (const Row& r : v) {
                        Pos p{r.v[0], r.v[1]};
                        keep.insert(p);
                        Link l;
                        l.kind = r.v[3] ? Link::Kind::field : Link::Kind::variable;
                        l.table = r.v[2]; l.field = r.v[3]; l.variable = r.s;
                        const Cell* c = x.document.cell(p);
                        if (c && c->extra && c->extra->link == l) continue;
                        if (Err q = x.document.setLink(p, l); q != Err::ok) return q;
                    }
                    std::vector<Pos> gone;
                    x.document.sheet().grid.each(x.document.all(), [&](Pos p, const Cell& c) { if (c.extra && c.extra->link.kind != Link::Kind::none && !keep.count(p)) gone.push_back(p); });
                    for (Pos p : gone) if (Err q = x.document.setLink(p, {}); q != Err::ok) return q;
                    return Err::ok;
                });
                if (e == Err::ok) refreshLinks(h, a);
                return e;
            });
            return true;
        }
        case 217: {
            bool f = choice["link.kind"] == 0;
            std::string x = trim(text["picture.expression"]);
            if (f ? !choice["data.field"] : x.empty()) return true;
            later([a = area, f, x, ref = FieldRef{choice["data.table"], choice["data.field"]}](Host& h) {
                Value v;
                if (f) { auto i = h.fieldInfo(ref); if (!i) return i.error; if (i.value.type != FieldInfo::Type::picture) return Err::fieldType; if (auto r = h.readField(ref)) v = r.value; }
                else { { std::lock_guard g(a->mutex); if (a->document.forbidden) return Err::untrusted; } ExternalCall e; e.kind = ExternalCall::Kind::evaluate; e.name = x; v = h.external(e); if (!v.picture()) return Err::emptyPicture; }
                return editStep(h, a, "undo.picture", [&](Area& k) {
                    FloatingPicture p;
                    p.picture = v.picture();
                    if (f) { p.table = ref.table; p.field = ref.field; } else p.expression = x;
                    p.anchor = k.current;
                    p.width = p.picture ? p.picture->width : 100;
                    p.height = p.picture ? p.picture->height : 100;
                    k.document.edit().pictures.push_back(std::move(p));
                    return Err::ok;
                });
            });
            return true;
        }
        case 218: case 219: {
            if (!touched.count("rows")) return true;
            Dynamic n;
            for (const Row& r : rows) { DynamicColumn c; c.kind = DynamicColumn::Kind(r.v[3]); (c.kind == DynamicColumn::Kind::calculated ? c.method : c.variable) = r.s; c.table = r.v[0]; c.field = r.v[1]; c.type = r.v[2]; n.columns.push_back(c); }
            if (dialog == 218 && !rows.empty()) n.master = choice["data.table"];
            if (rows.empty()) step("undo.link", [](Area& a) { a.document.setDynamic({}); return Err::ok; });
            else later([a = area, n](Host& h) { return addDynamicFields(h, a, n, false); });
            return true;
        }
        case pictureDialog: {
            auto r = numberOf("picture.row", 1, d.sheet().rows), x = numberOf("picture.dx", -32768, 32767), y = numberOf("picture.dy", -32768, 32767), w = numberOf("picture.width", 1, 32767), h = numberOf("picture.height", 1, 32767);
            std::int32_t c = columnNumber(trim(text["picture.column"]));
            if (!r || !x || !y || !w || !h) return false;
            if (c < 1 || c > d.sheet().columns) return complain("goto.unknown");
            step("undo.picture", [n = std::size_t(picture), c, r = *r, x = *x, y = *y, w = *w, h = *h, m = choice["picture.mapping"], b = on("picture.background"), l = on("picture.locked"), k = on("picture.fixed")](Area& a) {
                auto& v = a.document.edit().pictures;
                if (n >= v.size()) return Err::picture;
                FloatingPicture& f = v[n];
                f.anchor = {c, r}; f.dx = x; f.dy = y; f.width = w; f.height = h; f.mapping = m; f.background = b; f.locked = l; f.fixedSize = k;
                return Err::ok;
            });
            return true;
        }
        default: return true;
    }
}

}  // namespace pv::ui
