// Commands on cells: values, names, properties, controls, rows and columns, pictures, document information.
#include "Internal.h"
#include <cmath>

namespace pv::detail {
namespace {

// ---- properties and names -----------------------------------------------------------------------------------------------

void setCellProperty(Ctx& c) { c.open(); Pos p = c.pos(1); check(c.edit().setProperty({p.col, p.row, p.col, p.row}, c.i(3), c.i(4))); }
void setRangeProperty(Ctx& c) { c.open(); Range r = c.range(1); check(c.edit().setProperty(r, c.i(5), c.i(6))); }
bool readable(std::int32_t p) { return (p >= 0 && p < prop::count && p != 5) || p == prop::cellWidth || p == prop::cellHeight; }
void getCellProperty(Ctx& c) { c.open(); Pos p = c.pos(1); require(readable(c.i(3)), Err::property); c.result({c.doc().cellProperty(p, c.i(3))}); }
void getRangeProperty(Ctx& c) { c.open(); Range r = c.range(1); require(readable(c.i(5)), Err::property); c.result({c.doc().rangeProperty(r, c.i(5))}); }
void setName(Ctx& c) { c.open(); Pos p = c.pos(1); require(c.i(4) == 0 || c.i(4) == 1, Err::outOfRange); check(c.edit().setName(p, c.s(3), c.i(4) == 1)); }
void getName(Ctx& c) { c.open(); c.result({c.doc().nameAt(c.pos(1))}); }
void getNames(Ctx& c) {
    c.open();
    std::vector<std::int32_t> x, y;
    std::vector<std::string> n;
    for (const NamedRange& r : c.doc().sheet().names) { x.push_back(r.range.left); y.push_back(r.range.top); n.push_back(r.name); }
    c.outList(1, x); c.outList(2, y); c.outList(3, n);
}

// ---- values ------------------------------------------------------------------------------------------------------------------

void set(Ctx& c, Value v) { Pos p = c.pos(1); c.edit(); assign(c.host, c.area, c.lock, p, std::move(v)); }
void getType(Ctx& c) { c.open(); Pos p = c.pos(1); c.result({c.value(p).typeCode()}); }
FormulaPtr formulaOf(Ctx& c, std::string text) {
    text = trim(text);
    if (!text.empty() && text[0] == '=') text.erase(0, 1);
    auto f = parseFormula(text, Dialect::view, c.doc().sheet().columns, c.doc().sheet().rows);
    require(f.has_value(), Err::formula);
    return std::make_shared<const Formula>(std::move(*f));
}
void setFormula(Ctx& c) { c.open(); Pos p = c.pos(1); if (trim(c.s(3)).empty()) { set(c, {}); return; } auto f = formulaOf(c, c.s(3)); check(c.edit().setFormula(p, f)); }
void getFormula(Ctx& c) { c.open(); std::string f = c.doc().formulaText(c.pos(1)); c.result({f.empty() ? f : "=" + f}); }
void setString(Ctx& c) {
    c.open();
    std::string s = c.s(3);
    if (s.size() > 1 && s[0] == '=') { Pos p = c.pos(1); auto f = formulaOf(c, s); check(c.edit().setFormula(p, f)); return; }
    set(c, Value::ofText(s));
}
void setText(Ctx& c) { c.open(); set(c, Value::ofText(c.s(3))); }
void getText(Ctx& c) { c.open(); Value v = c.value(c.pos(1)); c.result({v.kind == Value::Kind::text ? v.text() : v.isError() ? std::string(errorText(v.error)) : std::string()}); }
void setNumber(Ctx& c) { c.open(); set(c, Value::of(c.d(3))); }
void getNumber(Ctx& c) { c.open(); Value v = c.value(c.pos(1)); c.result({v.kind == Value::Kind::number ? v.number : 0.0}); }
Value dateValue(const Value& v) { return v.number == kNullDate ? Value{} : Value::ofDate(v.number); }          // !00-00-00! empties the cell
void setDate(Ctx& c) { c.open(); set(c, dateValue(c.v(3))); }
void getDate(Ctx& c) { c.open(); Value v = c.value(c.pos(1)); c.result({Value::ofDate(v.kind == Value::Kind::date ? v.number : v.kind == Value::Kind::dateTime ? std::floor(v.number / 86400) : kNullDate)}); }
void setTime(Ctx& c) { c.open(); set(c, Value::ofTime(c.v(3).number)); }
double timeOf(const Value& v) { return v.kind == Value::Kind::time ? v.number : v.kind == Value::Kind::dateTime ? v.number - std::floor(v.number / 86400) * 86400 : 0; }
void getTime(Ctx& c) { c.open(); c.result({Value::ofTime(timeOf(c.value(c.pos(1))))}); }
void setDateTime(Ctx& c) { c.open(); Value d = c.v(3); set(c, d.number == kNullDate ? Value::ofTime(c.v(4).number) : Value::ofDateTime(d.number * 86400 + c.v(4).number)); }
void getDateTime(Ctx& c) {
    c.open();
    Value v = c.value(c.pos(1));
    c.out(3, {Value::ofDate(v.kind == Value::Kind::date ? v.number : v.kind == Value::Kind::dateTime ? std::floor(v.number / 86400) : kNullDate)});
    c.out(4, {Value::ofTime(timeOf(v))});
}
void setBoolean(Ctx& c) { c.open(); set(c, Value::ofBool(c.on(3))); }
void getBoolean(Ctx& c) {
    c.open();
    Pos p = c.pos(1);
    Value v = c.value(p);
    const Cell* k = c.doc().cell(p);
    bool control = k && k->extra && k->extra->control.type;                           // the variable of a check box is a number
    c.result({std::int32_t((v.kind == Value::Kind::boolean || (control && v.kind == Value::Kind::number)) && v.number != 0)});
}
void setPicture(Ctx& c) { c.open(); Value v = c.v(3); require(v.picture() != nullptr, Err::emptyPicture); set(c, v); }
void getPicture(Ctx& c) { c.open(); Value v = c.value(c.pos(1)); c.result({Value::ofPicture(v.picture())}); }

// ---- links and controls ----------------------------------------------------------------------------------------------------------

void setVariable(Ctx& c) {
    c.open();
    Pos p = c.pos(1);
    std::string n = trim(c.s(3));
    require(!n.empty(), Err::outOfRange);
    Result<Value> v = c.unlocked([&] { return c.host.readVariable(n); });
    require(bool(v), v.error);
    Link l;
    l.kind = Link::Kind::variable;
    l.variable = n;
    check(c.edit().setLink(p, l));
    c.doc().setLinkedValue(p, v.value);
}
const Link* linkAt(Ctx& c) { const Cell* k = c.doc().cell(c.pos(1)); return k && k->extra ? &k->extra->link : nullptr; }
void getVariable(Ctx& c) { c.open(); const Link* l = linkAt(c); c.result({l && l->kind == Link::Kind::variable ? l->variable : std::string()}); }
void setField(Ctx& c) {
    c.open();
    Pos p = c.pos(1);
    FieldRef f{c.i(3), c.i(4)};
    auto [e, v] = c.unlocked([&] { auto k = c.host.fieldInfo(f); return std::pair{k.error, c.host.readField(f)}; });
    check(e);
    require(v || v.error == Err::noRecord, v.error);
    Link l;
    l.kind = Link::Kind::field;
    l.table = f.table;
    l.field = f.field;
    check(c.edit().setLink(p, l));
    if (v) c.doc().setLinkedValue(p, v.value);
}
void getField(Ctx& c) { c.open(); const Link* l = linkAt(c); bool f = l && l->kind == Link::Kind::field; c.out(3, {f ? l->table : 0}); c.out(4, {f ? l->field : 0}); }
void setControl(Ctx& c) {
    c.open();
    Pos p = c.pos(1);
    require(c.i(3) >= 0 && c.i(3) <= 5, Err::outOfRange);                           // 0 takes the control away
    Control k{c.i(3), trim(c.s(4)), trim(c.s(5)), c.s(6)};
    check(c.edit().setControl(p, k));
    if (k.type && !k.variable.empty()) { Value v = c.unlocked([&] { return controlValue(c.host, k); }); c.doc().setLinkedValue(p, v); }
}
void getControl(Ctx& c) {
    c.open();
    const Cell* k = c.doc().cell(c.pos(1));
    Control t = k && k->extra ? k->extra->control : Control{};
    c.out(3, {t.type}); c.out(4, {t.variable}); c.out(5, {t.method}); c.out(6, {t.title});
}

// ---- rows and columns ---------------------------------------------------------------------------------------------------------------

template <bool Rows> void insert(Ctx& c) { c.open(); require(c.i(2) >= 1, Err::insertCount); check(c.edit().insert(Rows, Rows ? c.row(1) : c.column(1), c.i(2))); }
template <bool Rows> void remove(Ctx& c) { c.open(); require(c.i(2) >= 1, Err::deleteCount); check(c.edit().remove(Rows, Rows ? c.row(1) : c.column(1), c.i(2))); }
Range run(Ctx& c, bool down, Err e) {
    Pos p = c.pos(1);
    std::int32_t n = c.i(3), most = down ? c.doc().sheet().rows - p.row + 1 : c.doc().sheet().columns - p.col + 1;
    require(n >= 1 && n <= most, e);
    return down ? Range{p.col, p.row, p.col, p.row + n - 1} : Range{p.col, p.row, p.col + n - 1, p.row};
}
void insertCells(Ctx& c) { c.open(); require(c.i(4) == 0 || c.i(4) == 1, Err::direction); Range r = run(c, c.i(4) == 1, Err::insertCount); check(c.edit().insertCells(r, c.i(4) == 1)); }
void deleteCells(Ctx& c) { c.open(); require(c.i(4) == 2 || c.i(4) == 3, Err::direction); Range r = run(c, c.i(4) == 3, Err::deleteCount); check(c.edit().deleteCells(r, c.i(4) == 3)); }
template <bool Rows> void setSize(Ctx& c) {
    c.open();
    std::int32_t a = c.i(1), b = c.i(2), v = c.i(3), most = Rows ? c.doc().sheet().rows : c.doc().sheet().columns;
    require(v >= 0 && v <= 32767, Rows ? Err::rowHeight : Err::columnWidth);
    if (a > b) std::swap(a, b);
    if (a == 0 && b == 0) {
        require(v > 0, Rows ? Err::rowHeight : Err::columnWidth);
        Sheet& s = c.edit().edit();
        (Rows ? s.defaultHeight : s.defaultWidth) = v;
        c.doc().setSize(Rows, 1, most, -1);
        return;
    }
    require(a >= 1 && b <= most, Rows ? Err::row : Err::column);
    c.edit().setSize(Rows, a, b, v);
}
void columnWidth(Ctx& c) { c.open(); c.result({c.doc().columnWidth(c.column(1))}); }
void rowHeight(Ctx& c) { c.open(); c.result({c.doc().rowHeight(c.row(1))}); }
template <bool Rows> void setHeader(Ctx& c) { c.open(); std::int32_t k = Rows ? c.row(1) : c.column(1); std::string t = c.s(2); c.edit().changeDims(Rows, k, k, [&](Dimension& d) { d.header = t; }); }
void getColumnHeader(Ctx& c) { c.open(); std::int32_t k = c.column(1); std::string h = c.doc().sheet().columnDims.at(k).header; c.out(2, {h.empty() ? columnName(k) : h}); }
void getRowHeader(Ctx& c) { c.open(); std::int32_t k = c.row(1); std::string h = c.doc().sheet().rowDims.at(k).header; c.result({h.empty() ? std::to_string(k) : h}); }

// ---- document ----------------------------------------------------------------------------------------------------------------------------

void setDocumentProperty(Ctx& c) {
    c.open();
    Document& d = c.doc();
    std::int32_t p = c.i(1), v = c.i(2);
    switch (p) {
        case 0: check(c.edit().resize(v, d.sheet().rows)); c.area->fitDocument(); break;
        case 1: check(c.edit().resize(d.sheet().columns, v)); c.area->fitDocument(); break;
        case 2: fail(Err::readOnly);
        case 3: d.forbidden = c.on(2); if (!d.forbidden) d.foreign = false; d.recalculate(true); break;
        case 4: if (c.on(2)) d.modified = true; else d.saved(); break;
        default: fail(Err::property);
    }
}
void getDocumentProperty(Ctx& c) {
    c.open();
    const Document& d = c.doc();
    switch (c.i(1)) {
        case 0: c.result({d.sheet().columns}); break;
        case 1: c.result({d.sheet().rows}); break;
        case 2: c.result({std::int32_t(d.sheet().pictures.size())}); break;
        case 3: c.result({std::int32_t(d.forbidden)}); break;
        case 4: c.result({std::int32_t(d.modified)}); break;
        default: fail(Err::property);
    }
}
void setInfo(Ctx& c) { c.open(); Information& i = c.edit().edit().info; i.title = c.s(1); i.subject = c.s(2); i.author = c.s(3); i.company = c.s(4); i.comment = c.s(5); }
void getInfo(Ctx& c) {
    c.open();
    const Information& i = c.doc().sheet().info;
    c.out(1, {i.title}); c.out(2, {i.subject}); c.out(3, {i.author}); c.out(4, {i.company}); c.out(5, {i.comment});
    int k = 6;
    for (double t : {i.created, i.modified}) { double d = std::floor(t / 86400); c.out(k++, {Value::ofDate(d)}); c.out(k++, {Value::ofTime(std::floor(t - d * 86400))}); }
}

// ---- pictures over the cells ------------------------------------------------------------------------------------------------------------------

const FloatingPicture& pictureAt(Ctx& c) { std::int32_t n = c.i(1); require(n >= 1 && n <= std::int32_t(c.doc().sheet().pictures.size()), Err::picture); return c.doc().sheet().pictures[std::size_t(n - 1)]; }
void addPicture(Ctx& c) {
    c.open();
    require(c.doc().sheet().pictures.size() < 10000, Err::memory);
    FloatingPicture p;
    p.expression = trim(c.s(2));
    p.table = c.i(3);
    p.field = c.i(4);
    if (p.table || p.field) {
        p.expression.clear();
        auto v = c.unlocked([&] { auto k = c.host.fieldInfo({p.table, p.field}); return k ? (k.value.type == FieldInfo::Type::picture ? c.host.readField({p.table, p.field}) : Result<Value>{{}, Err::fieldType}) : Result<Value>{{}, k.error}; });
        require(v || v.error == Err::noRecord, v.error);
        p.picture = v.value.picture();
    } else if (!p.expression.empty()) {
        require(!c.doc().forbidden, Err::untrusted);
        ExternalCall e;
        e.kind = ExternalCall::Kind::evaluate;
        e.name = p.expression;
        p.picture = c.unlocked([&] { return c.host.external(e); }).picture();
        require(p.picture != nullptr, Err::emptyPicture);
    } else {
        p.picture = c.v(1).picture();
        require(p.picture != nullptr, Err::emptyPicture);
    }
    if (p.picture) { p.width = p.picture->width; p.height = p.picture->height; }
    p.anchor = c.area->current;
    c.edit().edit().pictures.push_back(std::move(p));
    ++c.area->changes;
    c.result({std::int32_t(c.doc().sheet().pictures.size())});
}
void removePicture(Ctx& c) { c.open(); pictureAt(c); auto& v = c.edit().edit().pictures; v.erase(v.begin() + (c.i(1) - 1)); ++c.area->changes; }
void getFloating(Ctx& c) { c.open(); c.result({Value::ofPicture(pictureAt(c).picture)}); }
void setPictureProperty(Ctx& c) {
    c.open();
    pictureAt(c);
    std::int32_t p = c.i(2), v = c.i(3);
    require(p >= 0 && p <= 11, Err::property);
    require(p != 4 && p != 5, Err::readOnly);
    if (p == 0) c.column(3);
    if (p == 1) c.row(3);
    if (p == 2 || p == 3) require(v >= -32768 && v <= 32767, Err::outOfRange);
    if (p == 6 || p == 7) require(v >= 1 && v <= 32767, Err::outOfRange);
    if (p == 9) require(v >= 1 && v <= 6, Err::pictureFormat);
    if (p == 8 || p >= 10) c.on(3);
    FloatingPicture& f = c.edit().edit().pictures[std::size_t(c.i(1) - 1)];
    switch (p) {
        case 0: f.anchor.col = v; break;
        case 1: f.anchor.row = v; break;
        case 2: f.dx = v; break;
        case 3: f.dy = v; break;
        case 6: f.width = v; break;
        case 7: f.height = v; break;
        case 8: f.background = v != 0; break;
        case 9: f.mapping = v; break;
        case 10: f.fixedSize = v != 0; break;
        default: f.locked = v != 0;
    }
    ++c.area->changes;
}
void getPictureProperty(Ctx& c) {
    c.open();
    const FloatingPicture& f = pictureAt(c);
    std::int32_t p = c.i(2);
    require(p >= 0 && p <= 11, Err::property);
    const double v[] = {double(f.anchor.col), double(f.anchor.row), f.dx, f.dy, f.picture ? f.picture->width : 0, f.picture ? f.picture->height : 0, f.width, f.height,
                        double(f.background), double(f.mapping), double(f.fixedSize), double(f.locked)};
    c.result({std::int32_t(std::lround(v[p]))});
}

}  // namespace

std::span<const Command> cellHandlers() {
    static const Command t[] = {
        {"PV SET CELL PROPERTY", setCellProperty}, {"PV SET RANGE PROPERTY", setRangeProperty}, {"PV Get cell property", getCellProperty}, {"PV Get range property", getRangeProperty},
        {"PV SET CELL NAME", setName}, {"PV Get cell name", getName}, {"PV GET CELL NAME LIST", getNames}, {"PV Get cell value type", getType}, {"PV SET CELL STRING VALUE", setString},
        {"PV Get cell string value", getText}, {"PV SET CELL TEXT VALUE", setText}, {"PV Get cell text value", getText}, {"PV SET CELL NUM VALUE", setNumber}, {"PV Get cell num value", getNumber},
        {"PV SET CELL DATE VALUE", setDate}, {"PV Get cell date value", getDate}, {"PV SET CELL TIME VALUE", setTime}, {"PV Get cell time value", getTime}, {"PV SET CELL DATE TIME VALUE", setDateTime},
        {"PV GET CELL DATE TIME VALUE", getDateTime}, {"PV SET CELL BOOLEAN VALUE", setBoolean}, {"PV Get cell boolean value", getBoolean}, {"PV SET CELL PICTURE VALUE", setPicture},
        {"PV Get cell picture value", getPicture}, {"PV SET CELL VARIABLE", setVariable}, {"PV Get cell variable", getVariable}, {"PV SET CELL FIELD", setField}, {"PV GET CELL FIELD", getField},
        {"PV SET CELL FORMULA", setFormula}, {"PV Get cell formula", getFormula}, {"PV SET CELL CONTROL", setControl}, {"PV GET CELL CONTROL", getControl},
        {"PV INSERT COLUMNS", insert<false>}, {"PV INSERT ROWS", insert<true>}, {"PV INSERT CELLS", insertCells}, {"PV DELETE COLUMNS", remove<false>}, {"PV DELETE ROWS", remove<true>}, {"PV DELETE CELLS", deleteCells},
        {"PV SET COLUMNS WIDTH", setSize<false>}, {"PV SET ROWS HEIGHT", setSize<true>}, {"PV Get column width", columnWidth}, {"PV Get row height", rowHeight},
        {"PV SET COLUMN HEADER", setHeader<false>}, {"PV GET COLUMN HEADER", getColumnHeader}, {"PV SET ROW HEADER", setHeader<true>}, {"PV Get row header", getRowHeader},
        {"PV SET DOCUMENT PROPERTY", setDocumentProperty}, {"PV Get document property", getDocumentProperty}, {"PV SET DOCUMENT INFO", setInfo}, {"PV GET DOCUMENT INFO", getInfo},
        {"PV Add picture", addPicture}, {"PV REMOVE PICTURE", removePicture}, {"PV Get picture", getFloating}, {"PV SET PICTURE PROPERTY", setPictureProperty}, {"PV Get picture property", getPictureProperty},
    };
    return t;
}

}  // namespace pv::detail
