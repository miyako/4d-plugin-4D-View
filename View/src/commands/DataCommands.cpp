// Arrays, fields, dynamic columns, reports, find, sort and the clipboard commands.
#include "Internal.h"

namespace pv {
using namespace detail;

Err addDynamicFields(Host& host, const AreaPtr& area, Dynamic d, bool append) {
    if (d.columns.empty()) return Err::noLinkedColumn;
    for (const DynamicColumn& c : d.columns) {
        if (c.kind == DynamicColumn::Kind::array) { if (host.arraySize(c.variable) < 0) return Err::arrayName; continue; }
        if (c.kind == DynamicColumn::Kind::calculated) { if (c.method.empty()) return Err::noMethod; if (c.type < 0) return Err::calculatedType; continue; }
        if (auto f = host.fieldInfo({c.table, c.field}); !f) return f.error;
    }
    if (d.columns[0].kind != DynamicColumn::Kind::array && (d.master < 1 || d.master > host.tableCount())) return Err::linkedMaster;
    {
        std::lock_guard g(area->mutex);
        const Dynamic& old = area->document.sheet().dynamic;
        bool arrays = d.columns[0].kind == DynamicColumn::Kind::array;
        if (append && old.active() && (old.columns[0].kind == DynamicColumn::Kind::array) == arrays) {
            if (!arrays && old.master != d.master) return Err::linkedMaster;
            std::vector<DynamicColumn> all = old.columns;
            all.insert(all.end(), d.columns.begin(), d.columns.end());
            d.columns = std::move(all);
        }
        if (std::int32_t(d.columns.size()) > area->document.sheet().columns) return Err::outOfRange;
    }
    if (d.columns[0].kind == DynamicColumn::Kind::array) {
        std::int32_t n = host.arraySize(d.columns[0].variable);
        for (const DynamicColumn& c : d.columns) if (host.arraySize(c.variable) != n) return Err::linkedCounts;
        d.rows = n;
    } else d.rows = std::max(0, host.selectionSize(d.master));
    std::lock_guard g(area->mutex);
    Document& doc = area->document;
    if (d.rows > doc.sheet().rows) { if (d.rows > kMaxRows) return Err::tooManyCells; doc.resize(doc.sheet().columns, d.rows); }
    doc.beginProgram();
    doc.setDynamic(std::move(d));
    doc.modified = true;
    area->fitDocument();
    return Err::ok;
}

namespace {
struct Column { Pos at; bool text = false; FieldRef field; };
// Values of a selection into cells: one run for each field, down or to the right.
Err pour(Host& host, const AreaPtr& area, bool down, std::int32_t master, const std::vector<Column>& list) {
    if (master < 1 || master > host.tableCount()) return Err::table;
    std::vector<FieldRef> fields;
    for (const Column& c : list) { if (auto f = host.fieldInfo(c.field); !f) return f.error; fields.push_back(c.field); }
    std::int32_t n = std::max(0, host.selectionSize(master));
    if (!n) return Err::ok;
    {
        std::lock_guard g(area->mutex);
        const Sheet& s = area->document.sheet();
        for (const Column& c : list) {
            if (!area->document.valid(c.at)) return Err::range;
            if (n > (down ? s.rows - c.at.row : s.columns - c.at.col) + 1) return Err::outOfRange;           // nothing is cut off silently
            if (s.dynamic.active() && s.dynamic.range().meets(down ? Range{c.at.col, c.at.row, c.at.col, c.at.row + n - 1} : Range{c.at.col, c.at.row, c.at.col + n - 1, c.at.row})) return Err::linkedArea;
        }
    }
    auto v = host.readSelection(master, fields, 1, n);
    if (!v) return v.error;
    std::lock_guard g(area->mutex);
    for (std::size_t k = 0; k < list.size() && k < v.value.size(); ++k) {
        Pos p = list[k].at;
        for (Value& x : v.value[k]) {
            if (list[k].text && x.kind != Value::Kind::picture && !x.empty()) x = Value::ofText(textOf(x));
            if (x.kind == Value::Kind::date && x.number == kNullDate) x = {};
            if (Err e = area->document.setValue(p, std::move(x)); e != Err::ok) return e;
            ++(down ? p.row : p.col);
        }
    }
    return Err::ok;
}
}  // namespace
Err importFields(Host& host, const AreaPtr& area, Pos at, bool down, bool text, std::int32_t master, const std::vector<FieldRef>& fields) {
    std::vector<Column> list;
    for (const FieldRef& f : fields) { list.push_back({at, text, f}); ++(down ? at.col : at.row); }
    return pour(host, area, down, master, list);
}

Err makeReport(Host& host, const AreaPtr& area, const Report& r) {
    if (r.master < 1 || r.master > host.tableCount()) return Err::table;
    if (r.fields.empty() || r.fields.size() != r.operators.size()) return Err::arrayCounts;
    std::vector<FieldRef> fields{r.breakField};
    fields.insert(fields.end(), r.fields.begin(), r.fields.end());
    for (const FieldRef& f : fields) if (auto i = host.fieldInfo(f); !i) return i.error;
    for (std::int32_t o : r.operators) if (o < -1 || o > 4) return Err::outOfRange;
    if (r.detail < 0 || r.detail > 2) return Err::outOfRange;
    std::int32_t n = std::max(0, host.selectionSize(r.master));
    if (!n) return Err::ok;
    auto read = host.readSelection(r.master, fields, 1, n);
    if (!read) return read.error;
    const auto& v = read.value;
    if (v.size() < fields.size()) return Err::noSelection;
    auto at = [&](std::size_t f, std::int32_t i) -> Value { Value x = std::size_t(i) < v[f].size() ? v[f][std::size_t(i)] : Value{}; if (x.kind == Value::Kind::date && x.number == kNullDate) x = {}; return x; };
    std::size_t lead = r.detail == 0 && r.title.empty() ? 0 : 1;
    std::vector<std::vector<Value>> lines;
    for (std::int32_t from = 0; from < n;) {
        Value key = at(0, from);
        std::int32_t to = from;
        while (to < n && at(0, to) == key) ++to;
        if (r.detail) for (std::int32_t i = from; i < to; ++i) {
            std::vector<Value> line{r.detail == 1 || i == from ? key : Value{}};
            for (std::size_t f = 1; f < fields.size(); ++f) line.push_back(at(f, i));
            lines.push_back(std::move(line));
        }
        std::vector<Value> line;
        if (lead) { std::string t; for (char c : r.title) { if (c == '#') t += textOf(key); else t += c; } line.push_back(t.empty() ? Value{} : Value::ofText(t)); }
        for (std::size_t f = 1; f < fields.size(); ++f) {
            std::int32_t op = r.operators[f - 1];
            if (op == -1) { line.push_back({}); continue; }
            if (op == 4) { line.push_back(Value::of(to - from)); continue; }
            double sum = 0, count = 0;
            Value best;
            for (std::int32_t i = from; i < to; ++i) {
                Value x = at(f, i);
                if (x.empty() || x.kind == Value::Kind::text || x.kind == Value::Kind::picture) { if (op < 2 || x.kind != Value::Kind::text) continue; if (best.empty() || (op == 2 ? lower(x.text()) < lower(best.text()) : lower(x.text()) > lower(best.text()))) best = x; continue; }
                sum += x.number;
                ++count;
                if (best.empty() || (op == 2 ? x.number < best.number : x.number > best.number)) best = x;
            }
            if (op >= 2) line.push_back(best);
            else { Value t = best; t.number = op == 1 ? (count ? sum / count : 0) : sum; line.push_back(count && best.kind != Value::Kind::date && best.kind != Value::Kind::boolean ? t : count ? Value::of(t.number) : Value{}); }
        }
        lines.push_back(std::move(line));
        from = to;
    }
    std::lock_guard g(area->mutex);
    Document& d = area->document;
    std::int32_t h = std::int32_t(lines.size()), w = std::int32_t(fields.size() - 1 + lead);
    Range to{r.at.col, r.at.row, r.at.col + w - 1, r.at.row + h - 1};
    if (!d.valid(r.at)) return Err::range;
    if (!d.valid(to)) return Err::outOfRange;
    if (d.sheet().dynamic.active() && d.sheet().dynamic.range().meets(to)) return Err::linkedArea;
    if (Err e = r.insert ? d.insert(true, r.at.row, h) : d.clear(to, partValues | partFormulas); e != Err::ok) return e;
    for (std::size_t y = 0; y < lines.size(); ++y) for (std::size_t x = 0; x < lines[y].size(); ++x) if (!lines[y][x].empty()) d.setValue({r.at.col + std::int32_t(x), r.at.row + std::int32_t(y)}, lines[y][x]);
    return Err::ok;
}

namespace detail {
namespace {

void arrayToCells(Ctx& c) {
    c.open();
    bool down = c.on(1), original = c.on(4);
    Pos p = c.pos(2);
    const ArrayValue& a = c.array(5);
    require(a.type != ArrayValue::Type::pointer && a.type != ArrayValue::Type::other, Err::arrayType);
    std::int64_t n = std::int64_t(a.items.size());
    if (!n) return;
    require(n <= (down ? c.doc().sheet().rows - p.row : c.doc().sheet().columns - p.col) + 1, Err::outOfRange);
    const Dynamic& d = c.doc().sheet().dynamic;
    require(!d.active() || !d.range().meets(down ? Range{p.col, p.row, p.col, p.row + std::int32_t(n) - 1} : Range{p.col, p.row, p.col + std::int32_t(n) - 1, p.row}), Err::linkedArea);
    c.edit();
    for (Value v : a.items) {
        if (!original && v.kind != Value::Kind::picture) v = Value::ofText(textOf(v));
        if (v.kind == Value::Kind::date && v.number == kNullDate) v = {};
        check(c.doc().setValue(p, std::move(v)));
        ++(down ? p.row : p.col);
    }
}
void cellsToArray(Ctx& c) {
    c.open();
    bool down = c.on(1);
    Pos p = c.pos(2);
    ArrayValue a;
    a.type = c.array(4).type;
    require(a.type != ArrayValue::Type::pointer && a.type != ArrayValue::Type::other, Err::arrayType);
    std::int32_t n = c.i(5);
    require(n >= 0 && n <= (down ? c.doc().sheet().rows - p.row : c.doc().sheet().columns - p.col) + 1, Err::arrayCount);
    for (std::int32_t i = 0; i < n; ++i) { a.items.push_back(convert(c.value(p), a.type)); ++(down ? p.row : p.col); }
    c.out(4, {a});
}
void fieldToCells(Ctx& c) {
    c.open();
    bool down = c.on(1), text = c.on(4);
    Pos p = c.pos(2);
    c.edit();
    c.unlocked([&] { check(pour(c.host, c.area, down, c.i(5), {{p, text, {c.i(6), c.i(7)}}})); return 0; });
}
void fieldsToCells(Ctx& c) {
    c.open();
    bool down = c.on(1);
    auto x = c.numbers(2), y = c.numbers(3), t = c.numbers(4), tables = c.numbers(6), fields = c.numbers(7);
    require(x.size() == y.size() && x.size() == t.size() && x.size() == tables.size() && x.size() == fields.size(), Err::arrayCounts);
    std::vector<Column> list;
    for (std::size_t i = 0; i < x.size(); ++i) list.push_back({{x[i], y[i]}, t[i] != 0, {tables[i], fields[i]}});
    c.edit();
    c.unlocked([&] { check(pour(c.host, c.area, down, c.i(5), list)); return 0; });
}
void report(Ctx& c, std::vector<std::int32_t> breaks, const std::vector<std::int32_t>& operators, const std::vector<std::int32_t>& tables, const std::vector<std::int32_t>& fields) {
    Report r;
    r.at = c.pos(1);
    r.master = c.i(3);
    require(!breaks.empty(), Err::arrayCount);
    r.breakField = {c.i(4), breaks[0]};
    r.operators = operators;
    require(tables.size() == fields.size() && tables.size() == operators.size(), Err::arrayCounts);
    for (std::size_t i = 0; i < tables.size(); ++i) r.fields.push_back({tables[i], fields[i]});
    r.insert = c.on(9);
    r.detail = c.i(10);
    r.title = c.s(11);
    c.edit();
    c.unlocked([&] { check(makeReport(c.host, c.area, r)); return 0; });
}
void reportMany(Ctx& c) {
    c.open();
    // The manual declares the break field as an array and passes a number.
    std::vector<std::int32_t> b = std::holds_alternative<ArrayValue>(c.args[5].v) ? c.numbers(5) : std::vector<std::int32_t>{c.i(5)};
    report(c, b, c.numbers(6), c.numbers(7), c.numbers(8));
}
void reportOne(Ctx& c) { c.open(); report(c, {c.i(5)}, {c.i(6)}, {c.i(7)}, {c.i(8)}); }

void addArrays(Ctx& c) {
    c.open();
    Dynamic d;
    for (const std::string& n : c.texts(1)) if (!trim(n).empty()) { DynamicColumn k; k.variable = trim(n); d.columns.push_back(k); }
    c.unlocked([&] { check(addDynamicFields(c.host, c.area, d, true)); return 0; });
}
void addFields(Ctx& c) {
    c.open();
    auto tables = c.numbers(2), fields = c.numbers(3);
    auto methods = c.texts(4);
    require(tables.size() == fields.size() && tables.size() == methods.size(), Err::arrayCounts);
    Dynamic d;
    d.master = c.i(1);
    for (std::size_t i = 0; i < tables.size(); ++i) {
        DynamicColumn k;
        k.method = trim(methods[i]);
        k.kind = tables[i] == 0 ? DynamicColumn::Kind::calculated : DynamicColumn::Kind::field;
        if (tables[i] == 0) k.type = fields[i];
        else { k.table = tables[i]; k.field = fields[i]; }
        d.columns.push_back(k);
    }
    c.unlocked([&] { check(addDynamicFields(c.host, c.area, d, true)); return 0; });
}
void clearDynamic(Ctx& c) {
    c.open();
    Dynamic d = c.doc().sheet().dynamic;
    std::int32_t first = c.i(1), n = c.i(2);
    require(first >= 1 && first <= c.doc().sheet().columns, Err::column);
    require(n >= 1, Err::deleteCount);
    require(d.active() && first + n - 1 <= std::int32_t(d.columns.size()), Err::noLinkedColumn);
    d.columns.erase(d.columns.begin() + (first - 1), d.columns.begin() + (first - 1 + n));
    if (d.columns.empty()) d = {};
    c.edit().setDynamic(std::move(d));
    c.doc().modified = true;
}
void updateDynamic(Ctx& c) { c.open(); c.unlocked([&] { refreshLinks(c.host, c.area); return 0; }); }

// ---- find, replace, sort --------------------------------------------------------------------------------------------------

Area::Find criteria(Ctx& c, bool replace) {
    std::size_t k = replace ? 3 : 2;
    Area::Find f;
    f.text = c.s(1);
    if (replace) f.replacement = c.s(2);
    f.values = c.on(k);
    f.whole = c.on(k + 1);
    c.area->find = f;
    return f;
}
Pos start(Ctx& c, std::size_t k) { Pos p{c.i(k), c.i(k + 1)}; if (!p.col && !p.row) return {1, 1}; require(c.doc().valid(p), Err::range); return p; }
void one(Ctx& c, bool replace) {
    c.open();
    std::size_t k = replace ? 5 : 4;
    Area::Find f = criteria(c, replace);
    Pos p = start(c, k);
    if (replace) c.edit();
    c.unlocked([&] {
        for (p = findCell(c.host, c.area, f, p, false); replace && p.col; p = findCell(c.host, c.area, f, p, true)) if (Err e = replaceCell(c.host, c.area, f, p); e != Err::readOnly && e != Err::locked) { check(e); break; }
        return 0;
    });
    if (p.col) { c.area->setCurrent(p); c.area->reveal(p); }
    if (c.given(k) || c.args.size() > k) { c.out(int(k), {p.col}); c.out(int(k) + 1, {p.row}); }
}
void every(Ctx& c, bool replace) {
    c.open();
    Area::Find f = criteria(c, replace);
    if (replace) c.edit();
    std::vector<Pos> list;
    c.unlocked([&] {
        for (Pos p = findCell(c.host, c.area, f, {1, 1}, false); p.col; p = findCell(c.host, c.area, f, p, true)) {
            if (replace) { Err e = replaceCell(c.host, c.area, f, p); if (e == Err::readOnly || e == Err::locked) continue; check(e); }
            list.push_back(p);
            if (list.size() > 100000) fail(Err::tooManyCells);
        }
        return 0;
    });
    if (list.empty()) return;
    c.area->setCurrent(list[0]);
    if (c.area->get(area::selectMode)) {
        // Runs along the columns first: a column of hits is one range.
        std::sort(list.begin(), list.end(), [](Pos a, Pos b) { return a.col != b.col ? a.col < b.col : a.row < b.row; });
        Selection s;
        for (std::size_t i = 0; i < list.size();) { std::size_t j = i; while (j + 1 < list.size() && list[j + 1].col == list[i].col && list[j + 1].row == list[j].row + 1) ++j; s.add({list[i].col, list[i].row, list[i].col, list[j].row}); i = j + 1; }
        c.area->selection = s;
    }
    c.area->reveal(c.area->current);
}
void sort(Ctx& c, const std::vector<std::int32_t>& keys, const std::vector<std::int32_t>& order) {
    Range r = c.range(1);
    bool byColumns = c.on(5);
    require(keys.size() == order.size(), Err::arrayCounts);
    std::vector<Document::SortKey> v;
    for (std::size_t i = 0; i < keys.size(); ++i) { require(order[i] == 0 || order[i] == 1, Err::sort); v.push_back({keys[i], order[i] == 0}); }
    // Formulas that wait for 4D are answered before their values are compared.
    for (const auto& k : v) for (std::int32_t i = byColumns ? r.top : r.left, e = std::min(byColumns ? r.bottom : r.right, byColumns ? c.doc().used().bottom : c.doc().used().right); i <= e; ++i) c.value(byColumns ? Pos{std::clamp(k.index, 1, c.doc().sheet().columns), i} : Pos{i, std::clamp(k.index, 1, c.doc().sheet().rows)});
    check(c.edit().sort(r, byColumns, v));
}
void sortOne(Ctx& c) { c.open(); sort(c, {c.i(6)}, {c.i(7)}); }
void sortMany(Ctx& c) { c.open(); sort(c, c.numbers(6), c.numbers(7)); }
void sortBy(Ctx& c) {
    c.open();
    require(c.area->get(area::headersSort) != 0, Err::sort);
    c.column(1);
    c.edit();
    c.unlocked([&] { check(sortColumn(c.host, c.area, c.i(1), c.i(2))); return 0; });
}

// ---- clipboard ------------------------------------------------------------------------------------------------------------------

int parts(Ctx& c, std::size_t k) {
    int p = 0;
    for (int i = 0; i < 4; ++i) if (c.given(k + std::size_t(i)) && c.on(k + std::size_t(i))) p |= 1 << i;
    return p;
}
void clear(Ctx& c) { c.open(); int p = parts(c, 1); for (const Range& r : c.area->targets()) check(c.edit().clear(r, p)); }
// Steps of the user made by the shared functions are not wanted here.
template <class F> void program(Ctx& c, F fn) {
    c.edit();
    c.unlocked([&] { check(fn()); return 0; });
}
void cut(Ctx& c) { c.open(); int p = parts(c, 1); program(c, [&] { return copyCells(c.host, c.area, false); }); for (const Range& r : c.area->targets()) check(c.edit().clear(r, p)); }
void pasteClip(Ctx& c, const Clip& k, int p) {
    Range done;
    Pos at = c.area->current;
    check(c.edit().paste(k, at, p, &done));
}
void paste(Ctx& c) {
    c.open();
    int p = parts(c, 1);
    Clip k;
    Host::Clipboard b = c.unlocked([&] { return c.host.readClipboard(); });
    if (!b.cells.empty() && readClip(b.cells, k)) { trustClip(b.cells, k); pasteClip(c, k, p); return; }
    program(c, [&] { return pasteSpecial(c.host, c.area, p); });
}
void toBlob(Ctx& c) {
    c.open();
    c.result({selectionBlob(*c.area)});
}
void fromBlob(Ctx& c) {
    c.open();
    int p = parts(c, 2);
    Clip k;
    require(readClip(c.blob(1), k), c.blob(1).empty() ? Err::badFormatOfDocument : Err::notView);
    pasteClip(c, k, p);
}

}  // namespace

std::span<const Command> dataHandlers() {
    static const Command t[] = {
        {"PV ARRAY TO CELLS", arrayToCells}, {"PV CELLS TO ARRAY", cellsToArray}, {"PV FIELD TO CELLS", fieldToCells}, {"PV FIELDS LIST TO CELLS", fieldsToCells}, {"PV REPORT MANY", reportMany},
        {"PV REPORT ONE", reportOne}, {"PV ADD DYNAMIC ARRAYS", addArrays}, {"PV ADD DYNAMIC FIELDS", addFields}, {"PV CLEAR DYNAMIC COLUMNS", clearDynamic}, {"PV UPDATE DYNAMIC AREA", updateDynamic},
        {"PV FIND ONE", [](Ctx& c) { one(c, false); }}, {"PV FIND ALL", [](Ctx& c) { every(c, false); }}, {"PV REPLACE ONE", [](Ctx& c) { one(c, true); }}, {"PV REPLACE ALL", [](Ctx& c) { every(c, true); }},
        {"PV SORT ONE", sortOne}, {"PV SORT MANY", sortMany}, {"PV SORT COLUMN", sortBy}, {"PV SPECIAL CLEAR", clear}, {"PV SPECIAL PASTE", paste}, {"PV SPECIAL CUT", cut},
        {"PV Copy to blob", toBlob}, {"PV PASTE FROM BLOB", fromBlob},
    };
    return t;
}

}  // namespace detail
}  // namespace pv
