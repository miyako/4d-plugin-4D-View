// The editor: everything it draws. The cells go through the same renderer as files and print.
// Parts from 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT).
#include "EditorImpl.h"
#include "ImGuiSkia.h"
#include "core/Text.h"
#include "imgui.h"
#include "render/Skia.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/effects/SkDashPathEffect.h"
#include <algorithm>
#include <cmath>

namespace pv::ui {
namespace {

struct Theme { SkColor bar, line, ink, faint, paper, desk, active, accent, soft; };
Theme theme(bool dark, bool contrast) {
    Theme t = dark ? Theme{0xFF2C2C2E, 0xFF48484A, 0xFFF2F2F2, 0xFFB4B4BA, 0xFF1E1E1E, 0xFF161618, 0xFF0A4F94, 0xFF4DA3FF, 0x384DA3FF}
                   : Theme{0xFFF6F6F8, 0xFFC9C9CE, 0xFF1C1C1E, 0xFF55555A, 0xFFFFFFFF, 0xFFE4E4E8, 0xFFCCE1F8, 0xFF0A66C8, 0x2E0A66C8};
    if (contrast) { t.line = t.faint = dark ? 0xFFE0E0E0 : 0xFF202020; t.ink = dark ? 0xFFFFFFFF : 0xFF000000; t.accent = dark ? 0xFF7CC0FF : 0xFF003E99; t.soft = dark ? 0x667CC0FF : 0x55003E99; }
    return t;
}
SkRect sk(const Rect& r) { return render::skRect(r); }
SkPaint fill(SkColor c) { SkPaint p; p.setAntiAlias(true); p.setColor(c); return p; }
SkPaint stroke(SkColor c, double w) { SkPaint p = fill(c); p.setStyle(SkPaint::kStroke_Style); p.setStrokeWidth(SkScalar(w)); return p; }
void dash(SkPaint& p, float on, float off) { const SkScalar v[] = {on, off}; p.setPathEffect(SkDashPathEffect::Make(SkSpan<const SkScalar>(v, 2), 0)); }
ImU32 im(SkColor c) { return IM_COL32(SkColorGetR(c), SkColorGetG(c), SkColorGetB(c), SkColorGetA(c)); }

// Toolbar pictures in a 20 x 20 box.
void icon(SkCanvas& c, std::int32_t command, SkColor ink, SkColor accent) {
    SkPaint p = stroke(ink, 1.4), a = stroke(accent, 1.6), f = fill(ink);
    p.setStrokeCap(SkPaint::kRound_Cap);
    p.setStrokeJoin(SkPaint::kRound_Join);
    a.setStrokeCap(SkPaint::kRound_Cap);
    auto path = [&](std::initializer_list<SkPoint> v, const SkPaint& q, bool close = false) { SkPathBuilder b; bool first = true; for (SkPoint x : v) { if (first) b.moveTo(x); else b.lineTo(x); first = false; } if (close) b.close(); c.drawPath(b.detach(), q); };
    auto line = [&](float x0, float y0, float x1, float y1, const SkPaint& q) { c.drawLine(x0, y0, x1, y1, q); };
    auto letter = [&](const char16_t* s, int face, double size = 14, double y = 1.5) { render::Look l; l.size = size; l.face = face; l.color = ink & 0xFFFFFF; render::paintText(c, s, l, {0, y, 20, 18}, render::Align::center, false); };
    auto rows = [&](float x1, float x2, float y1, float y2) { line(3, 4, 17, 4, p); line(x1, 8, x2, 8, p); line(3, 12, 17, 12, p); line(y1, 16, y2, 16, p); };
    switch (command) {
        case 100: path({{5, 2.5f}, {12, 2.5f}, {15.5f, 6}, {15.5f, 17.5f}, {5, 17.5f}}, p, true); path({{12, 2.5f}, {12, 6}, {15.5f, 6}}, p); break;
        case 101: path({{2.5f, 16}, {2.5f, 5}, {7.5f, 5}, {9, 7}, {16, 7}, {16, 9}}, p); path({{2.5f, 16}, {5, 9}, {18, 9}, {15.5f, 16}}, p, true); break;
        case 102: path({{3, 3}, {14, 3}, {17, 6}, {17, 17}, {3, 17}}, p, true); c.drawRect({6, 3, 13, 7.5f}, p); c.drawRect({6, 11, 14, 17}, p); break;
        case 112: path({{4, 2.5f}, {11, 2.5f}, {14, 5.5f}, {14, 9}}, p); path({{4, 2.5f}, {4, 17.5f}, {9, 17.5f}}, p); c.drawCircle(13, 13, 3, a); line(15.2f, 15.2f, 17.8f, 17.8f, a); break;
        case 114: path({{6, 7}, {6, 2.5f}, {14, 2.5f}, {14, 7}}, p); path({{5.5f, 14}, {3, 14}, {3, 7}, {17, 7}, {17, 14}, {14.5f, 14}}, p); c.drawRect({6, 11.5f, 14, 17.5f}, p); break;
        case 125: c.drawCircle(8.5f, 8.5f, 5, p); line(12.3f, 12.3f, 17, 17, stroke(ink, 2)); break;
        case 3: c.drawCircle(5.5f, 15, 2.2f, p); c.drawCircle(14.5f, 15, 2.2f, p); line(6.8f, 13, 13.5f, 3, p); line(13.2f, 13, 6.5f, 3, p); break;
        case 4: c.drawRect({3, 3, 12, 13}, p); path({{8, 13}, {8, 17}, {17, 17}, {17, 7}, {12, 7}}, p); break;
        case 5: path({{7, 4}, {4, 4}, {4, 17}, {16, 17}, {16, 4}, {13, 4}}, p); c.drawRect({7, 2.5f, 13, 5.5f}, p); line(7, 9, 13, 9, a); line(7, 12.5f, 13, 12.5f, a); break;
        case 1: case 2: {
            c.save();
            if (command == 2) { c.translate(20, 0); c.scale(-1, 1); }
            SkPathBuilder b; b.moveTo(4, 8); b.lineTo(12, 8); b.cubicTo(18, 8, 18, 16, 12, 16); b.lineTo(8, 16);
            c.drawPath(b.detach(), p); path({{7.5f, 4}, {4, 8}, {7.5f, 12}}, p);
            c.restore();
            break;
        }
        case 148: c.drawRect({3, 4, 11, 10}, p); path({{11, 13}, {16, 13}, {16, 7}}, a); path({{13.5f, 9.5f}, {16, 7}, {18.5f, 9.5f}}, a); break;
        case 132: case 133: { bool up = command == 132; for (int i = 0; i < 4; ++i) line(3, 4 + 4.f * float(i), 5.f + 2.2f * float(up ? i : 3 - i), 4 + 4.f * float(i), p); path({{13, up ? 13.f : 13.f}, {15.5f, 16}, {18, 13}}, a); line(15.5f, 4, 15.5f, 16, a); break; }
        case 189: line(3, 5, 9, 5, p); line(3, 9, 8, 9, p); line(11, 12, 17, 12, a); line(12, 16, 17, 16, a); break;
        case 190: rows(3, 12, 3, 10); break;
        case 191: rows(6, 14, 7, 13); break;
        case 192: rows(8, 17, 10, 17); break;
        case 199: letter(u"1E", render::bold, 11, 3.5); break;
        case 200: letter(u"%", render::bold); break;
        case 201: letter(u"$", render::bold); break;
        case 196: letter(u"B", render::bold); break;
        case 197: letter(u"I", render::italic); break;
        case 198: letter(u"U", render::underline); break;
        case 221: path({{5.5f, 5.5f}, {14.5f, 14.5f}}, p); path({{14.5f, 5.5f}, {5.5f, 14.5f}}, p); break;
        case 222: path({{4.5f, 10.5f}, {8.5f, 14.5f}, {15.5f, 5.5f}}, a); break;
        case -141: letter(u"fx", render::italic, 13, 2); break;
        case 203: case 204: case 205: case 206: case 207: case 208: {
            SkPaint thin = stroke(ink, 1);
            thin.setAntiAlias(true);
            dash(thin, 1, 2);
            c.drawRect({3.5f, 3.5f, 16.5f, 16.5f}, thin);
            line(10, 3.5f, 10, 16.5f, thin);
            line(3.5f, 10, 16.5f, 10, thin);
            SkPaint s = stroke(ink, 1.8);
            bool all = command == 207;
            if (command == 203 || command == 204 || command == 206 || all) line(3.5f, 16.5f, 16.5f, 16.5f, s);
            if (command == 204 || command == 206 || all) line(3.5f, 3.5f, 16.5f, 3.5f, s);
            if (command == 204 || command == 205 || all) { line(3.5f, 3.5f, 3.5f, 16.5f, s); line(16.5f, 3.5f, 16.5f, 16.5f, s); }
            if (command == 205 || all) line(10, 3.5f, 10, 16.5f, s);
            if (command == 206 || all) line(3.5f, 10, 16.5f, 10, s);
            break;
        }
        default: c.drawCircle(10, 10, 2, f); break;
    }
}
}  // namespace

CommandState EditorImpl::state(std::int32_t c) {                                 // asks the document once for each change
    struct Quiet : Host { std::int32_t n; std::int32_t tableCount() override { return n; } } host;
    host.n = tableCount;
    std::string key = std::to_string(area->document.version()) + "/" + std::to_string(area->changes) + "/" + std::to_string(tableCount) + (area->entry ? "e" : "");
    if (key != statesKey) { states.clear(); statesKey = key; }
    auto i = states.find(c);
    if (i == states.end()) i = states.emplace(c, commandState(host, *area, c)).first;
    return i->second;
}

bool EditorImpl::render(void* pixels, int w, int h, std::size_t row) {
    if (width <= 0 || w < 1 || h < 1) return false;
    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(imgui);
    if (area->dialog) openDialog(std::exchange(area->dialog, 0));
    if (area->entry && !area->document.valid(area->entry->at)) { area->entry.reset(); marked.clear(); }
    if (!area->entry) marked.clear();
    if (picture >= int(area->document.sheet().pictures.size())) picture = -1;
    layout();
    autoScroll();
    auto canvas = SkCanvas::MakeRasterDirect(SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType), pixels, row);
    if (!canvas) { ImGui::SetCurrentContext(previous); return false; }
    SkCanvas& c = *canvas;
    Theme l = theme(dark, contrast);
    c.clear(l.desk);

