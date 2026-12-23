// Cells as they look on the screen, on paper and in pictures.
#include "Skia.h"
#include "core/Format.h"
#include "core/Text.h"
#include "include/core/SkPathBuilder.h"
#include "include/effects/SkDashPathEffect.h"
#include <algorithm>
#include <cmath>

namespace pv::render {

Look lookOf(const Document& d, const Style& s) {
    Look k;
    k.font = d.fontName(s.get(prop::font));
    k.size = std::max(1, s.get(prop::size));
    k.face = s.get(prop::face);
    return k;
}
Align alignOf(const Style& s, const Value& v) {
    switch (s.get(prop::horizontal)) {
        case 1: return Align::left;
        case 2: return Align::center;
        case 3: return Align::right;
        default: break;
    }
    if (s.get(prop::forcedText)) return Align::left;
    using K = Value::Kind;
    return v.kind == K::number || v.kind == K::date || v.kind == K::time || v.kind == K::dateTime ? Align::right : v.kind == K::error || v.kind == K::boolean ? Align::center : Align::left;
}
static std::uint32_t shade(std::uint32_t c, const CellPaint& o) { return o.dark ? adaptColor(c) : c; }
static std::uint32_t paper(const CellPaint& o) { return o.dark ? kDarkPage : 0xFFFFFF; }

void paintBorder(SkCanvas& c, const Edge& e, double x0, double y0, double x1, double y1, const CellPaint& o) {
    if (e.style <= 0) return;
    SkPaint p;
    p.setAntiAlias(!o.screen || (x0 != x1 && y0 != y1));
    p.setColor(opaque(shade(std::uint32_t(e.color), o)));
    double least = o.screen ? 1 / o.scale : 0;
    bool vertical = x0 == x1;
    auto line = [&](double at, double w) {                                    // at: from the line's middle
        w = std::max(w, least);
        c.drawRect(vertical ? skRect({x0 + at - w / 2, y0 - w / 2, w, y1 - y0 + w}) : skRect({x0 - w / 2, y0 + at - w / 2, x1 - x0 + w, w}), p);
    };
    // 111: line, space, line of 1 each. 13 and 14: a quarter and half a pixel.
    static const double kDouble[][3] = {{1, 1, 1}, {2, 1, 1}, {1, 1, 2}, {2, 1, 2}, {2, 2, 2}, {2, 3, 2}};
    if (e.style <= 6) line(0, e.style);
    else if (e.style <= 12) { const double* k = kDouble[e.style - 7]; double all = k[0] + k[1] + k[2]; line(-all / 2 + k[0] / 2, k[0]); line(all / 2 - k[2] / 2, k[2]); }
    else line(0, e.style == 13 ? 0.25 : 0.5);
}

namespace {
struct Item { Rect cell; std::u16string text; Look look; Align align = Align::left; Style style; Value value; const Control* control = nullptr; Rect clip; bool wrap = false; };

void paintControl(SkCanvas& c, const Item& i, const CellPaint& o, bool pressed) {
    const Control& k = *i.control;
    SkPaint fill, line;
    fill.setAntiAlias(true);
    line.setAntiAlias(true);
    line.setStyle(SkPaint::kStroke_Style);
    line.setStrokeWidth(1);
    std::uint32_t ink = o.dark ? 0xE6E6E6 : 0x24292F, edge = o.dark ? 0x6E7681 : 0x8C959F, face = o.dark ? (pressed ? 0x444C56 : 0x30363D) : (pressed ? 0xD0D7DE : 0xF6F8FA), accent = o.dark ? 0x4C8DFF : 0x0969DA;
    line.setColor(opaque(edge));
    Rect b{i.cell.x + 2.5, i.cell.y + 1.5, std::max(1.0, i.cell.width - 5), std::max(1.0, i.cell.height - 3)};
    Look look = i.look;
    look.color = ink;
    double h = measure(u"x", look).height, ty = b.y + (b.height - h) / 2;
    std::u16string title = toUtf16(k.title);
    bool on = i.value.number != 0;
    if (k.type == 1) {
        fill.setColor(opaque(face));
        c.drawRoundRect(skRect(b), 4, 4, fill);
        c.drawRoundRect(skRect(b), 4, 4, line);
        paintText(c, title, look, {b.x + 3, ty, b.width - 6, h}, Align::center, false);
    } else if (k.type == 2 || k.type == 3) {
        double s = std::min(12.0, b.height), x = b.x + 1, y = std::round(b.y + (b.height - s) / 2) + 0.5;
        fill.setColor(opaque(on ? accent : face));
        if (k.type == 2) {
            c.drawCircle(SkScalar(x + s / 2), SkScalar(y + s / 2), SkScalar(s / 2), fill);
            c.drawCircle(SkScalar(x + s / 2), SkScalar(y + s / 2), SkScalar(s / 2), line);
            if (on) { fill.setColor(SK_ColorWHITE); c.drawCircle(SkScalar(x + s / 2), SkScalar(y + s / 2), SkScalar(s / 5), fill); }
        } else {
            c.drawRoundRect(skRect({x, y, s, s}), 2.5, 2.5, fill);
            c.drawRoundRect(skRect({x, y, s, s}), 2.5, 2.5, line);
            if (on) { SkPathBuilder p; p.moveTo(SkScalar(x + s * 0.25), SkScalar(y + s * 0.52)); p.lineTo(SkScalar(x + s * 0.44), SkScalar(y + s * 0.71)); p.lineTo(SkScalar(x + s * 0.77), SkScalar(y + s * 0.31)); line.setColor(SK_ColorWHITE); line.setStrokeWidth(1.6f); c.drawPath(p.detach(), line); }
        }
        paintText(c, title, look, {x + s + 5, ty, b.width - s - 6, h}, Align::left, false);
    } else {
        fill.setColor(opaque(k.type == 5 ? paper(o) : face));
        c.drawRoundRect(skRect(b), 4, 4, fill);
        c.drawRoundRect(skRect(b), 4, 4, line);
        c.save();
        c.clipRect(skRect({b.x, b.y, std::max(0.0, b.width - 16), b.height}), true);
        paintText(c, i.text.empty() ? title : i.text, look, {b.x + 5, ty, b.width - 22, h}, Align::left, false);
        c.restore();
        double x = b.right() - 11, y = b.y + b.height / 2 - 1.5;
        SkPathBuilder p;
        p.moveTo(SkScalar(x), SkScalar(y)); p.lineTo(SkScalar(x + 3), SkScalar(y + 3)); p.lineTo(SkScalar(x + 6), SkScalar(y));
        line.setColor(opaque(ink));
        line.setStrokeWidth(1.4f);
        c.drawPath(p.detach(), line);
    }
}
void paintItem(SkCanvas& c, const Item& i, const CellPaint& o, bool pressed) {
    if (i.control) { c.save(); c.clipRect(skRect(i.cell), true); paintControl(c, i, o, pressed); c.restore(); return; }
    if (auto p = i.value.picture()) { paintPicture(c, p, {i.cell.x, i.cell.y, i.cell.width - 1, i.cell.height - 1}, i.style.get(prop::formatPicture)); return; }
    if (i.text.empty()) return;
    int turn = i.style.get(prop::rotation);
    double w = i.cell.width - 6, h = i.cell.height - 1;
    c.save();
    c.clipRect(skRect(i.clip), !o.screen);
    c.translate(SkScalar(i.cell.x), SkScalar(i.cell.y));
    if (turn == 1) { c.translate(0, SkScalar(i.cell.height)); c.rotate(-90); w = i.cell.height - 4; h = i.cell.width - 1; }
    else if (turn == 2) { c.translate(SkScalar(i.cell.width), SkScalar(i.cell.height)); c.rotate(180); }
    else if (turn == 3) { c.translate(SkScalar(i.cell.width), 0); c.rotate(90); w = i.cell.height - 4; h = i.cell.width - 1; }
    double pad = turn & 1 ? 2 : 3;
    Size s = measure(i.text, i.look, i.wrap ? std::max(1.0, w) : 0);
    int vertical = i.style.get(prop::vertical);
    double y = vertical == 1 ? 0 : vertical == 3 ? h - s.height : (h - s.height) / 2;
    if (y < 0 && vertical != 3) y = std::min(0.0, i.wrap ? 0.0 : y);
    paintText(c, i.text, i.look, {pad, y, w, s.height}, i.align, i.wrap);
    c.restore();
}
}  // namespace

void paintCells(SkCanvas& c, Area& a, const Range& r, const CellPaint& o) {
    Document& d = a.document;
    const Sheet& s = d.sheet();
    if (!d.valid(r)) return;
    Rect all = d.cellRect(r);
    c.save();
    c.clipRect(skRect(all));
    SkPaint fill;
    fill.setAntiAlias(false);
    auto floating = [&](bool behind) {
        if (!o.pictures) return;
        for (const FloatingPicture& p : s.pictures) {
            if (p.background != behind || !p.picture) continue;
            Rect b{d.columnLeft(p.anchor.col) + p.dx, d.rowTop(p.anchor.row) + p.dy, p.width, p.height};
            if (b.right() >= all.x && b.x <= all.right() && b.bottom() >= all.y && b.y <= all.bottom()) paintPicture(c, p.picture, b, p.mapping);
        }
    };
    floating(true);

    std::int32_t w = r.right - r.left + 1;
    auto mergedAt = [&](Pos p) -> const Range* { for (const Range& m : s.merged) if (m.contains(p)) return &m; return nullptr; };
    std::vector<Item> items;
    std::vector<bool> hideRight(std::size_t(w) + 1);
    SkPaint grid;
    grid.setAntiAlias(false);
    grid.setColor(opaque(o.contrast ? (o.dark ? 0xA0A0A0 : 0x606060) : o.dark ? 0x3A3F46 : 0xD0D7DE));
    double hair = o.screen ? 1 / o.scale : 0.5;
    auto item = [&](Pos p, const Rect& cell, const Style& st) {
        Item i;
        i.cell = i.clip = cell;
        i.style = st;
        const Cell* k = d.cell(p);
        if (k && k->extra && k->extra->control.type) i.control = &k->extra->control;
        d.ready(p);
        i.value = d.value(p);
        if (o.references && k && k->formula) { i.text = toUtf16("=" + d.formulaText(p)); i.value = Value::ofText(""); }
        else if (o.references && k && k->extra && k->extra->link.kind == Link::Kind::variable) i.text = toUtf16(k->extra->link.variable);
        else if (o.references && k && k->extra && k->extra->link.kind == Link::Kind::field) i.text = toUtf16("[" + std::to_string(k->extra->link.table) + "]" + std::to_string(k->extra->link.field));
        else if (st.get(prop::forcedText)) { Style plain = st; for (std::int32_t f : {prop::formatNum, prop::formatBool, prop::formatDateTime}) plain.v[std::size_t(f)] = 0; i.text = toUtf16(d.displayValue(i.value, plain)); }
        else i.text = toUtf16(d.displayValue(i.value, st));
        i.look = lookOf(d, st);
        bool odd = p.row & 1;
        std::int32_t color = st.get(odd ? prop::textOdd : prop::textEven);
        if (i.value.kind == Value::Kind::number) color = i.value.number < 0 ? st.get(odd ? prop::minusOdd : prop::minusEven) : i.value.number == 0 ? st.get(odd ? prop::zeroOdd : prop::zeroEven) : color;
        i.look.color = o.dark ? adaptText(std::uint32_t(std::max(0, color)), st.get(odd ? prop::backOdd : prop::backEven)) : std::uint32_t(std::max(0, color));
        i.align = alignOf(st, i.value);
        i.wrap = st.get(prop::wrap) != 0;
        return i;
    };
    for (std::int32_t y = r.top; y <= r.bottom; ++y) {
        std::int32_t height = d.rowHeight(y);
        if (!height) continue;
        double top = d.rowTop(y);
        items.clear();
        std::fill(hideRight.begin(), hideRight.end(), false);
        // Long texts that start outside the range.
        std::int32_t from = r.left, to = r.right;
        if (!d.contentAt({r.left, y})) for (std::int32_t x = r.left - 1; x >= std::max(1, r.left - 60); --x) if (d.contentAt({x, y})) { from = x; break; }
        if (!d.contentAt({r.right, y})) for (std::int32_t x = r.right + 1; x <= std::min(s.columns, r.right + 60); ++x) if (d.contentAt({x, y})) { to = x; break; }
        for (std::int32_t x = from; x <= to; ++x) {
            bool inside = x >= r.left && x <= r.right;
            if (!inside && x != from && x != to) continue;
            std::int32_t width = d.columnWidth(x);
            if (!width) continue;
            Pos p{x, y};
            Rect cell{d.columnLeft(x), top, double(width), double(height)};
            Style st = d.style(p);
            const Range* merged = s.merged.empty() ? nullptr : mergedAt(p);
            if (merged) { p = {merged->left, merged->top}; st = d.style(p); }
            if (inside) if (std::int32_t back = st.get(y & 1 ? prop::backOdd : prop::backEven); back >= 0) { fill.setColor(opaque(shade(std::uint32_t(back), o))); c.drawRect(skRect(cell), fill); }
            if (merged) {
                if (x < merged->right && inside) hideRight[std::size_t(x - r.left)] = true;
                if (x != std::max(merged->left, r.left) || y != std::max(merged->top, r.top)) continue;
                if (!d.contentAt(p) || p == o.skip || st.get(prop::hidden)) continue;
                items.push_back(item(p, d.cellRect(*merged), st));
                items.back().wrap = items.back().wrap || merged->bottom > merged->top;
                continue;
            }
            if (!o.values || !d.contentAt(p) || p == o.skip || st.get(prop::hidden)) continue;
            Item i = item(p, cell, st);
            if (!i.control && !i.text.empty() && !i.wrap && !(st.get(prop::rotation) & 1)) {
                double wide = measure(i.text, i.look).width, room = width - 6;
                if (wide > room) {
                    using K = Value::Kind;
                    if (i.value.kind == K::text) {
                        double left = 0, right = 0, extra = wide - room;
                        if (i.align == Align::left) right = extra; else if (i.align == Align::right) left = extra; else left = right = extra / 2;
                        double x0 = cell.x, x1 = cell.right();
                        for (std::int32_t k = x + 1; right > 0 && k <= s.columns && !d.contentAt({k, y}) && !(p == o.skip) && !(Pos{k, y} == o.skip) && (s.merged.empty() || !mergedAt({k, y})); ++k) { x1 += d.columnWidth(k); right -= d.columnWidth(k); if (k - 1 >= r.left && k - 1 <= r.right) hideRight[std::size_t(k - 1 - r.left)] = true; }
                        for (std::int32_t k = x - 1; left > 0 && k >= 1 && !d.contentAt({k, y}) && !(Pos{k, y} == o.skip) && (s.merged.empty() || !mergedAt({k, y})); --k) { x0 -= d.columnWidth(k); left -= d.columnWidth(k); if (k >= r.left && k <= r.right) hideRight[std::size_t(k - r.left)] = true; }
                        i.clip = {x0, top, x1 - x0, double(height)};
                    } else if (i.value.kind == K::number || i.value.kind == K::date || i.value.kind == K::time || i.value.kind == K::dateTime) {       // never a number with digits cut off
                        // A number without a format loses decimals until it fits, a formatted one is not touched
                        if (i.value.kind == K::number && std::fabs(i.value.number) < 1e13 && d.formatText(st.get(prop::formatNum)).empty()) {
                            bool fits = false;
                            for (int places = 12; places >= 0 && !fits; --places) {
                                double unit = std::pow(10.0, places), v = std::round(i.value.number * unit) / unit;
                                if (v == 0 && i.value.number != 0) break;
                                std::u16string t = toUtf16(generalNumber(v));
                                if ((fits = measure(t, i.look).width <= room)) i.text = std::move(t);
                            }
                            if (fits) { items.push_back(std::move(i)); continue; }
                        }
                        double one = std::max(1.0, measure(u"#", i.look).width);
                        i.text = std::u16string(std::size_t(std::clamp(room / one, 1.0, 200.0)), u'#');
                    }
                }
            }
            items.push_back(std::move(i));
        }
        if (o.horizontal) {
            for (std::int32_t x = r.left; x <= r.right; ++x) { const Range* m = s.merged.empty() ? nullptr : mergedAt({x, y}); if (m && y < m->bottom) continue; c.drawRect(skRect({d.columnLeft(x), top + height - hair, double(d.columnWidth(x)), hair}), grid); if (s.merged.empty()) { c.drawRect(skRect({all.x, top + height - hair, all.width, hair}), grid); break; } }
        }
        if (o.vertical) for (std::int32_t x = r.left; x <= r.right; ++x) if (!hideRight[std::size_t(x - r.left)] && d.columnWidth(x)) c.drawRect(skRect({d.columnLeft(x + 1) - hair, top, hair, double(height)}), grid);
        for (const Item& i : items) paintItem(c, i, o, i.control && Pos{d.columnAt(i.cell.x + 0.5), y} == o.pressed);
    }
    // Borders last: they lie over the edge of two cells.
    for (std::int32_t y = std::max(0, r.top - 1); y <= r.bottom; ++y) for (std::int32_t x = std::max(0, r.left - 1); x <= r.right; ++x) {
        Borders b = d.bordersAt({x, y});
        if (b.right.style <= 0 && b.bottom.style <= 0) continue;
        double x1 = d.columnLeft(x + 1), y1 = d.rowTop(y + 1);
        // At the edge of the sheet and of a picture the whole line stays inside.
        auto in = [](double v, double lo, double hi, int style) { double w = style <= 6 ? style : 3; return v <= lo ? lo + w / 2 : v >= hi ? hi - w / 2 : v; };
        if (b.right.style > 0 && y >= 1 && d.rowHeight(y) && (x < 1 || d.columnWidth(x))) { double e = in(x1, all.x, all.right(), b.right.style); paintBorder(c, b.right, e, d.rowTop(y), e, y1, o); }
        if (b.bottom.style > 0 && x >= 1 && d.columnWidth(x) && (y < 1 || d.rowHeight(y))) { double e = in(y1, all.y, all.bottom(), b.bottom.style); paintBorder(c, b.bottom, d.columnLeft(x), e, x1, e, o); }
    }
    floating(false);
    c.restore();
}

void paintHeaders(SkCanvas& c, Area& a, bool rows, std::int32_t first, std::int32_t last, double thickness, const CellPaint& o, const std::function<int(std::int32_t)>& selected) {
    Document& d = a.document;
    const Sheet& s = d.sheet();
    Style st = d.sheetStyle(-2);
    Look look = lookOf(d, st);
    SkPaint p;
    p.setAntiAlias(false);
    double origin = rows ? d.rowTop(first) : d.columnLeft(first), hair = o.screen ? 1 / o.scale : 0.5;
    for (std::int32_t i = first; i <= last; ++i) {
        double size = rows ? d.rowHeight(i) : d.columnWidth(i), at = (rows ? d.rowTop(i) : d.columnLeft(i)) - origin;
        if (size <= 0) continue;
        Rect b = rows ? Rect{0, at, thickness, size} : Rect{at, 0, size, thickness};
        int on = selected ? selected(i) : 0;
        std::int32_t own = st.get(prop::backEven);
        std::uint32_t back = own >= 0 ? shade(std::uint32_t(own), o) : o.dark ? 0x2A2E34 : 0xF3F5F7;
        if (on == 1) back = o.dark ? 0x3B4350 : 0xDCE6F2;
        if (on == 2) back = o.dark ? 0x2F5C9E : 0xA9C8F0;
        p.setColor(opaque(back));
        c.drawRect(skRect(b), p);
        p.setColor(opaque(o.contrast ? (o.dark ? 0xC0C0C0 : 0x404040) : o.dark ? 0x4A515B : 0xC4CCD4));
        c.drawRect(skRect({b.x, b.bottom() - hair, b.width, hair}), p);
        c.drawRect(skRect({b.right() - hair, b.y, hair, b.height}), p);
        const Dimension& dim = (rows ? s.rowDims : s.columnDims).at(i);
        std::u16string text = toUtf16(!dim.header.empty() ? dim.header : rows ? std::to_string(i) : columnName(i));
        look.color = shade(std::uint32_t(std::max(0, st.get(i & 1 && rows ? prop::textOdd : prop::textEven))), o);
        Size z = measure(text, look);
        c.save();
        c.clipRect(skRect(b));
        int v = st.get(prop::vertical), h = st.get(prop::horizontal);
        double y = v == 1 ? 1 : v == 3 ? b.height - z.height - 1 : (b.height - z.height) / 2;
        paintText(c, text, look, {b.x + 3, b.y + y, b.width - 6, z.height}, z.width > b.width - 6 || h == 1 ? Align::left : h == 3 ? Align::right : Align::center, false);
        if (!rows && a.sortedColumn == i && a.sortOrder >= 2 && b.width > 24) {
            SkPathBuilder q;
            double x = b.right() - 13, m = b.y + b.height / 2, k = a.sortOrder == 2 ? 2.5 : -2.5;
            q.moveTo(SkScalar(x), SkScalar(m + k)); q.lineTo(SkScalar(x + 4), SkScalar(m - k)); q.lineTo(SkScalar(x + 8), SkScalar(m + k)); q.close();
            SkPaint t;
            t.setAntiAlias(true);
            t.setColor(opaque(look.color));
            c.drawPath(q.detach(), t);
        }
        c.restore();
    }
}

}  // namespace pv::render
