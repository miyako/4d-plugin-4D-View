// Menus and the lists of the toolbars. Every item is a command number; the commands layer says whether it is on or checked.
#include "EditorImpl.h"
#include "core/Format.h"
#include "core/Text.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace pv::ui {
namespace {
#if defined(__APPLE__)
#define CMD "\xE2\x8C\x98"
#define SHIFTED "\xE2\x87\xA7" CMD
#else
#define CMD "Ctrl+"
#define SHIFTED "Ctrl+Shift+"
#endif
ImVec4 swatch(std::int32_t c) { return {float(c >> 16 & 255) / 255.f, float(c >> 8 & 255) / 255.f, float(c & 255) / 255.f, 1}; }
int grow(ImGuiInputTextCallbackData* d) { if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto* s = static_cast<std::string*>(d->UserData); s->resize(std::size_t(d->BufTextLen)); d->Buf = s->data(); } return 0; }
}  // namespace

bool EditorImpl::item(std::int32_t c, const char* keys) {
    CommandState s = state(c);
    std::string label = commandName(language, c);
    if (c == 1 && s.enabled && !area->document.undoLabel().empty()) label += " " + t(area->document.undoLabel());
    if (c == 2 && s.enabled && !area->document.redoLabel().empty()) label += " " + t(area->document.redoLabel());
    if (!ImGui::MenuItem((label + "###" + std::to_string(c)).c_str(), keys, s.checked, s.enabled)) return false;
    send(c);
    return true;
}
bool EditorImpl::pick(const std::string& s, bool on, int id) {
    ImVec2 at = ImGui::GetCursorScreenPos(), z = ImGui::CalcTextSize(s.c_str());
    ImGui::PushID(id);
    bool c = ImGui::Selectable("##pick", on, 0, {std::max(z.x, ImGui::GetContentRegionAvail().x), z.y});
    ImGui::PopID();
    ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(ImGuiCol_Text), s.c_str());
    return c;
}
bool EditorImpl::palette(const char* id, std::int32_t& color, bool none) {
    bool changed = false;
    float z = float(15 * scale);
    ImGui::PushID(id);
    if (none) { if (ImGui::Selectable(t("color.none").c_str(), color == -3, 0, {z * 16 + float(30 * scale), 0})) { color = -3; changed = true; } }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {float(2 * scale), float(2 * scale)});
    for (int i = 0; i < 256; ++i) {
        std::int32_t c = indexToColor(i);
        ImGui::PushID(i);
        if (i % 16) ImGui::SameLine();
        if (ImGui::ColorButton("##c", swatch(c), ImGuiColorEditFlags_NoTooltip, {z, z})) { color = c; changed = true; }
        if (c == color) ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(ImGuiCol_CheckMark), 0, float(2 * scale));
        if (ImGui::IsItemHovered() || ImGui::IsItemFocused()) ImGui::SetItemTooltip("%d  #%06X", i, unsigned(c));
        ImGui::PopID();
    }
    ImGui::PopStyleVar();
    std::int32_t now = std::max(0, color);
    float rgb[3] = {swatch(now).x, swatch(now).y, swatch(now).z};
    ImGui::SetNextItemWidth(z * 13);
    if (ImGui::ColorEdit3("##rgb", rgb, ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_NoOptions | ImGuiColorEditFlags_PickerHueBar)) {
        color = 0;
        for (float f : rgb) color = color << 8 | std::clamp(int(std::lround(f * 255)), 0, 255);
        touched.insert(std::string("rgb.") + id);
    }
    if (touched.count(std::string("rgb.") + id)) { ImGui::SameLine(); if (ImGui::Button(t("button.ok").c_str())) { touched.erase(std::string("rgb.") + id); changed = true; } }
    ImGui::PopID();
    return changed;
}