    ImGuiIO& io = ImGui::GetIO();
    static auto lastFrame = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    io.DeltaTime = std::clamp(std::chrono::duration<float>(now - lastFrame).count(), 1.0f / 240, 0.5f);
    lastFrame = now;
    io.DisplaySize = ImVec2(float(w), float(h));
    ImGuiStyle style;
    if (dark) ImGui::StyleColorsDark(&style); else ImGui::StyleColorsLight(&style);
    style.WindowPadding = {12, 10};
    style.FramePadding = {6, 3};
    style.ItemSpacing = {8, 6};
    style.WindowRounding = 6;
    style.FrameRounding = style.PopupRounding = style.GrabRounding = 4;
    style.FrameBorderSize = 1;
    style.ScaleAllSizes(float(scale));
    for (auto b : {&ImGuiStyle::WindowBorderSize, &ImGuiStyle::PopupBorderSize, &ImGuiStyle::FrameBorderSize}) style.*b = float(std::max(1.0, std::floor(scale / 2)));
    auto color = [](SkColor k) { return ImVec4(SkColorGetR(k) / 255.f, SkColorGetG(k) / 255.f, SkColorGetB(k) / 255.f, SkColorGetA(k) / 255.f); };
    style.Colors[ImGuiCol_Text] = color(l.ink);
    style.Colors[ImGuiCol_TextDisabled] = color(dark ? 0xFF8E8E93 : 0xFF8A8A8F);
    style.Colors[ImGuiCol_WindowBg] = style.Colors[ImGuiCol_PopupBg] = color(dark ? 0xFF2C2C2E : 0xFFFBFBFD);
    style.Colors[ImGuiCol_MenuBarBg] = color(l.bar);
    style.Colors[ImGuiCol_FrameBg] = color(dark ? 0xFF1C1C1E : 0xFFFFFFFF);
    style.Colors[ImGuiCol_Border] = color(contrast ? l.line : dark ? 0xFF6A6A6E : 0xFFA9A9B0);
    style.Colors[ImGuiCol_TitleBgActive] = style.Colors[ImGuiCol_TitleBg] = color(dark ? 0xFF3A3A3C : 0xFFE9E9EE);
    style.Colors[ImGuiCol_Header] = style.Colors[ImGuiCol_HeaderHovered] = style.Colors[ImGuiCol_HeaderActive] = color(l.active);
    style.Colors[ImGuiCol_Button] = color(dark ? 0xFF48484A : 0xFFE6E6EB);
    style.Colors[ImGuiCol_ButtonHovered] = style.Colors[ImGuiCol_ButtonActive] = color(l.active);
    style.Colors[ImGuiCol_Tab] = color(dark ? 0xFF3A3A3C : 0xFFEDEDF2);
    style.Colors[ImGuiCol_TabHovered] = style.Colors[ImGuiCol_TabSelected] = color(l.active);
    style.Colors[ImGuiCol_CheckMark] = color(l.accent);
    style.FontScaleDpi = float(scale);
    style.FontSizeBase = 13;
    ImGui::GetStyle() = style;
    ImGui::NewFrame();

