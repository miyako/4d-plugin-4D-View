// Cells, structure, copy and paste, sort, undo.
#include "Document.h"
#include "Format.h"
#include "Text.h"
#include <cmath>

namespace pv {

std::int32_t Value::typeCode() const {
    switch (kind) {
        case Kind::none: return 0;
        case Kind::number: return 1;
        case Kind::text: case Kind::error: return 2;
        case Kind::time: return 3;
        case Kind::date: return 4;
        case Kind::dateTime: return 5;
        case Kind::boolean: return 6;
        case Kind::picture: return 7;
    }
    return 0;
}
bool Value::operator==(const Value& o) const {
    if (kind != o.kind) return false;
    if (kind == Kind::text) return text() == o.text();
    if (kind == Kind::error) return error == o.error;
    if (kind == Kind::picture) return picture() == o.picture() || (picture() && o.picture() && picture()->bytes == o.picture()->bytes);
    return kind == Kind::none || number == o.number;
}

Document::Document() { reset(); }
void Document::reset(std::int32_t columns, std::int32_t rows) {
    s_ = {};
    s_.columns = columns;
    s_.rows = rows;
    StyleSheet cells{-1, "Cells", {}, true}, headers{-2, "Columns/Rows Headers", {}, true}, page{-3, "Page Header & Footer", {}, true};
    headers.style.set(prop::size, 11);
    headers.style.set(prop::horizontal, 2);
    page.style.set(prop::size, 10);
    s_.sheets = {cells, headers, page};
    for (const char* f : {"Arial", "Courier New", "Georgia", "Times New Roman", "Trebuchet MS", "Verdana"}) fontId(f);
    for (const std::string& f : defaultNumberFormats()) formatId(f);
    s_.info.created = s_.info.modified = now();
    replaced();
    clearUndo();
    modified = false;
}
void Document::replaced() {
    columnPositions_.valid = rowPositions_.valid = false;
    pages_.clear();
    fresh_.clear();
    indexed_ = false;
    recalculateAll();
}
Err Document::resize(std::int32_t columns, std::int32_t rows) {
    if (columns < 1 || rows < 1 || columns > kMaxColumns || rows > kMaxRows) return Err::outOfRange;
    Range u = used();
    if (u.left && (u.right > columns || u.bottom > rows)) return Err::outOfRange;
    s_.columns = columns;
    s_.rows = rows;
    std::erase_if(s_.regions, [&](StyleRegion& r) { r.range.right = std::min(r.range.right, columns); r.range.bottom = std::min(r.range.bottom, rows); return r.range.left > columns || r.range.top > rows; });
    std::erase_if(s_.borders, [&](BorderRegion& r) { return r.range.left > columns || r.range.top > rows; });
    columnPositions_.valid = rowPositions_.valid = false;
    modified = true;
    ++version_;
    return Err::ok;
}

// ---- cells ---------------------------------------------------------------------------------------------------------------

bool Document::contentAt(Pos p) const { if (s_.dynamic.contains(p)) return true; const Cell* c = s_.grid.find(p); return c && c->content(); }
Range Document::used(bool contentOnly) const {
    Range r = s_.grid.used(contentOnly);
    if (s_.dynamic.active() && s_.dynamic.rows > 0) { Range d = s_.dynamic.range(); r = r.left ? Range{1, 1, std::max(r.right, d.right), std::max(r.bottom, d.bottom)} : d; }
    return r;
}
Err Document::setValue(Pos p, Value v) {
    if (!valid(p)) return p.col < 1 || p.col > s_.columns ? Err::column : Err::row;
    if (s_.dynamic.contains(p)) { setDynamicValue(p, std::move(v)); return Err::ok; }
    Cell& c = s_.grid.at(p);
    bool had = c.formula != nullptr;
    c.value = std::move(v);
    c.formula = nullptr;
    if (c.extra) { Extra e = *c.extra; e.link = {}; c.extra = e == Extra{} ? nullptr : std::make_shared<const Extra>(e); }
    s_.grid.settle(p);
    if (had) { indexed_ = false; dirty_.erase(key(p)); answers_.erase(key(p)); }
    changed(p);
    return Err::ok;
}
Err Document::setFormula(Pos p, FormulaPtr f) {
    if (!valid(p)) return p.col < 1 || p.col > s_.columns ? Err::column : Err::row;
    if (s_.dynamic.contains(p)) return Err::linkedArea;
    Cell& c = s_.grid.at(p);
    if (c.formula) indexed_ = false;
    c.formula = std::move(f);
    c.value = {};
    if (c.extra) { Extra e = *c.extra; e.link = {}; c.extra = e == Extra{} ? nullptr : std::make_shared<const Extra>(e); }
    if (indexed_) addDependencies(p, *c.formula);
    dirty_.insert(key(p));
    fresh_.insert(key(p));
    answers_.erase(key(p));
    changed(p);
    return Err::ok;
}
Err Document::setText(Pos p, const std::string& text, bool) {
    if (!text.empty() && text[0] == '=' && text.size() > 1) {
        auto f = parseFormula(text, Dialect::view, s_.columns, s_.rows);
        if (!f) return Err::formula;
        return setFormula(p, std::make_shared<const Formula>(std::move(*f)));
    }
    if (text.empty()) return setValue(p, {});
    if (text[0] == '\'' && text.size() > 1) return setValue(p, Value::ofText(text.substr(1)));    // text that looks like something else
    Typed t = recognise(text);
    Value v = t.kind == Typed::number ? Value::of(t.value) : t.kind == Typed::date ? Value::ofDate(t.value) : t.kind == Typed::time ? Value::ofTime(t.value)
            : t.kind == Typed::dateTime ? Value::ofDateTime(t.value) : t.kind == Typed::boolean ? Value::ofBool(t.value != 0) : Value::ofText(text);
    Err e = setValue(p, std::move(v));
    if (e == Err::ok && t.percent && !style(p).get(prop::formatNum)) setProperty({p.col, p.row, p.col, p.row}, prop::formatNum, formatId(trim(text).find(locale().decimal) == std::string::npos ? "[x]0%" : "[x]0.00%"));
    return e;
}
Err Document::setLink(Pos p, Link l) {
    if (Err e = setValue(p, {}); e != Err::ok) return e;
    if (s_.dynamic.contains(p)) return Err::linkedArea;
    Cell& c = s_.grid.at(p);
    Extra x = c.extra ? *c.extra : Extra{};
    x.link = std::move(l);
    c.extra = x == Extra{} ? nullptr : std::make_shared<const Extra>(x);
    s_.grid.settle(p);
    return Err::ok;
}
Err Document::setControl(Pos p, Control k) {
    if (!valid(p)) return Err::range;
    if (s_.dynamic.contains(p)) return Err::linkedArea;
    Cell& c = s_.grid.at(p);
    Extra x = c.extra ? *c.extra : Extra{};
    x.control = k.type ? std::move(k) : Control{};
    c.extra = x == Extra{} ? nullptr : std::make_shared<const Extra>(x);
    s_.grid.settle(p);
    changed(p);
    return Err::ok;
}
Err Document::setLinkedValue(Pos p, Value v) {
    const Cell* c = s_.grid.find(p);
    if (!c || c->value == v) return Err::ok;
    bool was = modified;
    s_.grid.at(p).value = std::move(v);
    changed(p);
    modified = was;
    return Err::ok;
}
std::string Document::formulaText(Pos p, Dialect d) {
    const Cell* c = s_.grid.find(p);
    if (!c || !c->formula) return "";
    FormulaPtr f = c->formula;
    return printFormula(*f, d, [&](const Node& n) {
        std::function<bool(const Node&)> text = [&](const Node& k) -> bool {
            switch (k.op) {
                case Op::text: case Op::concat: return true;
                case Op::cell: return k.a.col && value({k.a.col, k.a.row}).kind == Value::Kind::text;
                case Op::name: { auto r = named(k.text); return r && value({r->left, r->top}).kind == Value::Kind::text; }
                case Op::paren: return text(k.args[0]);
                case Op::add: return text(k.args[0]) || text(k.args[1]);
                case Op::function: { std::string x = functions()[std::size_t(k.number)].view ? functions()[std::size_t(k.number)].view : ""; return x == "String" || x == "SubString" || x == "FindCell" || x == "Type" || (x == "If" && k.args.size() > 1 && text(k.args[1])); }
                default: return false;
            }
        };
        return text(n);
    });
}
std::string Document::editText(Pos p) {
    const Cell* c = s_.grid.find(p);
    if (c && c->formula) return "=" + formulaText(p);
    if (c && c->extra && c->extra->link.kind == Link::Kind::variable && !c->extra->control.type) return "=" + c->extra->link.variable;
    Value v = value(p);
    switch (v.kind) {
        case Value::Kind::number: return generalNumber(v.number);
        case Value::Kind::date: return formatDateTime(v.number, 0, true, false, 4);
        case Value::Kind::time: return formatDateTime(0, v.number, false, true, 17);
        case Value::Kind::dateTime: { double d = std::floor(v.number / 86400); return formatDateTime(d, 0, true, false, 4) + " " + formatDateTime(0, v.number - d * 86400, false, true, 17); }
        case Value::Kind::boolean: return v.number != 0 ? "True" : "False";
        case Value::Kind::text: return recognise(v.text()).kind != Typed::none || (v.text().size() > 1 && (v.text()[0] == '=' || v.text()[0] == '\'')) ? "'" + v.text() : v.text();
        default: return "";
    }
}
static std::string alpha(const std::string& s, const std::string& f) {              // ## ## ## takes the characters one by one
    std::size_t places = std::size_t(std::count(f.begin(), f.end(), '#'));
    if (!places) return s;
    std::u16string t = toUtf16(s), o;
    std::size_t i = 0;
    for (char16_t c : toUtf16(f)) { if (c == '#') { if (i < t.size()) o += t[i++]; } else if (i < t.size()) o += c; }
    return toUtf8(o);
}
std::string Document::displayValue(const Value& v, const Style& s) {
    switch (v.kind) {
        case Value::Kind::none: case Value::Kind::picture: return "";
        case Value::Kind::error: return errorText(v.error);
        case Value::Kind::number: return formatNumber(v.number, formatText(s.get(prop::formatNum)));
        case Value::Kind::boolean: { std::string f = formatText(s.get(prop::formatBool)); std::size_t i = f.find(';'); if (i != std::string::npos) return v.number != 0 ? f.substr(0, i) : f.substr(i + 1, f.find(';', i + 1) - i - 1); return v.number != 0 ? "True" : "False"; }
        case Value::Kind::date: return formatDateTime(v.number, 0, true, false, s.get(prop::formatDateTime));
        case Value::Kind::time: return formatDateTime(0, v.number, false, true, s.get(prop::formatDateTime));
        case Value::Kind::dateTime: { double d = std::floor(v.number / 86400); return formatDateTime(d, v.number - d * 86400, true, true, s.get(prop::formatDateTime)); }
        case Value::Kind::text: return alpha(v.text(), formatText(s.get(prop::formatAlpha)));
    }
    return "";
}
std::string Document::display(Pos p) { return displayValue(value(p), style(p)); }

// ---- names -----------------------------------------------------------------------------------------------------------------------

std::vector<NamedRange>::const_iterator Document::name(const std::string& n) const { return std::find_if(s_.names.begin(), s_.names.end(), [&](const NamedRange& r) { return sameName(r.name, n); }); }
Err Document::setName(Pos p, const std::string& raw, bool replace) {
    if (!valid(p)) return Err::range;
    std::string n = trim(raw);
    if (n.empty() && !replace) return Err::cellName;
    if (!n.empty()) {
        // The first three characters may not be digits, and a name may not read as a cell.
        for (std::size_t i = 0; i < std::min<std::size_t>(3, n.size()); ++i) if (n[i] >= '0' && n[i] <= '9') return Err::cellName;
        auto f = parseFormula(n, Dialect::view, kMaxColumns, kMaxRows);
        if (!f || f->root.op != Op::name || f->root.text != n) return Err::cellName;
        if (auto i = name(n); i != s_.names.end() && !(i->range == Range{p.col, p.row, p.col, p.row})) return Err::nameUsed;
    }
    if (replace) std::erase_if(s_.names, [&](const NamedRange& r) { return r.range == Range{p.col, p.row, p.col, p.row}; });
    if (!n.empty() && name(n) == s_.names.end()) s_.names.push_back({n, {p.col, p.row, p.col, p.row}});
    modified = true;
    structureChanged();
    return Err::ok;
}
std::string Document::nameAt(Pos p) const {
    std::string s;
    for (const NamedRange& r : s_.names) if (r.range == Range{p.col, p.row, p.col, p.row}) s += (s.empty() ? "" : ";") + r.name;
    return s;
}

// ---- rows, columns and cells that move --------------------------------------------------------------------------------------------------

bool Document::locked(Pos p) const { Style s = style(p); return s.get(prop::locked) || s.get(prop::hidden); }
Err Document::guardStructure(const Range& r) const { return s_.dynamic.active() && s_.dynamic.range().meets(r) ? Err::linkedArea : Err::ok; }
void Document::shiftOthers(const Shift& s) {
    std::vector<std::pair<Pos, FormulaPtr>> formulas;
    s_.grid.each(all(), [&](Pos p, const Cell& c) { if (c.formula) if (FormulaPtr f = shifted(c.formula, s); f != c.formula) formulas.push_back({p, f}); });
    for (auto& [p, f] : formulas) s_.grid.at(p).formula = f;
    auto shift = [&](Range& r) { shiftRange(r, s); r.right = std::min(r.right, s_.columns); r.bottom = std::min(r.bottom, s_.rows); return r.left == 0 || r.left > r.right || r.top > r.bottom; };
    std::erase_if(s_.names, [&](NamedRange& n) { return shift(n.range); });
    std::erase_if(s_.merged, shift);
    for (Range* r : {&s_.print.area, &s_.exportArea}) if (r->left && shift(*r)) *r = {};
    for (FloatingPicture& p : s_.pictures) { Range r{p.anchor.col, p.anchor.row, p.anchor.col, p.anchor.row}; shiftRange(r, s); if (r.left) p.anchor = {std::min(r.left, s_.columns), std::min(r.top, s_.rows)}; else (s.rows ? p.anchor.row : p.anchor.col) = s.at; }
    bool whole = s.rows ? s.within.left == 1 && s.within.right == s_.columns : s.within.top == 1 && s.within.bottom == s_.rows;
    if (whole) { std::erase_if(s_.regions, [&](StyleRegion& r) { return shift(r.range); }); std::erase_if(s_.borders, [&](BorderRegion& r) { return shift(r.range); }); }
}
Err Document::insert(bool rows, std::int32_t at, std::int32_t count) {
    std::int32_t size = rows ? s_.rows : s_.columns;
    if (count < 1) return Err::insertCount;
    if (at < 1 || at > size) return rows ? Err::row : Err::column;
    count = std::min(count, size - at + 1);
    Range moving = rows ? Range{1, at, s_.columns, s_.rows} : Range{at, 1, s_.columns, s_.rows};
    if (Err e = guardStructure(moving); e != Err::ok) return e;
    Range lost = rows ? Range{1, size - count + 1, s_.columns, size} : Range{size - count + 1, 1, size, s_.rows};
    if (Range u = used(); u.left && u.meets(lost)) return Err::outOfRange;            // full: nothing may fall off the edge
    auto cells = s_.grid.take(moving);
    for (auto& [p, c] : cells) { Pos q = rows ? Pos{p.col, p.row + count} : Pos{p.col + count, p.row}; if (valid(q)) s_.grid.at(q) = std::move(c); }
    (rows ? s_.rowDims : s_.columnDims).shift(at, count);
    shiftOthers({rows, at, count, all()});
    columnPositions_.valid = rowPositions_.valid = false;
    modified = true;
    structureChanged();
    return Err::ok;
}
Err Document::remove(bool rows, std::int32_t at, std::int32_t count) {
    std::int32_t size = rows ? s_.rows : s_.columns;
    if (count < 1) return Err::deleteCount;
    if (at < 1 || at > size) return rows ? Err::row : Err::column;
    count = std::min(count, size - at + 1);
    if (Err e = guardStructure(rows ? Range{1, at, s_.columns, s_.rows} : Range{at, 1, s_.columns, s_.rows}); e != Err::ok) return e;
    s_.grid.take(rows ? Range{1, at, s_.columns, at + count - 1} : Range{at, 1, at + count - 1, s_.rows});
    auto cells = s_.grid.take(rows ? Range{1, at + count, s_.columns, s_.rows} : Range{at + count, 1, s_.columns, s_.rows});
    for (auto& [p, c] : cells) s_.grid.at(rows ? Pos{p.col, p.row - count} : Pos{p.col - count, p.row}) = std::move(c);
    (rows ? s_.rowDims : s_.columnDims).shift(at, -count);
    shiftOthers({rows, at, -count, all()});
    columnPositions_.valid = rowPositions_.valid = false;
    modified = true;
    structureChanged();
    return Err::ok;
}
Err Document::insertCells(const Range& r, bool down) {
    if (!valid(r)) return Err::range;
    Range band = down ? Range{r.left, r.top, r.right, s_.rows} : Range{r.left, r.top, s_.columns, r.bottom};
    if (Err e = guardStructure(band); e != Err::ok) return e;
    std::int32_t n = down ? r.bottom - r.top + 1 : r.right - r.left + 1;
    Range lost = down ? Range{r.left, s_.rows - n + 1, r.right, s_.rows} : Range{s_.columns - n + 1, r.top, s_.columns, r.bottom};
    if (s_.grid.used(true).meets(lost)) { bool any = false; s_.grid.each(lost, [&](Pos, const Cell& c) { any |= c.content(); }); if (any) return Err::outOfRange; }
    auto cells = s_.grid.take(band);
    for (auto& [p, c] : cells) { Pos q = down ? Pos{p.col, p.row + n} : Pos{p.col + n, p.row}; if (valid(q)) s_.grid.at(q) = std::move(c); }
    shiftOthers({down, down ? r.top : r.left, n, band});
    modified = true;
    structureChanged();
    return Err::ok;
}
Err Document::deleteCells(const Range& r, bool up) {
    if (!valid(r)) return Err::range;
    Range band = up ? Range{r.left, r.top, r.right, s_.rows} : Range{r.left, r.top, s_.columns, r.bottom};
    if (Err e = guardStructure(band); e != Err::ok) return e;
    std::int32_t n = up ? r.bottom - r.top + 1 : r.right - r.left + 1;
    s_.grid.take(r);
    auto cells = s_.grid.take(band);
    for (auto& [p, c] : cells) s_.grid.at(up ? Pos{p.col, p.row - n} : Pos{p.col - n, p.row}) = std::move(c);
    shiftOthers({up, up ? r.top : r.left, -n, band});
    modified = true;
    structureChanged();
    return Err::ok;
}

// ---- clear, copy, paste ------------------------------------------------------------------------------------------------------------------

Err Document::clear(const Range& r, int parts, bool keepLocked) {
    if (!valid(r)) return Err::range;
    if (parts & (partValues | partFormulas)) {
        if (s_.dynamic.active() && s_.dynamic.range().meets(r) && s_.dynamic.rows) return Err::linkedArea;
        std::vector<Pos> list;
        s_.grid.each(r, [&](Pos p, const Cell& c) {
            bool formula = c.formula || (c.extra && c.extra->link.kind != Link::Kind::none);
            if (c.content() && (parts & (formula ? partFormulas : partValues))) list.push_back(p);
            else if (c.formula && (parts & partValues) && !(parts & partFormulas)) {}
        });
        for (Pos p : list) {
            if (keepLocked && locked(p)) continue;
            Cell& c = s_.grid.at(p);
            if (c.formula) { indexed_ = false; dirty_.erase(key(p)); }
            c.value = {};
            c.formula = nullptr;
            c.extra = nullptr;
            s_.grid.settle(p);
            changed(p);
        }
    }
    if (parts & partFormats) clearStyle(r);
    if (parts & partBorders) clearBorders(r);
    modified = true;
    ++version_;
    return Err::ok;
}
Clip Document::copy(const Range& r) {
    Clip k;
    k.range = r;
    s_.grid.each(r, [&](Pos p, const Cell& c) {
        if (s_.dynamic.contains(p) || !c.content()) return;
        settle(p);
        k.cells.push_back({{p.col - r.left + 1, p.row - r.top + 1}, *s_.grid.find(p)});
    });
    if (s_.dynamic.active()) for (std::int32_t y = r.top; y <= std::min(r.bottom, s_.dynamic.rows); ++y) for (std::int32_t x = r.left; x <= std::min(r.right, std::int32_t(s_.dynamic.columns.size())); ++x) { Cell c; c.value = value({x, y}); if (!c.value.empty()) k.cells.push_back({{x - r.left + 1, y - r.top + 1}, c}); }
    auto look = [&](Pos p) {
        Style own;
        if (const Cell* c = s_.grid.find(p); c && c->style >= 0) own = styles_[std::size_t(c->style)];
        for (auto i = s_.regions.rbegin(); i != s_.regions.rend(); ++i) if (i->range.contains(p)) own.over(i->style);
        Pos q{p.col - r.left + 1, p.row - r.top + 1};
        if (own.mask && r.contains(p)) k.styles.push_back({q, own});
        Borders b = bordersAt(p);
        if (p.row < r.top) b.right = {0, 0};
        if (p.col < r.left) b.bottom = {0, 0};
        if (b.right.style || b.bottom.style) k.borders.push_back({q, b});
    };
    Range edge{std::max(1, r.left - 1), std::max(1, r.top - 1), r.right, r.bottom};
    if (r.count() <= 20000) for (std::int32_t y = r.top - 1; y <= r.bottom; ++y) for (std::int32_t x = r.left - 1; x <= r.right; ++x) look({x, y});
    else s_.grid.each(edge, [&](Pos p, const Cell&) { look(p); });
    for (const auto& s : k.styles) if (s.second.has(prop::basedOn)) if (const StyleSheet* t = styleSheet(s.second.get(prop::basedOn)); t && std::find(k.sheets.begin(), k.sheets.end(), *t) == k.sheets.end()) k.sheets.push_back(*t);
    k.fonts = s_.fonts;
    k.formats = s_.formats;
    if (r.top == 1 && r.bottom == s_.rows) for (std::int32_t x = r.left; x <= r.right; ++x) if (const Dimension& d = s_.columnDims.at(x); !(d == Dimension{})) k.columnDims[x - r.left + 1] = d;
    if (r.left == 1 && r.right == s_.columns) s_.rowDims.each([&](std::int32_t a, std::int32_t b, const Dimension& d) { for (std::int32_t y = std::max(a, r.top); y <= std::min(b, r.bottom); ++y) k.rowDims[y - r.top + 1] = d; });
    return k;
}
Err Document::paste(const Clip& k, Pos at, int parts, Range* pasted) {
    std::int32_t w = k.range.right - k.range.left + 1, h = k.range.bottom - k.range.top + 1;
    if (!valid(at)) return Err::range;
    Range to{at.col, at.row, std::min(s_.columns, at.col + w - 1), std::min(s_.rows, at.row + h - 1)};
    if (pasted) *pasted = to;
    if ((parts & (partValues | partFormulas)) && s_.dynamic.active() && s_.dynamic.rows && s_.dynamic.range().meets(to)) return Err::linkedArea;
    if (parts & (partValues | partFormulas)) {
        std::vector<Pos> old;
        if ((parts & partValues) && (parts & partFormulas)) s_.grid.each(to, [&](Pos p, const Cell& c) { if (c.content()) old.push_back(p); });
        for (Pos p : old) { Cell& c = s_.grid.at(p); if (c.formula) indexed_ = false; c.value = {}; c.formula = nullptr; c.extra = nullptr; s_.grid.settle(p); changed(p); }
        for (const auto& [q, c] : k.cells) {
            Pos p{at.col + q.col - 1, at.row + q.row - 1};
            if (!valid(p)) continue;
            if (c.formula && (parts & partFormulas)) {
                auto f = std::make_shared<const Formula>(moved(*c.formula, p.col - (k.range.left + q.col - 1), p.row - (k.range.top + q.row - 1), s_.columns, s_.rows));
                bool keep = !f->supported;
                setFormula(p, f);
                if (keep) s_.grid.at(p).value = c.value;
            }
            else if (c.formula || (c.extra && !(parts & partFormulas))) setValue(p, c.value);
            else if (parts & partValues) { setValue(p, c.value); if (c.extra) { s_.grid.at(p).extra = c.extra; changed(p); } }
        }
    }
    if (parts & partFormats) {
        std::map<std::int32_t, std::int32_t> sheets, fonts, formats;                 // the other document's identifiers
        auto font = [&](std::int32_t i) { auto [e, isNew] = fonts.try_emplace(i, 0); if (isNew) { auto n = k.fonts.find(i); e->second = n == k.fonts.end() ? 1 : fontId(n->second); } return e->second; };
        auto format = [&](std::int32_t i) { auto [e, isNew] = formats.try_emplace(i, 0); if (isNew) { auto n = k.formats.find(i); e->second = n == k.formats.end() ? 0 : formatId(n->second); } return e->second; };
        auto map = [&](Style s) { if (s.has(prop::font)) s.set(prop::font, font(s.get(prop::font))); for (std::int32_t p : {prop::formatAlpha, prop::formatNum, prop::formatBool}) if (s.has(p)) s.set(p, format(s.get(p))); return s; };
        for (const StyleSheet& s : k.sheets) {
            if (s.builtIn) { sheets[s.id] = s.id; continue; }
            auto i = std::find_if(s_.sheets.begin(), s_.sheets.end(), [&](const StyleSheet& t) { return sameName(t.name, s.name); });
            if (i == s_.sheets.end()) { StyleSheet n = s; n.id = s_.nextSheet++; n.style = map(n.style); if (n.style.has(prop::basedOn) && !styleSheet(n.style.get(prop::basedOn))) n.style.clear(prop::basedOn); s_.sheets.push_back(n); sheets[s.id] = n.id; }
            else sheets[s.id] = i->id;
        }
        clearStyle(to);
        for (const auto& [q, raw] : k.styles) {
            Pos p{at.col + q.col - 1, at.row + q.row - 1};
            if (!valid(p)) continue;
            Style s = map(raw);
            if (s.has(prop::basedOn)) { auto i = sheets.find(s.get(prop::basedOn)); if (i == sheets.end()) s.clear(prop::basedOn); else s.set(prop::basedOn, i->second); }
            s_.grid.at(p).style = styleIndex(s);
        }
        for (const auto& [i, d] : k.columnDims) if (at.col + i - 1 <= s_.columns) changeDims(false, at.col + i - 1, at.col + i - 1, [&](Dimension& x) { x.size = d.size; });
        for (const auto& [i, d] : k.rowDims) if (at.row + i - 1 <= s_.rows) changeDims(true, at.row + i - 1, at.row + i - 1, [&](Dimension& x) { x.size = d.size; });
    }
    if (parts & partBorders) {
        clearBorders(to);
        for (const auto& [q, b] : k.borders) {
            Pos p{at.col + q.col - 1, at.row + q.row - 1};
            BorderFrame f;
            if (p.col >= 1 && p.row >= 1 && valid(p)) { f.e[2] = b.right.style ? b.right : Edge{}; f.e[3] = b.bottom.style ? b.bottom : Edge{}; setBorders({p.col, p.row, p.col, p.row}, f); }
            else if (p.row >= 1 && p.row <= s_.rows && b.right.style) { f.e[0] = b.right; setBorders({1, p.row, 1, p.row}, f); }
            else if (p.col >= 1 && p.col <= s_.columns && b.bottom.style) { f.e[1] = b.bottom; setBorders({p.col, 1, p.col, 1}, f); }
        }
    }
    modified = true;
    ++version_;
    return Err::ok;
}
Err Document::move(const Range& from, Pos to) {
    std::int32_t dc = to.col - from.left, dr = to.row - from.top;
    Range target{from.left + dc, from.top + dr, from.right + dc, from.bottom + dr};
    if (!valid(from) || !valid(target)) return Err::range;
    if (guardStructure(from) != Err::ok || guardStructure(target) != Err::ok) return Err::linkedArea;
    if (!dc && !dr) return Err::ok;
    Clip k = copy(from);                                                              // for the styles; borders stay
    auto cells = s_.grid.take(from);
    for (auto& [p, c] : cells) if (c.border >= 0) { Cell b; b.border = c.border; s_.grid.set(p, b); }
    clearStyle(from);
    s_.grid.change(target, [](Pos, Cell& c) { std::int32_t b = c.border; c = {}; c.border = b; });
    clearStyle(target);
    for (auto& [p, c] : cells) { Cell& d = s_.grid.at({p.col + dc, p.row + dr}); std::int32_t b = d.border; d = std::move(c); d.border = b; d.style = -1; s_.grid.settle({p.col + dc, p.row + dr}); }
    for (const auto& [q, s] : k.styles) s_.grid.at({to.col + q.col - 1, to.row + q.row - 1}).style = styleIndex(s);
    std::vector<std::pair<Pos, FormulaPtr>> formulas;
    s_.grid.each(all(), [&](Pos p, const Cell& c) { if (c.formula) if (FormulaPtr f = relocated(c.formula, from, dc, dr); f != c.formula) formulas.push_back({p, f}); });
    for (auto& [p, f] : formulas) s_.grid.at(p).formula = f;
    std::erase_if(s_.names, [&](const NamedRange& n) { return target.contains(n.range) && !from.contains(n.range); });
    for (NamedRange& n : s_.names) if (from.contains(n.range)) n.range = {n.range.left + dc, n.range.top + dr, n.range.right + dc, n.range.bottom + dr};
    modified = true;
    structureChanged();
    return Err::ok;
}
Err Document::fill(const Range& r, bool down) {
    if (!valid(r)) return Err::range;
    if (guardStructure(r) != Err::ok) return Err::linkedArea;
    Range first = down ? Range{r.left, r.top, r.right, r.top} : Range{r.left, r.top, r.left, r.bottom};
    std::int32_t n = down ? r.bottom - r.top : r.right - r.left;
    if (std::int64_t(n) * (down ? r.right - r.left + 1 : r.bottom - r.top + 1) > 2000000) return Err::tooManyCells;
    Clip k = copy(first);
    for (std::int32_t i = 1; i <= n; ++i) if (Err e = paste(k, down ? Pos{r.left, r.top + i} : Pos{r.left + i, r.top}, partValues | partFormulas | partFormats); e != Err::ok) return e;
    return Err::ok;
}

// ---- sort ---------------------------------------------------------------------------------------------------------------------------------------

Err Document::sort(const Range& r, bool byColumns, const std::vector<SortKey>& keys) {
    if (!valid(r)) return Err::range;
    if (keys.empty()) return Err::sort;
    if (guardStructure(r) != Err::ok) return Err::linkedArea;
    for (const SortKey& k : keys) if (byColumns ? k.index < r.left || k.index > r.right : k.index < r.top || k.index > r.bottom) return byColumns ? Err::column : Err::row;
    bool linked = false;
    s_.grid.each(r, [&](Pos, const Cell& c) { linked |= c.extra && c.extra->link.kind != Link::Kind::none; });
    if (linked) return Err::cellLinked;
    Range u = s_.grid.used(true);
    std::int32_t from = byColumns ? r.top : r.left, to = std::min(byColumns ? r.bottom : r.right, u.left ? (byColumns ? u.bottom : u.right) : 0), n = to - from + 1;
    if (n < 2) return Err::ok;
    // Blank cells go last whatever the order is, then numbers and dates, texts, booleans, errors.
    auto rank = [](const Value& v) { switch (v.kind) { case Value::Kind::none: return 9; case Value::Kind::text: return 1; case Value::Kind::boolean: return 2; case Value::Kind::error: return 3; case Value::Kind::picture: return 4; default: return 0; } };
    std::vector<std::vector<Value>> v(keys.size(), std::vector<Value>(std::size_t(n)));
    std::vector<std::vector<std::string>> t(keys.size(), std::vector<std::string>(std::size_t(n)));
    for (std::size_t k = 0; k < keys.size(); ++k) for (std::int32_t i = 0; i < n; ++i) { Value x = value(byColumns ? Pos{keys[k].index, from + i} : Pos{from + i, keys[k].index}); if (x.kind == Value::Kind::text) t[k][std::size_t(i)] = lower(x.text()); v[k][std::size_t(i)] = std::move(x); }
    std::vector<std::int32_t> order(std::size_t(n), 0);
    for (std::int32_t i = 0; i < n; ++i) order[std::size_t(i)] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::int32_t a, std::int32_t b) {
        for (std::size_t k = 0; k < keys.size(); ++k) {
            const Value &x = v[k][std::size_t(a)], &y = v[k][std::size_t(b)];
            int p = rank(x), q = rank(y), c = 0;
            if (p == 9 || q == 9) { if (p != q) return q == 9; continue; }
            if (p != q) c = p < q ? -1 : 1;
            else if (p == 1) { int d = t[k][std::size_t(a)].compare(t[k][std::size_t(b)]); c = d < 0 ? -1 : d > 0; }
            else { double m = toSerial(x), o = toSerial(y); c = m < o ? -1 : m > o; }
            if (c) return keys[k].ascending ? c < 0 : c > 0;
        }
        return false;
    });
    Range moving = byColumns ? Range{r.left, from, r.right, to} : Range{from, r.top, to, r.bottom};
    std::vector<std::int32_t> place(std::size_t(n), 0);
    for (std::int32_t i = 0; i < n; ++i) place[std::size_t(order[std::size_t(i)])] = i;
    auto cells = s_.grid.take(moving);
    for (auto& [p, c] : cells) {
        std::int32_t i = (byColumns ? p.row : p.col) - from, d = place[std::size_t(i)] - i;
        Pos q = byColumns ? Pos{p.col, p.row + d} : Pos{p.col + d, p.row};
        std::int32_t border = c.border;                                                // borders belong to the place
        c.border = -1;
        if (c.formula && d) c.formula = std::make_shared<const Formula>(moved(*c.formula, byColumns ? 0 : d, byColumns ? d : 0, s_.columns, s_.rows));
        Cell& e = s_.grid.at(q);
        std::int32_t keep = e.border;
        e = std::move(c);
        e.border = keep;
        s_.grid.settle(q);
        if (border >= 0) s_.grid.at(p).border = border;
    }
    for (NamedRange& m : s_.names) if (moving.contains(m.range) && m.range.single()) { std::int32_t& i = byColumns ? m.range.top : m.range.left; i = from + place[std::size_t(i - from)]; (byColumns ? m.range.bottom : m.range.right) = i; }
    modified = true;
    structureChanged();
    return Err::ok;
}
void Document::freezeReferences() {
    if (s_.dynamic.active()) {
        std::vector<std::pair<Pos, Value>> v;
        Range d = s_.dynamic.range();
        for (std::int32_t y = 1; y <= std::min(d.bottom, s_.dynamic.rows); ++y) for (std::int32_t x = 1; x <= d.right; ++x) v.push_back({{x, y}, value({x, y})});
        s_.dynamic = {};
        for (auto& [p, x] : v) if (!x.empty()) s_.grid.at(p).value = x;
    }
    std::vector<Pos> list;
    s_.grid.each(all(), [&](Pos p, const Cell& c) { if (c.formula || (c.extra && c.extra->link.kind != Link::Kind::none)) list.push_back(p); });
    for (Pos p : list) settle(p);
    for (Pos p : list) { Cell& c = s_.grid.at(p); c.formula = nullptr; if (c.extra) { Extra e = *c.extra; e.link = {}; c.extra = e == Extra{} ? nullptr : std::make_shared<const Extra>(e); } s_.grid.settle(p); }
    for (FloatingPicture& p : s_.pictures) { p.expression.clear(); p.table = p.field = 0; }
    modified = true;
    structureChanged();
}