void EditorImpl::drawMenus() {
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({float(width * scale), float(menuBar.height * scale)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {float(4 * scale), 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
    // The bar is as high as a frame: the padding makes it fill the space the layout gives it.
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, std::floor(std::max(0.f, (float(menuBar.height * scale) - ImGui::GetFontSize()) / 2))});
    ImGui::PushStyleColor(ImGuiCol_MenuBarBg, IM_COL32(0, 0, 0, 0));
    bool open = ImGui::Begin("##menubar", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
    bool bar = open && ImGui::BeginMenuBar();
    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor();
    if (bar) {
        auto menu = [&](const char* key) { return ImGui::BeginMenu((t(key) + "###" + key).c_str(), !dialog && !list); };
        auto sub = [&](const char* key) { return ImGui::BeginMenu((t(key) + "###" + key).c_str()); };
        auto sep = [] { ImGui::Separator(); };
        if (openMenu) { openMenu = 0; ImGui::SetWindowFocus(); ImGui::OpenPopup("###menu.file"); }
        if (menu("menu.file")) {
            item(100, CMD "N"); item(101, CMD "O"); sep();
            item(102, CMD "S"); item(103, SHIFTED "S"); if (area->kind == Area::Kind::form) item(104); sep();
            if (sub("menu.exportArea")) { item(106); item(107); item(108); ImGui::EndMenu(); }
            item(105); sep();
            item(118); sep();
            if (sub("menu.printArea")) { item(115); item(116); item(117); ImGui::EndMenu(); }
            item(111); item(110); item(112); item(114, CMD "P"); item(113);
            if (area->kind != Area::Kind::offscreen) { sep(); if (area->kind == Area::Kind::window) { if (ImGui::MenuItem(t("menu.returnToForm").c_str())) send(20); } else item(20); }
            ImGui::EndMenu();
        }
        if (menu("menu.edit")) {
            item(1, CMD "Z"); item(2, SHIFTED "Z"); item(122); sep();
            item(3, CMD "X"); item(4, CMD "C"); item(5, CMD "V"); item(123, SHIFTED "V"); item(7, CMD "A"); sep();
            if (sub("menu.fill")) { item(134, CMD "D"); item(135, CMD "R"); ImGui::EndMenu(); }
            item(124);
            if (sub("menu.clear")) { item(234); item(231); item(230); item(232); item(233); sep(); item(235); ImGui::EndMenu(); }
            item(136); sep();
            item(125, CMD "F"); item(126, CMD "G"); item(127); item(128); sep();
            item(170); item(129, SHIFTED "G"); item(130); sep();
            item(131);
            ImGui::EndMenu();
        }
        if (menu("menu.view")) {
            item(140, SHIFTED "M"); item(141); item(142); item(143); item(144); item(145); item(146); sep();
            if (sub("menu.toolbars")) { item(150); item(151); item(152); item(153); ImGui::EndMenu(); }
            item(139); sep();
            item(147); item(148); item(149);
            ImGui::EndMenu();
        }
        if (menu("menu.insert")) {
            item(154); item(155); item(156); sep();
            if (sub("menu.pageBreak")) { item(211); item(212); ImGui::EndMenu(); }
            ImGui::EndMenu();
        }
        if (menu("menu.style")) {
            item(187); item(202); item(188); sep();
            if (sub("menu.columns")) { item(173); item(174); item(175); sep(); item(179); item(180); ImGui::EndMenu(); }
            if (sub("menu.rows")) { item(176); item(177); item(178); sep(); item(181); item(182); ImGui::EndMenu(); }
            ImGui::EndMenu();
        }
        if (menu("menu.tools")) {
            item(109); sep();
            if (sub("menu.security")) { item(183); item(184); sep(); item(185); item(186); ImGui::EndMenu(); }
            sep();
            item(119); item(120); item(121);
            ImGui::EndMenu();
        }
        if (menu("menu.database")) {
            item(213); item(214); item(217); sep();
            item(215);
            if (sub("menu.linkedColumns")) { item(218); item(219); ImGui::EndMenu(); }
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
    ImGui::End();
}

void EditorImpl::openList(std::int32_t c, Point at) {
    list = c;
    listNew = true;
    listAt = at;
    number.clear();
    if (c == 139) number = std::to_string(area->get(area::zoom));
    if (c == 194) number = std::to_string(area->document.style(area->current).get(prop::size));
    frames = std::max(frames, 3);
}
// The functions of the formula bar, by group. A choice writes it with its arguments.
void EditorImpl::functionMenu() {
    auto put = [&](std::string s, bool call) {
        later([this, s, call](Host& host) {
            if (!area->entry && !beginEntry(host, area, nullptr, true)) return Err::locked;
            std::lock_guard g(area->mutex);
            Entry& e = *area->entry;
            std::u16string w = toUtf16(s);
            if (e.text.empty()) { e.text = u"="; e.anchor = e.caret = 1; }
            insert(w);
            if (call) if (std::size_t p = w.find(u'('); p != std::u16string::npos && p + 2 < w.size()) { e.anchor = e.caret - std::int32_t(w.size() - p - 1); e.caret -= 1; }      // the arguments, to type over
            return Err::ok;
        });
        ImGui::CloseCurrentPopup();
    };
    static const char* groups[] = {"database", "math", "strings", "logical", "date", "trigonometry", "financial"};
    for (const char* g : groups) {
        if (!ImGui::BeginMenu((t(std::string("group.") + g) + "###" + g).c_str())) continue;
        if (!std::strcmp(g, "database")) {
            if (!catalog.loaded && work.empty()) loadCatalog();
            for (const auto& k : catalog.tables) if (ImGui::BeginMenu((k.name + "##" + std::to_string(k.number)).c_str())) { for (const auto& f : k.fields) if (ImGui::MenuItem((f.second.field + "##" + std::to_string(f.first)).c_str())) put("[" + k.name + "]" + f.second.field, false); ImGui::EndMenu(); }
            if (!catalog.tables.empty()) ImGui::Separator();
        }
        for (const Function& f : functions()) if (f.view && f.group && !std::strcmp(f.group, g)) { std::string s = std::string(f.view) + "(" + f.arguments + ")"; if (ImGui::MenuItem(s.c_str())) put(s, true); }
        ImGui::EndMenu();
    }
    ImGui::Separator();
    const auto& names_ = area->document.sheet().names;
    if (ImGui::BeginMenu((t("group.names") + "###names").c_str(), !names_.empty())) { for (const auto& n : names_) if (ImGui::MenuItem((n.name + "   " + cellName({n.range.left, n.range.top})).c_str())) put(n.name, false); ImGui::EndMenu(); }
    if (ImGui::BeginMenu((t("group.references") + "###references").c_str())) {
        Pos at = area->entry ? area->entry->at : area->current;
        std::string c = columnName(at.col), r = std::to_string(at.row);
        for (const std::string& s : {c + r, "$" + c + "$" + r, "$" + c + r, c + "$" + r}) if (ImGui::MenuItem(s.c_str())) put(s, false);
        ImGui::EndMenu();
    }
}

void EditorImpl::drawList() {
    if (!list) return;
    ImVec2 at{float(listAt.x * scale), float(listAt.y * scale)};
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({1, 1});
    ImGui::Begin("##lists", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
    bool fresh = std::exchange(listNew, false);
    if (fresh) ImGui::OpenPopup("##list");
    ImGui::SetNextWindowPos(at, ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints({0, 0}, {float(std::max(80.0, width - 8) * scale), float(std::max(80.0, std::min(height - 8, 420.0)) * scale)});
    if (!ImGui::BeginPopup("##list")) { list = 0; frames = std::max(frames, 2); ImGui::End(); return; }
    Document& d = area->document;
    Style st = d.style(area->current);
    auto apply = [&](std::int32_t p, std::int32_t v) { later([a = area, p, v](Host& h) { return applyProperties(h, a, {{p, v}}); }); ImGui::CloseCurrentPopup(); };
    auto choose = [&](const std::string& s, bool on, int id) { bool c = pick(s, on, id); if (on && fresh) { ImGui::SetItemDefaultFocus(); ImGui::SetScrollHereY(); } return c; };
    auto field = [&](double w) { ImGui::SetNextItemWidth(float(w * scale)); if (fresh) ImGui::SetKeyboardFocusHere(); return ImGui::InputText("##number", number.data(), number.capacity() + 1, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_AutoSelectAll, grow, &number); };
    int n = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
    switch (list) {
        case 139:
            if (field(70)) { zoomTo(std::atof(number.c_str()), {cells.x, cells.y}); ImGui::CloseCurrentPopup(); }
            for (int z : {25, 50, 75, 100, 125, 150, 200, 300, 400, 600, 1000}) if (choose(std::to_string(z) + "%", z == area->get(area::zoom), z)) { zoomTo(z, {cells.x, cells.y}); ImGui::CloseCurrentPopup(); }
            break;
        case 160:
            if (choose(t("format.general"), !st.get(prop::formatNum), 0)) apply(prop::formatNum, 0);
            for (const auto& [id, f] : d.sheet().formats) if (choose(f, st.get(prop::formatNum) == id, ++n)) apply(prop::formatNum, id);
            break;
        case 193: {
            const auto& all = render::families();
            std::string now = d.fontName(st.get(prop::font));
            ImGuiListClipper clip;
            clip.Begin(int(all.size()));
            if (fresh) if (auto i = std::find_if(all.begin(), all.end(), [&](const auto& s) { return sameName(s, now); }); i != all.end()) clip.IncludeItemByIndex(int(i - all.begin()));
            while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) if (const std::string& s = all[std::size_t(i)]; choose(s, sameName(s, now), i)) { later([a = area, s](Host& h) { std::int32_t id; { std::lock_guard g(a->mutex); id = a->document.fontId(s); } return applyProperties(h, a, {{prop::font, id}}); }); ImGui::CloseCurrentPopup(); }
            float w = 0;
            for (const auto& s : all) w = std::max(w, ImGui::CalcTextSize(s.c_str()).x);
            ImGui::Dummy({w + float(20 * scale), 0});
            break;
        }
        case 194:
            if (field(56)) { int v = std::atoi(number.c_str()); if (v >= 1 && v <= 400) apply(prop::size, v); }
            for (int z : {8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 36, 48, 72}) if (choose(std::to_string(z), z == st.get(prop::size), z)) apply(prop::size, z);
            break;
        case 195:
            for (const StyleSheet& s : d.sheet().sheets) { if (s.id == -2 || s.id == -3) continue; std::string k = "sheet." + std::to_string(s.id); if (choose(s.builtIn && t(k) != k ? t(k) : s.name, st.get(prop::basedOn) == s.id, s.id)) apply(prop::basedOn, s.id); }
            break;
        case 209:
            for (int i = 1; i <= 14; ++i) {
                ImVec2 p = ImGui::GetCursorScreenPos();
                float w = float(110 * scale), h = float(18 * scale), s = float(scale);
                if (ImGui::Selectable(("##b" + std::to_string(i)).c_str(), area->borderKind == i, 0, {w, h})) { area->borderKind = i; ++area->changes; ImGui::CloseCurrentPopup(); }
                static const float two[][3] = {{1, 1, 1}, {2, 1, 1}, {1, 1, 2}, {2, 1, 2}, {2, 2, 2}, {2, 3, 2}};
                ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
                ImDrawList* q = ImGui::GetWindowDrawList();
                float m = p.y + h / 2, x0 = p.x + 6 * s, x1 = p.x + w - 34 * s;
                if (i <= 6) q->AddRectFilled({x0, m - float(i) * s / 2}, {x1, m + float(i) * s / 2}, ink);
                else if (i <= 12) { const float* k3 = two[i - 7]; float all = (k3[0] + k3[1] + k3[2]) * s; q->AddRectFilled({x0, m - all / 2}, {x1, m - all / 2 + k3[0] * s}, ink); q->AddRectFilled({x0, m + all / 2 - k3[2] * s}, {x1, m + all / 2}, ink); }
                else q->AddRectFilled({x0, m}, {x1, m + std::max(1.f, s / 2)}, ImGui::GetColorU32(ImGuiCol_Text, i == 13 ? 0.4f : 0.75f));
                static const char* label[] = {"1", "2", "3", "4", "5", "6", "111", "211", "112", "212", "222", "232", "1/4", "1/2"};
                q->AddText({x1 + 6 * s, p.y + 1 * s}, ink, label[i - 1]);
            }
            break;
        case 210: if (palette("border", area->borderColor, false)) { ++area->changes; ImGui::CloseCurrentPopup(); } break;
        case functionList: functionMenu(); break;
        case cellMenu: item(3, CMD "X"); item(4, CMD "C"); item(5, CMD "V"); item(123); ImGui::Separator(); item(154); item(136); item(231); ImGui::Separator(); item(187); item(202); item(170); break;
        case headerMenu: {
            bool isRows = pressed.where == Hit::rowHeader;
            item(3, CMD "X"); item(4, CMD "C"); item(5, CMD "V"); ImGui::Separator();
            if (isRows) { item(156); item(176); item(177); item(178); item(181); item(182); } else { item(155); item(173); item(174); item(175); item(179); item(180); ImGui::Separator(); item(132); item(133); }
            ImGui::Separator();
            item(187);
            break;
        }
        case barMenu: {
            int which = -1;                                                       // the bar under the pointer comes first
            for (const Button& b : buttons) if (b.box.y - 2 <= pressed.dy + listAt.y && listAt.y < b.box.bottom() + 2 && b.command > 0 && b.box.x <= listAt.x) which = (b.command >= 189 && b.command <= 192) || b.command == 160 || (b.command >= 199 && b.command <= 201) ? 151 : (b.command >= 193 && b.command <= 198) ? 152 : (b.command >= 203 && b.command <= 210) ? 153 : b.command == 221 || b.command == 222 ? 141 : 150;
            if (which > 0) { if (ImGui::MenuItem((t("bar.hide") + " " + commandName(language, which)).c_str())) send(which); ImGui::Separator(); }
            item(140); item(150); item(151); item(152); item(153); item(141);
            break;
        }
        case controlList: {
            const Cell* c = d.cell(controlAt);
            bool combo = c && c->extra && c->extra->control.type == 5;
            auto press_ = [&](int i, const std::string& s) { later([a = area, p = controlAt, i, s, combo](Host& h) { return pressControl(h, a, p, combo ? -1 : i, combo ? &s : nullptr); }); ImGui::CloseCurrentPopup(); };
            if (combo) { ImGui::SetNextItemWidth(float(160 * scale)); if (fresh) ImGui::SetKeyboardFocusHere(); if (ImGui::InputText("##combo", controlText.data(), controlText.capacity() + 1, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_AutoSelectAll, grow, &controlText)) press_(-1, controlText); }
            for (int i = 0; i < int(controlItems.size()); ++i) if (choose(controlItems[std::size_t(i)], controlItems[std::size_t(i)] == controlText, i)) press_(i + 1, controlItems[std::size_t(i)]);
            if (controlItems.empty() && !combo) ImGui::TextDisabled("-");
            break;
        }
        default: break;
    }
    ImGui::EndPopup();
    ImGui::End();
}

}  // namespace pv::ui