    c.save();
    c.scale(SkScalar(scale), SkScalar(scale));
    if (small()) paintSmall(c); else { paintSheet(c); paintChrome(c); }
    c.restore();
    if (!small()) {
        if (menuBar.height > 0) drawMenus();
        drawList();
        if (dialog) drawDialog();
    }
    if (!message.empty()) {
        if (now > messageUntil) message.clear();
        else {
            ImDrawList* d = ImGui::GetForegroundDrawList();
            float wrap = float(std::max(60.0, width - 40) * scale), pad = float(8 * scale);
            ImVec2 z = ImGui::CalcTextSize(message.c_str(), nullptr, false, wrap), at(float(width / 2 * scale) - z.x / 2, float((height - 18) * scale) - z.y - pad);
            d->AddRectFilled({at.x - pad, at.y - pad}, {at.x + z.x + pad, at.y + z.y + pad}, im(0xF0303034), float(6 * scale));
            d->AddText(nullptr, 0, at, im(0xFFFFFFFF), message.c_str(), nullptr, wrap);
        }
    }
    bool open = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (open != menuOpen) frames = std::max(frames, 3);
    menuOpen = open;
    ImGui::Render();
    renderImGui(ImGui::GetDrawData(), &c);
    if (io.WantTextInput) frames = std::max(frames, 1);
    ImGui::SetCurrentContext(previous);
    if (area->entry && now - caretSince > std::chrono::milliseconds(1000)) caretSince = now;
    if (frames > 0) --frames;
    shownVersion = area->document.version();
    shownChanges = area->changes;
    return true;
}