// ---- undo -----------------------------------------------------------------------------------------------------------------------------------------------

void Document::begin(const std::string& label) {
    redo_.clear();
    if (!allowUndo) undo_.clear();
    undo_.push_back({s_, label, false, modified, {}, {}});
    if (undo_.size() > undoLevels) undo_.erase(undo_.begin());
}
void Document::beginProgram() {
    if (!allowUndo || undo_.empty() || undo_.back().program) return;                   // a method that builds a sheet leaves nothing to undo
    redo_.clear();
    undo_.push_back({s_, "", true, modified, {}, {}});
    if (undo_.size() > undoLevels) undo_.erase(undo_.begin());
}
void Document::abandon() { if (!undo_.empty() && !undo_.back().program) undo_.pop_back(); }
std::vector<OutsideWrite> Document::rollback() {
    if (undo_.empty() || undo_.back().program || undo_.back().replaced) return {};
    Step k = std::move(undo_.back());
    undo_.pop_back();
    s_ = std::move(k.sheet);
    modified = k.modified;
    replaced();
    return std::move(k.writes);
}
bool Document::undo() {
    if (!canUndo() || undo_.back().replaced) return false;
    Step k = std::move(undo_.back());
    undo_.pop_back();
    redo_.push_back({std::move(s_), k.label, k.program, modified, std::move(k.writes), {}});
    s_ = std::move(k.sheet);
    modified = k.modified;
    replaced();
    return true;
}
bool Document::redo() {
    if (!canRedo() || redo_.back().replaced) return false;
    Step k = std::move(redo_.back());
    redo_.pop_back();
    undo_.push_back({std::move(s_), k.label, k.program, modified, std::move(k.writes), {}});
    s_ = std::move(k.sheet);
    modified = k.modified;
    replaced();
    return true;
}
void Document::wrote(OutsideWrite w) { if (keepsSteps()) undo_.back().writes.push_back(std::move(w)); }
static const std::vector<OutsideWrite> kNoWrites;
const std::vector<OutsideWrite>& Document::undoWrites() const { return undo_.empty() ? kNoWrites : undo_.back().writes; }
const std::vector<OutsideWrite>& Document::redoWrites() const { return redo_.empty() ? kNoWrites : redo_.back().writes; }
void Document::arraysMoved(const std::vector<std::string>& names) {
    for (auto* list : {&undo_, &redo_}) for (Step& k : *list) for (OutsideWrite& w : k.writes)
        if (w.kind == OutsideWrite::Kind::item && std::any_of(names.begin(), names.end(), [&](const std::string& n) { return sameName(n, w.name); })) w.lost = true;
}
void Document::replaces(Document& old, const std::string& label, std::shared_ptr<void> keeper) {
    undo_ = std::move(old.undo_);
    old.clearUndo();
    redo_.clear();
    undo_.push_back({{}, label, false, false, {}, std::move(keeper)});
    if (undo_.size() > undoLevels) undo_.erase(undo_.begin());
}
std::shared_ptr<void> Document::replacement(bool redo) const { const auto& list = redo ? redo_ : undo_; return !allowUndo || list.empty() ? nullptr : list.back().replaced; }
void Document::takeSteps(Document& from, bool redo, std::shared_ptr<void> keeper) {
    undo_ = std::move(from.undo_);
    redo_ = std::move(from.redo_);
    from.clearUndo();
    auto& source = redo ? redo_ : undo_;
    Step k = std::move(source.back());
    source.pop_back();
    k.replaced = std::move(keeper);
    (redo ? undo_ : redo_).push_back(std::move(k));
}
void Document::saved() {
    modified = false;
    // Every other state of this document differs from the file now. Beyond New and Open is another document.
    for (auto* list : {&undo_, &redo_}) for (auto i = list->rbegin(); i != list->rend() && !i->replaced; ++i) i->modified = true;
}

}  // namespace pv
