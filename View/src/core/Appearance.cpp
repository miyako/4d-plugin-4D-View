// Styles, borders, fonts, formats and the geometry of rows and columns.
#include "Document.h"
#include "Format.h"
#include "Text.h"
#include <cmath>

namespace pv {

static const std::int32_t kFaces[] = {prop::bold, prop::italic, prop::underline, prop::outline, prop::shadow, prop::condensed, prop::extended};

Style Document::defaults() {
    static const Style d = [] {
        Style s;
        s.v[prop::backEven] = s.v[prop::backOdd] = -3;
        s.v[prop::basedOn] = -1;
        s.v[prop::font] = 1;
        s.v[prop::size] = 12;
        s.v[prop::formatDateTime] = 0;
        s.v[prop::formatPicture] = 5;
        s.v[prop::vertical] = 2;
        return s;
    }();
    return d;
}
const StyleSheet* Document::styleSheet(std::int32_t id) const {
    for (const StyleSheet& s : s_.sheets) if (s.id == id) return &s;
    return nullptr;
}
Style Document::sheetStyle(std::int32_t id) const {
    Style s;
    for (int depth = 0; depth < 16; ++depth) {
        const StyleSheet* k = styleSheet(id);
        if (!k) break;
        s.over(k->style);
        if (k->style.has(prop::basedOn) && k->style.get(prop::basedOn) != id) id = k->style.get(prop::basedOn);
        else if (id != -1 && !k->builtIn) id = -1;
        else break;
    }
    Style d = defaults();
    for (int p = 0; p < prop::count; ++p) if (!s.has(p)) s.v[std::size_t(p)] = d.v[std::size_t(p)];
    return s;
}
Style Document::style(Pos p) const {
    Style s;
    if (const Cell* c = s_.grid.find(p); c && c->style >= 0) s = styles_[std::size_t(c->style)];
    for (auto r = s_.regions.rbegin(); r != s_.regions.rend(); ++r) if (r->range.contains(p)) s.over(r->style);
    Style base = sheetStyle(s.has(prop::basedOn) ? s.get(prop::basedOn) : -1);
    for (int k = 0; k < prop::count; ++k) if (!s.has(k)) { s.v[std::size_t(k)] = base.v[std::size_t(k)]; if (base.has(k)) s.mask |= 1ull << k; }
    if (!s.has(prop::basedOn)) s.v[prop::basedOn] = -1;
    // Zero and negative numbers have the colour of the text until they are given their own.
    for (auto [own, text] : {std::pair{prop::zeroEven, prop::textEven}, {prop::zeroOdd, prop::textOdd}, {prop::minusEven, prop::textEven}, {prop::minusOdd, prop::textOdd}})
        if (!s.has(own)) { s.v[std::size_t(own)] = s.v[std::size_t(text)]; if (s.has(text)) s.mask |= 1ull << own; }
    std::int32_t face = 0;
    for (std::size_t i = 0; i < std::size(kFaces); ++i) if (s.get(kFaces[i])) face |= 1 << i;
    s.v[prop::face] = face;
    return s;
}
std::int32_t Document::cellProperty(Pos p, std::int32_t property) const {
    if (property == prop::cellWidth) return columnWidth(p.col);
    if (property == prop::cellHeight) return rowHeight(p.row);
    Style s = style(p);
    if (property == prop::locked && s.get(prop::hidden)) return 1;               // a hidden cell is locked as well
    return s.get(property);
}
static std::int32_t mixedValue(std::int32_t p) {
    if (p == prop::horizontal || p == prop::vertical || p == prop::rotation) return 255;
    if ((p >= prop::basedOn && p <= prop::formatPicture) || (p >= prop::backEven && p <= prop::size)) return 65535;
    return 2;
}
std::int32_t Document::rangeProperty(const Range& r, std::int32_t property) const {
    std::int32_t first = cellProperty({r.left, r.top}, property);
    if (r.single()) return first;
    bool mixed = false;
    if (property == prop::cellWidth) { for (std::int32_t c = r.left; c <= r.right && !mixed; ++c) mixed = columnWidth(c) != first; return mixed ? 65535 : first; }
    if (property == prop::cellHeight) { s_.rowDims.each([&](std::int32_t a, std::int32_t b, const Dimension&) { for (std::int32_t k : {a, a - 1, b + 1}) if (k >= r.top && k <= r.bottom && rowHeight(k) != first) mixed = true; }); return mixed ? 65535 : first; }
    if (r.count() <= 4096) {
        for (std::int32_t y = r.top; y <= r.bottom && !mixed; ++y) for (std::int32_t x = r.left; x <= r.right && !mixed; ++x) mixed = cellProperty({x, y}, property) != first;
    } else {                                                                       // one cell of each piece that the regions cut, and the stored cells
        std::set<std::int32_t> xs{r.left}, ys{r.top};
        for (const StyleRegion& k : s_.regions) if (k.range.meets(r)) { for (std::int32_t x : {k.range.left, k.range.right + 1}) if (x > r.left && x <= r.right) xs.insert(x); for (std::int32_t y : {k.range.top, k.range.bottom + 1}) if (y > r.top && y <= r.bottom) ys.insert(y); }
        for (std::int32_t y : ys) for (std::int32_t x : xs) if (!mixed && cellProperty({x, y}, property) != first) mixed = true;
        if (!mixed) s_.grid.each(r, [&](Pos p, const Cell& c) { if (!mixed && c.style >= 0 && cellProperty(p, property) != first) mixed = true; });
    }
    return mixed ? mixedValue(property) : first;
}
std::int32_t Document::styleIndex(const Style& s) {
    if (!s.mask) return -1;
    auto [i, isNew] = styleMap_.try_emplace(s, std::int32_t(styles_.size()));
    if (isNew) styles_.push_back(s);
    return i->second;
}
std::int32_t Document::borderIndex(const Borders& b) {
    if (b == Borders{}) return -1;
    auto [i, isNew] = borderMap_.try_emplace(b, std::int32_t(borderPool_.size()));
    if (isNew) borderPool_.push_back(b);
    return i->second;
}
static bool isColor(std::int32_t p) { return p >= prop::backEven && p <= prop::minusOdd; }

static Err checkProperty(const Document& d, std::int32_t p, std::int32_t v) {
    if (p < 0 || p >= prop::count || p == 5) return Err::property;
    if (isColor(p)) return v >= -3 && v <= 0xFFFFFF ? Err::ok : Err::color;
    switch (p) {
        case prop::basedOn: return d.styleSheet(v) ? Err::ok : Err::styleSheet;
        case prop::formatDateTime: return v >= 0 && v <= 21 ? Err::ok : Err::dateFormat;
        case prop::formatPicture: return v >= 0 && v <= 6 ? Err::ok : Err::pictureFormat;
        case prop::formatAlpha: case prop::formatNum: case prop::formatBool: return v == 0 || d.sheet().formats.count(v) ? Err::ok : Err::format;
        case prop::font: return d.sheet().fonts.count(v) ? Err::ok : Err::font;
        case prop::size: return v >= 1 && v <= 1000 ? Err::ok : Err::outOfRange;
        case prop::face: return v >= 0 && v <= 127 ? Err::ok : Err::styleValue;
        case prop::horizontal: return v >= 0 && v <= 3 ? Err::ok : Err::alignment;
        case prop::vertical: return v >= 0 && v <= 3 ? Err::ok : Err::alignment;
        case prop::rotation: return v >= 0 && v <= 3 ? Err::ok : Err::rotation;
        default: return v == 0 || v == 1 ? Err::ok : Err::styleValue;
    }
}
static bool ignored(std::int32_t p, std::int32_t v) {                             // the values that mean "leave it"
    if (isColor(p)) return v == -1;
    if (p == prop::horizontal || p == prop::vertical || p == prop::rotation) return v == 255;
    if (p == prop::basedOn || (p >= prop::formatAlpha && p <= prop::formatPicture) || p == prop::font || p == prop::size) return v == 65535;
    return v == 2 && p != prop::face;
}
static Style single(std::int32_t p, std::int32_t v) {
    Style s;
    if (p == prop::face) { for (std::size_t i = 0; i < std::size(kFaces); ++i) s.set(kFaces[i], v >> i & 1); return s; }
    s.set(p, v);
    return s;
}
Err Document::setProperty(const Range& r, std::int32_t p, std::int32_t v) {
    if (!valid(r)) return Err::range;
    if (p == prop::cellWidth) { if (v < 0) return Err::columnWidth; setSize(false, r.left, r.right, v); return Err::ok; }
    if (p == prop::cellHeight) { if (v < 0) return Err::rowHeight; setSize(true, r.top, r.bottom, v); return Err::ok; }
    if (p >= 0 && p < prop::count && ignored(p, v)) return Err::ok;
    if (Err e = checkProperty(*this, p, v); e != Err::ok) return e;
    Style add = single(p, v);
    modified = true;
    ++version_;
    if (r.count() <= 512) {
        for (std::int32_t y = r.top; y <= r.bottom; ++y) for (std::int32_t x = r.left; x <= r.right; ++x) {
            Cell& c = s_.grid.at({x, y});
            Style s = add;
            if (c.style >= 0) s.over(styles_[std::size_t(c.style)]);
            c.style = styleIndex(s);
        }
        return Err::ok;
    }
    s_.grid.change(r, [&](Pos, Cell& c) {
        if (c.style < 0) return;
        Style s = styles_[std::size_t(c.style)];
        for (int k = 0; k < prop::count; ++k) if (add.has(k)) s.clear(k);
        c.style = styleIndex(s);
    });
    // One region per rectangle; what a new region hides goes away.
    for (std::size_t i = s_.regions.size(); i-- > 0;) {
        StyleRegion& k = s_.regions[i];
        if (k.range == r) { bool covered = false; for (std::size_t j = i + 1; j < s_.regions.size(); ++j) covered |= s_.regions[j].range.meets(r) && (s_.regions[j].style.mask & add.mask); if (!covered) { Style s = add; s.over(k.style); k.style = s; return Err::ok; } }
        if (r.contains(k.range)) { for (int q = 0; q < prop::count; ++q) if (add.has(q)) k.style.clear(q); if (!k.style.mask) s_.regions.erase(s_.regions.begin() + std::ptrdiff_t(i)); }
    }
    s_.regions.push_back({r, add});
    return Err::ok;
}
Err Document::setSheetProperty(std::int32_t id, std::int32_t p, std::int32_t v) {
    auto s = std::find_if(s_.sheets.begin(), s_.sheets.end(), [&](const StyleSheet& k) { return k.id == id; });
    if (s == s_.sheets.end()) return Err::styleSheet;
    if (p == prop::cellWidth || p == prop::cellHeight) return Err::property;
    if (p >= 0 && p < prop::count && ignored(p, v)) return Err::ok;
    if (p == prop::basedOn && v == 0) { s->style.clear(p); modified = true; ++version_; return Err::ok; }
    if (Err e = checkProperty(*this, p, v); e != Err::ok) return e;
    if (p == prop::basedOn) {                                                       // no sheet may be based on itself, whatever the way
        std::int32_t k = v;
        for (int n = 0; k && n < 100; ++n) { if (k == id) return Err::styleSheet; const StyleSheet* t = styleSheet(k); k = t && t->style.has(prop::basedOn) ? t->style.get(prop::basedOn) : 0; }
    }
    Style add = single(p, v);
    add.over(s->style);
    s->style = add;
    modified = true;
    ++version_;
    return Err::ok;
}
// The pieces of a that lie outside b.
static std::vector<Range> without(const Range& a, const Range& b) {
    if (!a.meets(b)) return {a};
    std::vector<Range> v;
    std::int32_t top = std::max(a.top, b.top), bottom = std::min(a.bottom, b.bottom);
    if (a.top < b.top) v.push_back({a.left, a.top, a.right, b.top - 1});
    if (a.bottom > b.bottom) v.push_back({a.left, b.bottom + 1, a.right, a.bottom});
    if (a.left < b.left) v.push_back({a.left, top, b.left - 1, bottom});
    if (a.right > b.right) v.push_back({b.right + 1, top, a.right, bottom});
    return v;
}
void Document::clearStyle(const Range& r) {
    s_.grid.change(r, [](Pos, Cell& c) { c.style = -1; });
    std::vector<StyleRegion> keep;
    for (const StyleRegion& k : s_.regions) for (const Range& p : without(k.range, r)) keep.push_back({p, k.style});
    s_.regions = std::move(keep);
    modified = true;
    ++version_;
}

// ---- borders: frame e = left top right bottom innerHor innerVert -------------------------------------------------------

static Edge rightOf(const BorderRegion& b, Pos p) {
    if (p.row < b.range.top || p.row > b.range.bottom) return {};
    if (p.col == b.range.left - 1) return b.frame.e[0];
    if (p.col == b.range.right) return b.frame.e[2];
    return p.col >= b.range.left && p.col < b.range.right ? b.frame.e[5] : Edge{};
}
static Edge bottomOf(const BorderRegion& b, Pos p) {
    if (p.col < b.range.left || p.col > b.range.right) return {};
    if (p.row == b.range.top - 1) return b.frame.e[1];
    if (p.row == b.range.bottom) return b.frame.e[3];
    return p.row >= b.range.top && p.row < b.range.bottom ? b.frame.e[4] : Edge{};
}
// Column 0 and row 0 have no cells: their edges are always regions.
Borders Document::bordersAt(Pos p) const {
    Borders b;
    if (const Cell* c = s_.grid.find(p); c && c->border >= 0) b = borderPool_[std::size_t(c->border)];
    for (auto r = s_.borders.rbegin(); r != s_.borders.rend() && (b.right.style < 0 || b.bottom.style < 0); ++r) {
        if (b.right.style < 0) b.right = rightOf(*r, p);
        if (b.bottom.style < 0) b.bottom = bottomOf(*r, p);
    }
    if (b.right.style < 0) b.right = {0, 0};
    if (b.bottom.style < 0) b.bottom = {0, 0};
    return b;
}
void Document::setBorders(const Range& r, const BorderFrame& f) {
    modified = true;
    ++version_;
    BorderRegion region{r, f};
    Range touched{std::max(1, r.left - 1), std::max(1, r.top - 1), r.right, r.bottom};
    bool small = r.count() <= 512 && r.left > 1 && r.top > 1;
    auto apply = [&](Pos p, Cell& c, bool write) {
        Edge x = rightOf(region, p), y = bottomOf(region, p);
        if (x.style < 0 && y.style < 0) return;
        Borders b = c.border >= 0 ? borderPool_[std::size_t(c.border)] : Borders{};
        if (x.style >= 0) b.right = write ? x : Edge{};
        if (y.style >= 0) b.bottom = write ? y : Edge{};
        c.border = borderIndex(b);
    };
    if (small) {
        for (std::int32_t y = touched.top; y <= touched.bottom; ++y) for (std::int32_t x = touched.left; x <= touched.right; ++x) { Pos p{x, y}; apply(p, s_.grid.at(p), true); s_.grid.settle(p); }
        return;
    }
    s_.grid.change(touched, [&](Pos p, Cell& c) { apply(p, c, false); });
    if (!s_.borders.empty() && s_.borders.back().range == r) { for (std::size_t i = 0; i < 6; ++i) if (f.e[i].style >= 0) s_.borders.back().frame.e[i] = f.e[i]; return; }
    s_.borders.push_back(region);
}
void Document::clearBorders(const Range& r) {
    BorderFrame none;
    for (Edge& e : none.e) e = {0, 0};
    std::erase_if(s_.borders, [&](const BorderRegion& b) { return r.contains(b.range); });
    bool any = std::any_of(s_.borders.begin(), s_.borders.end(), [&](const BorderRegion& b) { return b.range.meets({r.left - 1, r.top - 1, r.right + 1, r.bottom + 1}); });
    if (any || r.count() <= 512) { setBorders(r, none); return; }
    s_.grid.change({std::max(1, r.left - 1), std::max(1, r.top - 1), r.right, r.bottom}, [&](Pos p, Cell& c) {
        if (c.border < 0) return;
        Borders b = borderPool_[std::size_t(c.border)];
        if (p.row >= r.top) b.right = {};
        if (p.col >= r.left) b.bottom = {};
        c.border = borderIndex(b);
    });
    modified = true;
    ++version_;
}

// ---- fonts and formats --------------------------------------------------------------------------------------------------------

std::int32_t Document::fontId(const std::string& name, bool add) {
    for (const auto& [i, n] : s_.fonts) if (sameName(n, name)) return i;
    if (!add || name.empty()) return 0;
    s_.fonts[s_.nextFont] = name;
    return s_.nextFont++;
}
std::string Document::fontName(std::int32_t id) const { auto i = s_.fonts.find(id); return i == s_.fonts.end() ? "Arial" : i->second; }
std::int32_t Document::formatId(const std::string& f, bool add) {
    for (const auto& [i, n] : s_.formats) if (n == f) return i;
    if (!add || f.empty()) return 0;
    s_.formats[s_.nextFormat] = f;
    return s_.nextFormat++;
}
std::string Document::formatText(std::int32_t id) const { auto i = s_.formats.find(id); return i == s_.formats.end() ? "" : i->second; }

// ---- geometry --------------------------------------------------------------------------------------------------------------------------

std::int32_t Document::columnWidth(std::int32_t c) const { const Dimension& d = s_.columnDims.at(c); return d.hidden ? 0 : d.size < 0 ? s_.defaultWidth : d.size; }
std::int32_t Document::rowHeight(std::int32_t r) const { const Dimension& d = s_.rowDims.at(r); return d.hidden ? 0 : d.size < 0 ? s_.defaultHeight : d.size; }
void Document::measure(bool rows) const {
    Positions& p = rows ? rowPositions_ : columnPositions_;
    if (p.valid) return;
    p = {};
    double at = 0;
    std::int32_t next = 1, count = rows ? s_.rows : s_.columns, base = rows ? s_.defaultHeight : s_.defaultWidth;
    auto add = [&](std::int32_t last, double each) { if (last < next) return; at += each * (last - next + 1); p.last.push_back(last); p.end.push_back(at); p.each.push_back(each); next = last + 1; };
    (rows ? s_.rowDims : s_.columnDims).each([&](std::int32_t a, std::int32_t b, const Dimension& d) { if (a > count) return; add(a - 1, base); add(std::min(b, count), d.hidden ? 0 : d.size < 0 ? base : d.size); });
    add(count, base);
    p.valid = true;
}
static double before(const std::vector<std::int32_t>& last, const std::vector<double>& end, const std::vector<double>& each, std::int32_t i) {
    std::size_t k = std::size_t(std::lower_bound(last.begin(), last.end(), i - 1) - last.begin());
    if (i <= 1 || last.empty()) return 0;
    if (k >= last.size()) return end.back();
    return end[k] - each[k] * (last[k] - (i - 1));
}
static std::int32_t indexAt(const std::vector<std::int32_t>& last, const std::vector<double>& end, const std::vector<double>& each, double x) {
    if (x < 0 || last.empty()) return 1;
    std::size_t k = std::size_t(std::upper_bound(end.begin(), end.end(), x) - end.begin());
    if (k >= end.size()) return last.back();
    double from = k ? end[k - 1] : 0;
    return (k ? last[k - 1] : 0) + 1 + (each[k] > 0 ? std::int32_t((x - from) / each[k]) : 0);
}
double Document::columnLeft(std::int32_t c) const { measure(false); return before(columnPositions_.last, columnPositions_.end, columnPositions_.each, c); }
double Document::rowTop(std::int32_t r) const { measure(true); return before(rowPositions_.last, rowPositions_.end, rowPositions_.each, r); }
std::int32_t Document::columnAt(double x) const { measure(false); return indexAt(columnPositions_.last, columnPositions_.end, columnPositions_.each, x); }
std::int32_t Document::rowAt(double y) const { measure(true); return indexAt(rowPositions_.last, rowPositions_.end, rowPositions_.each, y); }
void Document::changeDims(bool rows, std::int32_t first, std::int32_t last, const std::function<void(Dimension&)>& fn) {
    (rows ? s_.rowDims : s_.columnDims).change(first, last, fn);
    (rows ? rowPositions_ : columnPositions_).valid = false;
    modified = true;
    ++version_;
}
void Document::setSize(bool rows, std::int32_t first, std::int32_t last, std::int32_t size) { changeDims(rows, first, last, [&](Dimension& d) { d.size = size; if (size) d.hidden = false; }); }
Rect Document::cellRect(const Range& r) const { double x = columnLeft(r.left), y = rowTop(r.top); return {x, y, columnLeft(r.right + 1) - x, rowTop(r.bottom + 1) - y}; }

}  // namespace pv