void EditorImpl::paintSmall(SkCanvas& c) {
    Theme l = theme(dark, contrast);
    Rect r{2, 2, width - 4, height - 4};
    c.drawRoundRect(sk(r), 6, 6, fill(l.bar));
    c.drawRoundRect(sk(r), 6, 6, stroke(l.line, 1));
    std::string s = commandName(language, 20);
    ImVec2 q = ImGui::CalcTextSize(s.c_str());
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    float x = std::max(float(5 * scale), float(width * scale) / 2 - q.x / 2);
    d->PushClipRect({float(4 * scale), 0}, {float((width - 4) * scale), float(height * scale)});
    d->AddText({x, float(height * scale) / 2 - q.y / 2}, im(l.ink), s.c_str());
    d->PopClipRect();
}

void EditorImpl::paintSheet(SkCanvas& c) {
    Theme l = theme(dark, contrast);
    Document& d = area->document;
    double z = k(), hair = 1 / scale;
    bool shown = focused || dialog || area->get(area::showSelection);
    const Selection& chosen = preview ? *preview : area->selection;
    render::CellPaint o;
    o.scale = scale * z;
    o.dark = dark;
    o.contrast = contrast;
    o.horizontal = area->get(area::horGrid);
    o.vertical = area->get(area::vertGrid);
    o.references = area->references;
    o.pictures = area->pictures;
    o.screen = true;
    if (area->entry && !area->entry->bar) o.skip = area->entry->at;
    if (drag == Drag::control && locate(last).at == controlAt) o.pressed = controlAt;
    double endX = d.columnLeft(d.sheet().columns + 1), endY = d.rowTop(d.sheet().rows + 1);
    if (area->pageBreaks && breaksVersion != d.version()) {
        breaks.clear();
        for (const auto& p : render::paginate(*area).pages) { breaks.push_back(p.body); if (breaks.size() > 5000) break; }
        breaksVersion = d.version();
    }

    for (std::size_t i = 0; i < columnAt.size(); ++i) for (std::size_t j = 0; j < rowAt.size(); ++j) {
        Rect box = pane(i, j);
        if (box.width <= 0 || box.height <= 0) continue;
        c.save();
        c.clipRect(sk(box));
        Rect sheet = toView(i, j, {0, 0, endX, endY});
        c.drawRect(sk({box.x, box.y, std::min(box.right(), sheet.right()) - box.x, std::min(box.bottom(), sheet.bottom()) - box.y}), fill(l.paper));
        Range v = visible(i, j);
        c.save();
        c.translate(SkScalar(columnAt[i]), SkScalar(rowAt[j]));
        c.scale(SkScalar(z), SkScalar(z));
        c.translate(SkScalar(-area->columns[i].scroll), SkScalar(-area->rows[j].scroll));
        render::paintCells(c, *area, v, o);
        c.restore();
        auto view = [&](const Range& r) { Range q{std::max(r.left, v.left), std::max(r.top, v.top), std::min(r.right, v.right), std::min(r.bottom, v.bottom)}; return toView(i, j, d.cellRect(q)); };
        if (shown && area->get(area::selectHighlight)) for (const Range& r : chosen.ranges()) if (r.meets(v) && !(r.single() && r.contains(area->current) && chosen.ranges().size() == 1)) {
            Rect q = view(r);
            c.drawRect(sk(q), fill(l.soft));
            if (r.count() > 1 || contrast) { Rect e = toView(i, j, d.cellRect({std::max(r.left, v.left - (v.left > 1)), std::max(r.top, v.top - (v.top > 1)), std::min(r.right, v.right + (v.right < d.sheet().columns)), std::min(r.bottom, v.bottom + (v.bottom < d.sheet().rows))})); c.drawRect(sk({e.x, e.y, e.width - hair, e.height - hair}), stroke(l.accent, 1)); }
        }
        if (area->pageBreaks) {
            SkPaint p = stroke(l.accent, 1);
            dash(p, 5, 3);
            for (const Range& r : breaks) if (r.meets(v)) { Rect q = toView(i, j, d.cellRect(r)); c.drawLine(SkScalar(q.right()), SkScalar(std::max(q.y, box.y)), SkScalar(q.right()), SkScalar(std::min(q.bottom(), box.bottom())), p); c.drawLine(SkScalar(std::max(q.x, box.x)), SkScalar(q.bottom()), SkScalar(std::min(q.right(), box.right())), SkScalar(q.bottom()), p); }
        }
        Range now{area->current.col, area->current.row, area->current.col, area->current.row};
        for (const Range& m : d.sheet().merged) if (m.contains(area->current)) now = m;
        bool cursor = area->columns[i].cursor && area->rows[j].cursor;
        if (shown && cursor && area->get(area::currentHighlight) && now.meets(v) && !(area->entry && !area->entry->bar)) {
            Rect q = toView(i, j, d.cellRect(now));
            c.drawRect(sk({q.x, q.y, q.width - 1, q.height - 1}), stroke(focused ? l.accent : l.faint, 2));
        }
        if (picture >= 0) {
            const FloatingPicture& f = d.sheet().pictures[std::size_t(picture)];
            Rect q = toView(i, j, drag == Drag::picture ? pictureTo : Rect{d.columnLeft(f.anchor.col) + f.dx, d.rowTop(f.anchor.row) + f.dy, f.width, f.height});
            c.drawRect(sk(q), stroke(l.accent, 1.5));
            if (!f.locked) for (int n = 0; n < 9; ++n) if (n != 4) { Rect b{q.x + q.width * (n % 3) / 2 - 3.5, q.y + q.height * double(n / 3) / 2 - 3.5, 7, 7}; c.drawRect(sk(b), fill(l.paper)); c.drawRect(sk(b), stroke(l.accent, 1.2)); }
        }
        if (plan) {                                                               // where the cells would go
            Pos a = plan->at;
            const Sheet& s = d.sheet();
            std::int32_t w = planShape.right, h = planShape.bottom;
            Range r{a.col, a.row, std::min(s.columns, a.col + w - 1), std::min(s.rows, a.row + h - 1)};
            if (plan->action == 5 || plan->action == 6) { r.left = 1; r.right = s.columns; }
            if (plan->action == 7 || plan->action == 8) { r.top = 1; r.bottom = s.rows; }
            if (plan->action == 1) r = d.all();
            Rect q = toView(i, j, d.cellRect(r));
            SkPaint p = stroke(l.accent, 3);
            if (plan->action == 2 || plan->action == 5) c.drawLine(SkScalar(std::max(q.x, box.x)), SkScalar(q.y), SkScalar(std::min(q.right(), box.right())), SkScalar(q.y), p);
            else if (plan->action == 3 || plan->action == 7) c.drawLine(SkScalar(q.x), SkScalar(std::max(q.y, box.y)), SkScalar(q.x), SkScalar(std::min(q.bottom(), box.bottom())), p);
            else c.drawRect(sk({std::max(q.x, box.x - 5), std::max(q.y, box.y - 5), std::min(q.right(), box.right() + 5) - std::max(q.x, box.x - 5), std::min(q.bottom(), box.bottom() + 5) - std::max(q.y, box.y - 5)}), stroke(l.accent, 2));
        }
        c.restore();
    }
    // Titles.
    auto marked_ = [&](bool isRows) {
        return [&, isRows](std::int32_t n) {
            if (!shown || !area->get(area::selectHighlight)) return 0;
            int on = (isRows ? area->current.row : area->current.col) == n ? 1 : 0;
            for (const Range& r : chosen.ranges()) { if (n < (isRows ? r.top : r.left) || n > (isRows ? r.bottom : r.right)) continue; if (isRows ? r.left == 1 && r.right == d.sheet().columns : r.top == 1 && r.bottom == d.sheet().rows) return 2; on = 1; }
            return on;
        };
    };
    for (bool isRows : {false, true}) {
        const Rect& head = isRows ? rowHead : columnHead;
        if (head.width <= 0) continue;
        c.drawRect(sk(head), fill(l.bar));
        for (std::size_t n = 0; n < (isRows ? rowAt : columnAt).size(); ++n) {
            Rect b = isRows ? pane(0, n) : pane(n, 0);
            Range v = isRows ? visible(0, n) : visible(n, 0);
            c.save();
            c.clipRect(sk(isRows ? Rect{head.x, b.y, head.width, b.height} : Rect{b.x, head.y, b.width, head.height}));
            c.translate(SkScalar(isRows ? head.x : columnAt[n]), SkScalar(isRows ? rowAt[n] : head.y));
            c.scale(SkScalar(z), SkScalar(z));
            double first = isRows ? d.rowTop(v.top) - area->rows[n].scroll : d.columnLeft(v.left) - area->columns[n].scroll;
            c.translate(SkScalar(isRows ? 0 : first), SkScalar(isRows ? first : 0));
            render::paintHeaders(c, *area, isRows, isRows ? v.top : v.left, isRows ? v.bottom : v.right, (isRows ? head.width : head.height) / z, o, marked_(isRows));
            c.restore();
        }
    }
    if (rowHead.width > 0 && columnHead.height > 0) {
        Rect b{0, columnHead.y, rowHead.width, columnHead.height};
        c.drawRect(sk(b), fill(l.bar));
        double s = std::min({b.width, b.height, 12.0});
        SkPathBuilder p;
        p.moveTo(SkScalar(b.right() - 3), SkScalar(b.bottom() - 3 - s + 3)); p.lineTo(SkScalar(b.right() - 3), SkScalar(b.bottom() - 3)); p.lineTo(SkScalar(b.right() - s), SkScalar(b.bottom() - 3)); p.close();
        c.drawPath(p.detach(), fill(l.line));
        c.drawRect(sk({b.x, b.bottom() - hair, b.width, hair}), fill(l.line));
        c.drawRect(sk({b.right() - hair, b.y, hair, b.height}), fill(l.line));
    }
    // Between the panes.
    for (std::size_t n = 1; n < columnAt.size(); ++n) c.drawRect(sk({columnAt[n] - 1.5, columnHead.height > 0 ? columnHead.y : cells.y, 3, cells.bottom() - (columnHead.height > 0 ? columnHead.y : cells.y)}), fill(area->columns[n - 1].lockScroll ? l.faint : l.line));
    for (std::size_t n = 1; n < rowAt.size(); ++n) c.drawRect(sk({0, rowAt[n] - 1.5, cells.right(), 3}), fill(area->rows[n - 1].lockScroll ? l.faint : l.line));
    if (drag == Drag::columnSize || drag == Drag::splitColumns) c.drawLine(SkScalar(sizing), SkScalar(columnHead.height > 0 ? columnHead.y : cells.y), SkScalar(sizing), SkScalar(cells.bottom()), stroke(l.accent, 1.5));
    if (drag == Drag::rowSize || drag == Drag::splitRows) c.drawLine(0, SkScalar(sizing), SkScalar(cells.right()), SkScalar(sizing), stroke(l.accent, 1.5));

    // The cell being edited.
    if (area->entry) {
        bool on = std::chrono::steady_clock::now() - caretSince < std::chrono::milliseconds(500);
        auto edit = [&](const Rect& b, double down, bool active) {
            std::int32_t at;
            std::u16string s = entryText(&at);
            render::Look look = entryLook();
            double w = std::max(1.0, b.width - 6);
            c.save();
            c.clipRect(sk(b));
            const Entry& e = *area->entry;
            Rect in{b.x + 3, b.y + 1 - down, w, b.height};
            if (marked.empty() && active) for (const Rect& r : render::selectionRects(s, look, w, std::min(e.anchor, e.caret), std::max(e.anchor, e.caret))) c.drawRect(sk({in.x + r.x, in.y + r.y, r.width, r.height}), fill(l.soft));
            render::paintText(c, s, look, in, render::Align::left, true);
            for (const Rect& r : marked.empty() ? std::vector<Rect>{} : render::selectionRects(s, look, w, e.caret, e.caret + std::int32_t(marked.size()))) c.drawRect(sk({in.x + r.x, in.y + r.bottom() - 1.5, r.width, 1.2}), fill(l.ink));
            if (active && on && focused) { Rect r = render::caretRect(s, look, w, at); c.drawRect(sk({in.x + r.x, in.y + r.y, std::max(1.0, 1.2), r.height}), fill(l.ink)); }
            c.restore();
        };
        if (!area->entry->bar) {
            Rect b = entryBox();
            c.save();
            c.clipRect(sk(pane(std::size_t(area->activeColumnPane), std::size_t(area->activeRowPane))));
            std::int32_t back = d.style(area->entry->at).get(area->entry->at.row & 1 ? prop::backOdd : prop::backEven);
            c.drawRect(sk(b), fill(back >= 0 && !dark ? render::opaque(std::uint32_t(back)) : l.paper));
            edit(b, 0, true);
            c.drawRect(sk({b.x, b.y, b.width - 1, b.height - 1}), stroke(l.accent, 2));
            c.restore();
        }
        if (formulaText.width > 0) {
            c.drawRect(sk(formula), fill(l.bar));
            c.drawRoundRect(sk(formulaText), 3, 3, fill(l.paper));
            bool bar = area->entry->bar;
            area->entry->bar = true;
            std::int32_t at;
            Rect r = render::caretRect(entryText(&at), entryLook(), std::max(1.0, formulaText.width - 6), at);
            r = render::caretRect(entryText(), entryLook(), std::max(1.0, formulaText.width - 6), at);
            if (r.y - barScroll < 0) barScroll = r.y;
            if (r.bottom() - barScroll > formulaText.height - 1) barScroll = r.bottom() - formulaText.height + 1;
            edit(formulaText, barScroll, bar);
            area->entry->bar = bar;
        }
    } else barScroll = 0;
}

void EditorImpl::paintChrome(SkCanvas& c) {
    Theme l = theme(dark, contrast);
    Document& d = area->document;
    double hair = 1 / scale;
    ImDrawList* text_ = ImGui::GetBackgroundDrawList();
    auto put = [&](const Rect& r, const std::string& s, SkColor color, double pad = 5) {
        text_->PushClipRect({float(r.x * scale), float(r.y * scale)}, {float(r.right() * scale), float(r.bottom() * scale)}, true);
        text_->AddText(nullptr, float(12 * scale), {float((r.x + pad) * scale), float((r.y + (r.height - 14.5) / 2) * scale)}, im(color), s.c_str());
        text_->PopClipRect();
    };
    if (bars.height > 0) { c.drawRect(sk(bars), fill(l.bar)); c.drawRect(sk({0, bars.bottom() - hair, width, hair}), fill(l.line)); }
    if (formula.height > 0) {
        if (!area->entry) {
            c.drawRect(sk(formula), fill(l.bar));
            c.drawRoundRect(sk(formulaText), 3, 3, fill(l.paper));
            render::Look look;
            look.size = 13;
            look.color = l.ink & 0xFFFFFF;
            Pos p = area->current;
            const Cell* cell = d.cell(p);
            std::u16string s = d.style(p).get(prop::hidden) ? std::u16string() : toUtf16(d.editText(p));
            if (cell && cell->extra && cell->extra->link.kind == Link::Kind::variable && area->references) s = toUtf16(cell->extra->link.variable);
            if (s.size() > 4000) s.resize(4000);
            c.save();
            c.clipRect(sk(formulaText));
            render::paintText(c, s, look, {formulaText.x + 3, formulaText.y + 1, std::max(1.0, formulaText.width - 6), formulaText.height}, render::Align::left, true);
            c.restore();
        }
        c.drawRoundRect(sk({formulaText.x, formulaText.y, formulaText.width, formulaText.height}), 3, 3, stroke(area->entry && area->entry->bar ? l.accent : l.line, area->entry && area->entry->bar ? 1.5 : 1));
        c.drawRoundRect(sk(nameBox), 3, 3, fill(l.paper));
        c.drawRoundRect(sk(nameBox), 3, 3, stroke(l.line, 1));
        std::string name = d.nameAt(area->current);
        put(nameBox, name.empty() ? cellName(area->current) : name, l.ink);
        c.drawRect(sk({0, formula.bottom() - hair, width, hair}), fill(l.line));
    }
    Hit under = drag == Drag::none && !dialog && !list && !menuOpen ? locate(last) : Hit{};
    Style st = d.style(area->current);
    for (std::size_t n = 0; n < buttons.size(); ++n) {
        const Button& b = buttons[n];
        if (b.kind == 2) { c.drawRect(sk({b.box.x + 3, b.box.y + 3, hair, b.box.height - 6}), fill(l.line)); continue; }
        CommandState s = b.command == -141 ? CommandState{true, area->enterable, false} : state(b.command);
        bool hot = under.where == Hit::button && under.index == int(n) && s.enabled;
        SkColor ink = s.enabled ? l.ink : SkColorSetA(l.ink, 80);
        if (b.kind == 0) {
            if (s.checked || hot) c.drawRoundRect(sk(b.box), 4, 4, fill(s.checked ? l.active : SkColorSetA(l.active, 130)));
            c.save();
            c.translate(SkScalar(b.box.x + (b.box.width - 20) / 2), SkScalar(b.box.y + (b.box.height - 20) / 2));
            icon(c, b.command, ink, s.enabled ? l.accent : ink);
            c.restore();
            continue;
        }
        c.drawRoundRect(sk(b.box), 3, 3, fill(l.paper));
        c.drawRoundRect(sk(b.box), 3, 3, stroke(hot ? l.accent : l.line, 1));
        Rect in{b.box.x, b.box.y, b.box.width - 13, b.box.height};
        switch (b.command) {
            case 139: put(in, std::to_string(area->get(area::zoom)) + "%", ink); break;
            case 160: { std::string f = d.formatText(st.get(prop::formatNum)); put(in, f.empty() ? t("format.general") : f, ink); break; }
            case 195: { const StyleSheet* q = d.styleSheet(st.get(prop::basedOn)); std::string k = q && q->builtIn ? "sheet." + std::to_string(q->id) : ""; put(in, q ? (k.empty() || t(k) == k ? q->name : t(k)) : "", ink); break; }
            case 193: put(in, d.fontName(st.get(prop::font)), ink); break;
            case 194: put(in, std::to_string(st.get(prop::size)), ink); break;
            case 209: { c.save(); c.clipRect(sk({in.x + 4, in.y, in.width - 4, in.height})); render::CellPaint o; o.scale = scale; o.screen = true; o.dark = dark; double y = std::round(in.y + in.height / 2); render::paintBorder(c, {area->borderKind, 0}, in.x + 5, y, in.right(), y, o); c.restore(); break; }
            case 210: c.drawRect(sk({in.x + 5, in.y + 5, in.width - 7, in.height - 10}), fill(render::opaque(std::uint32_t(area->borderColor)))); c.drawRect(sk({in.x + 5, in.y + 5, in.width - 7, in.height - 10}), stroke(l.line, 1)); break;
            default: break;
        }
        SkPathBuilder p;
        double x = b.box.right() - 11, y = b.box.y + b.box.height / 2 - 1;
        p.moveTo(SkScalar(x), SkScalar(y)); p.lineTo(SkScalar(x + 3), SkScalar(y + 3)); p.lineTo(SkScalar(x + 6), SkScalar(y));
        c.drawPath(p.detach(), stroke(ink, 1.3));
    }
    if (barV.width > 0 || barH.height > 0) {
        double top = barV.height > 0 ? barV.y : barH.y;
        if (barV.width > 0) { c.drawRect(sk({barV.x, top, 14, height - top}), fill(l.bar)); c.drawRect(sk({barV.x, top, hair, height - top}), fill(l.line)); }
        if (barH.height > 0) { c.drawRect(sk({0, barH.y, width, 14}), fill(l.bar)); c.drawRect(sk({0, barH.y, width, hair}), fill(l.line)); }
        for (bool isRows : {true, false}) {
            for (std::size_t n = 0; n < (isRows ? rowAt : columnAt).size(); ++n) if (Rect r = thumb(isRows, n); r.width > 0) c.drawRoundRect(sk(r), 4, 4, fill(SkColorSetA(l.faint, drag == Drag::scroll ? 200 : 130)));
            if (Rect r = splitHandle(isRows); r.width > 0) c.drawRoundRect(sk(r), 1.5f, 1.5f, fill(l.faint));
        }
    }
    if (menuBar.height > 0) { c.drawRect(sk(menuBar), fill(l.bar)); c.drawRect(sk({0, menuBar.bottom() - hair, width, hair}), fill(l.line)); }
    if (under.where == Hit::button && !tip.empty()) {
        const Rect& b = buttons[std::size_t(under.index)].box;
        ImDrawList* top = ImGui::GetForegroundDrawList();
        ImVec2 z = ImGui::GetFont()->CalcTextSizeA(float(12 * scale), FLT_MAX, 0, tip.c_str());
        float pad = float(6 * scale), x = std::clamp(float(b.x * scale), 0.f, std::max(0.f, float(width * scale) - z.x - 2 * pad));
        ImVec2 a(x, float((b.bottom() + 4) * scale));
        top->AddRectFilled(a, {a.x + z.x + 2 * pad, a.y + z.y + pad}, im(0xF0303034), float(4 * scale));
        top->AddText(nullptr, float(12 * scale), {a.x + pad, a.y + pad / 2}, im(0xFFFFFFFF), tip.c_str());
    }
}

}  // namespace pv::ui
