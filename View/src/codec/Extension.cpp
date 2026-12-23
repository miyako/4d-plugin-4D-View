#include "Extension.h"
#include "Xml.h"
#include "core/Text.h"

namespace pv {

using J = json::Value;

std::string valueText(const Value& v) {
    if (v.kind == Value::Kind::none) return "";
    if (v.kind == Value::Kind::picture) return "picture";
    if (v.kind == Value::Kind::error) return errorText(v.error);
    if (v.kind == Value::Kind::text) return v.text();
    if (v.kind == Value::Kind::boolean) return v.number != 0 ? "true" : "false";
    char b[40];
    std::snprintf(b, sizeof b, "%.10g", toSerial(v));                              // survives the way through Excel's numbers
    return b;
}
J rangeToJson(const Range& r) { J a = J::array(); for (std::int32_t v : {r.left, r.top, r.right, r.bottom}) a.push(v); return a; }
Range rangeFromJson(const J& j) { if (j.size() != 4 || !j.isArray()) return {}; const auto& i = j.items(); Range r{i[0].integer(), i[1].integer(), i[2].integer(), i[3].integer()}; return r.left >= 1 && r.top >= 1 && r.right >= r.left && r.bottom >= r.top && r.right <= kMaxColumns && r.bottom <= kMaxRows ? r : Range{}; }
J borderToJson(const Edge& e) { if (e.style < 0) return {}; J a = J::array(); a.push(e.style); a.push(e.color); return a; }
Edge borderFromJson(const J& j) { if (!j.isArray() || j.size() != 2) return {}; int s = j.items()[0].integer(-1); return s < 0 || s > 14 ? Edge{} : Edge{s, j.items()[1].integer() & 0xFFFFFF}; }
J styleToJson(const Style& s) { J o = J::object(); for (int p = 0; p < prop::count; ++p) if (s.has(p)) o.append(std::to_string(p), s.get(p)); return o; }
Style styleFromJson(const J& j) { Style s; for (const auto& [k, v] : j.members()) { int p = std::atoi(k.c_str()); if (p >= 0 && p < prop::count && v.isInteger()) s.set(p, v.integer()); } return s; }
J valueToJson(const Value& v) {
    if (v.kind == Value::Kind::none || v.kind == Value::Kind::picture) return {};
    J o = J::object();
    o.append("t", int(v.kind));
    if (v.kind == Value::Kind::text) o.append("v", v.text());
    else o.append("v", v.kind == Value::Kind::error ? double(v.error) : v.number);
    return o;
}
Value valueFromJson(const J& j) {
    if (!j.isObject()) return {};
    int k = j["t"].integer();
    if (k == int(Value::Kind::text)) return Value::ofText(j["v"].string());
    if (k == int(Value::Kind::error)) return Value::ofError(FormulaError(std::clamp(j["v"].integer(1), 1, int(FormulaError::unsupported))));
    if (k < 1 || k > int(Value::Kind::boolean)) return {};
    Value v = Value::of(j["v"].number());
    v.kind = Value::Kind(k);
    return v;
}
J printToJson(const PrintSetup& p) {
    J o = J::object(), v = J::array(), h = J::array();
    for (std::int32_t x : p.v) v.push(x);
    for (const auto& x : p.headers) h.push(x);
    o.append("version", 1);
    o.append("values", v);
    o.append("headers", h);
    if (!p.destination.empty()) o.append("destination", p.destination);
    if (!p.documentName.empty()) o.append("name", p.documentName);
    if (p.area.left) o.append("area", rangeToJson(p.area));
    return o;
}
bool printFromJson(const J& j, PrintSetup& p) {
    if (j["version"].integer() != 1 || j["values"].size() != p.v.size()) return false;
    for (std::size_t i = 0; i < p.v.size(); ++i) p.v[i] = j["values"].items()[i].integer();
    for (std::size_t i = 0; i < p.headers.size() && i < j["headers"].size(); ++i) p.headers[i] = j["headers"].items()[i].string();
    p.destination = j["destination"].string();
    p.documentName = j["name"].string();
    p.area = rangeFromJson(j["area"]);
    return true;
}

// ---- writing --------------------------------------------------------------------------------------------------------------

// Tells whether a control still belongs to its cell: the cell's content and that of its neighbours.
static std::string neighbourhood(Document& d, Pos p) {
    std::string s;
    for (auto [x, y] : {std::pair{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}}) s += valueText(d.value({p.col + x, p.row + y})) + "\x1f";
    return sha256(Bytes(s.begin(), s.end())).substr(0, 16);
}
static std::string dynamicPrint(Document& d, const Range& r) {
    std::string s;
    for (std::int32_t y = 1; y <= std::min(3, r.bottom); ++y) for (std::int32_t x = 1; x <= r.right; ++x) s += valueText(d.value({x, y})) + "\x1f";
    return sha256(Bytes(s.begin(), s.end())).substr(0, 16);
}
void ExtensionWriter::cell(Pos p, const Cell* c, const Value& v, const std::string& excel) {
    if (v.kind == Value::Kind::picture && v.picture()) {
        J o = J::object();
        o.append("c", cellName(p));
        o.append("m", int(media_.size()));
        media_.push_back({"", v.picture()});
        pictures_.push(o);
    }
    if (!c) return;
    if (c->formula && c->formula->supported) {
        std::string view = printFormula(*c->formula, Dialect::view);
        bool same = false;                                                         // the Excel text says it all
        if (!excel.empty()) { auto back = parseFormula(excel, Dialect::excel, d_.sheet().columns, d_.sheet().rows); same = back && back->supported && printFormula(*back, Dialect::view) == view; }
        if (!same) {
            J o = J::object();
            o.append("c", cellName(p));
            o.append("f", view);
            if (excel.empty()) o.append("v", valueText(v)); else o.append("x", excel);
            formulas_.push(o);
        }
    }
    if (c->formula && !c->formula->supported && excel.empty()) {                    // refers to something that is not in this file
        J o = J::object();
        o.append("c", cellName(p));
        o.append("k", c->formula->source);
        o.append("v", valueText(v));
        formulas_.push(o);
    }
    if (c->extra) {
        J o = J::object();
        o.append("c", cellName(p));
        o.append("n", neighbourhood(d_, p));
        const Control& k = c->extra->control;
        const Link& l = c->extra->link;
        if (k.type) { J j = J::object(); j.append("type", k.type); j.append("variable", k.variable); j.append("method", k.method); j.append("title", k.title); o.append("control", j); }
        if (l.kind == Link::Kind::variable) o.append("variable", l.variable);
        if (l.kind == Link::Kind::field) { J j = J::array(); j.push(l.table); j.push(l.field); o.append("field", j); }
        extras_.push(o);
    }
}
static J dimsToJson(const Runs<Dimension>& r) {
    J a = J::array();
    r.each([&](std::int32_t x, std::int32_t y, const Dimension& d) { J o = J::array(); o.push(x); o.push(y); o.push(d.size); o.push(d.hidden); o.push(d.breakBefore); o.push(d.header); a.push(o); });
    return a;
}
static J names(const std::vector<std::string>& v) { J a = J::array(); for (const auto& s : v) a.push(s); return a; }

void ExtensionWriter::finish(ZipWriter& zip, const J& area, const std::string& styles, const std::string& sheetXml, std::set<std::string>& kinds) {
    const Sheet& s = d_.sheet();
    J root = J::object(), doc = J::object();
    std::string both = styles + sheetXml;
    root.append("version", kExtensionVersion);
    root.append("hash", sha256(Bytes(both.begin(), both.end())));
    doc.append("columns", s.columns); doc.append("rows", s.rows);
    doc.append("defaultWidth", s.defaultWidth); doc.append("defaultHeight", s.defaultHeight);
    J a = J::array();
    for (const StyleSheet& k : s.sheets) { J o = J::object(); o.append("id", k.id); o.append("name", k.name); if (k.builtIn) o.append("builtIn", true); o.append("style", styleToJson(k.style)); a.push(o); }
    doc.append("styleSheets", a);
    auto table = [](const std::map<std::int32_t, std::string>& m) { J o = J::object(); for (const auto& [i, n] : m) o.append(std::to_string(i), n); return o; };
    doc.append("fonts", table(s.fonts)); doc.append("formats", table(s.formats));
    a = J::array(); a.push(s.nextSheet); a.push(s.nextFont); a.push(s.nextFormat); doc.append("next", a);
    a = J::array();
    for (const StyleRegion& r : s.regions) { J o = J::array(); o.push(rangeToJson(r.range)); o.push(styleToJson(r.style)); a.push(o); }
    doc.append("regions", a);
    a = J::array();
    for (const BorderRegion& r : s.borders) { J o = J::array(); o.push(rangeToJson(r.range)); for (const Edge& e : r.frame.e) o.push(borderToJson(e)); a.push(o); }
    doc.append("borders", a);
    doc.append("columnDims", dimsToJson(s.columnDims)); doc.append("rowDims", dimsToJson(s.rowDims));
    a = J::array();
    for (const NamedRange& n : s.names) { J o = J::object(); o.append("name", n.name); o.append("range", rangeToJson(n.range)); o.append("v", valueText(d_.value({n.range.left, n.range.top}))); a.push(o); }
    doc.append("names", a);
    doc.append("print", printToJson(s.print));
    if (s.exportArea.left) doc.append("exportArea", rangeToJson(s.exportArea));
    if (!d_.automatic) doc.append("manual", true);
    if (d_.forbidden) doc.append("forbidden", true);
    if (d_.foreign) doc.append("foreign", true);
    if (!d_.allowedVariables.empty()) doc.append("variables", names(d_.allowedVariables));
    if (!d_.allowedMethods.empty()) doc.append("methods", names(d_.allowedMethods));
    if (!d_.allowedCommands.empty()) doc.append("commands", names(d_.allowedCommands));
    if (s.dynamic.active()) {
        J o = J::object(), c = J::array();
        for (const DynamicColumn& k : s.dynamic.columns) { J j = J::object(); j.append("kind", int(k.kind)); if (!k.variable.empty()) j.append("variable", k.variable); if (!k.method.empty()) j.append("method", k.method); if (k.table) j.append("table", k.table); if (k.field) j.append("field", k.field); if (k.type) j.append("type", k.type); c.push(j); }
        o.append("columns", c); o.append("master", s.dynamic.master); o.append("rows", s.dynamic.rows); o.append("n", dynamicPrint(d_, s.dynamic.range()));
        doc.append("dynamic", o);
    }
    // Own styles and borders of the cells, as runs along the rows.
    J pool = J::array(), edges = J::array(), runs = J::array();
    std::map<std::int32_t, int> styleAt, borderAt;
    struct { Pos p; int n = 0, style = -1, border = -1; } run;
    auto flush = [&] { if (!run.n) return; J o = J::array(); for (int v : {run.p.row, run.p.col, run.n, run.style, run.border}) o.push(v); runs.push(o); run.n = 0; };
    s.grid.each(d_.all(), [&](Pos p, const Cell& c) {
        if (c.style < 0 && c.border < 0) return;
        int x = -1, y = -1;
        if (c.style >= 0) { auto [i, isNew] = styleAt.try_emplace(c.style, int(pool.size())); if (isNew) pool.push(styleToJson(d_.pooledStyle(c.style))); x = i->second; }
        if (c.border >= 0) { auto [i, isNew] = borderAt.try_emplace(c.border, int(edges.size())); if (isNew) { J o = J::array(); o.push(borderToJson(d_.pooledBorders(c.border).right)); o.push(borderToJson(d_.pooledBorders(c.border).bottom)); edges.push(o); } y = i->second; }
        if (run.n && run.p.row == p.row && run.p.col + run.n == p.col && run.style == x && run.border == y) { ++run.n; return; }
        flush();
        run = {p, 1, x, y};
    });
    flush();
    doc.append("stylePool", pool); doc.append("borderPool", edges); doc.append("cells", runs);
    a = J::array();
    for (const FloatingPicture& p : s.pictures) {
        J o = J::object();
        o.append("m", int(media_.size()));
        media_.push_back({"", p.picture});
        if (!p.expression.empty()) o.append("expression", p.expression);
        if (p.table) { o.append("table", p.table); o.append("field", p.field); }
        o.append("at", rangeToJson({p.anchor.col, p.anchor.row, p.anchor.col, p.anchor.row}));
        J b = J::array(); for (double v : {p.dx, p.dy, p.width, p.height}) b.push(v); o.append("box", b);
        o.append("mapping", p.mapping);
        if (p.background) o.append("background", true);
        if (p.locked) o.append("locked", true);
        if (!p.fixedSize) o.append("relative", true);
        a.push(o);
    }
    doc.append("pictures", a);
    root.append("document", doc);
    root.append("formulas", formulas_); root.append("extras", extras_); root.append("cellPictures", pictures_);
    if (!area.isNull()) root.append("area", area);

    std::string rels = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    J media = J::array();
    std::map<std::string, std::string> seen;
    for (auto& [name, p] : media_) {
        if (!p) { media.push(nullptr); continue; }
        std::string hash = sha256(p->bytes), e = p->mime == "image/png" ? "png" : p->mime == "image/jpeg" ? "jpeg" : p->mime == "image/gif" ? "gif" : p->mime == "image/svg+xml" ? "svg" : p->mime == "application/pdf" ? "pdf" : "bin";
        auto [i, isNew] = seen.try_emplace(hash, "media" + std::to_string(seen.size() + 1) + "." + e);
        if (isNew) { zip.add("customXml/4dview/media/" + i->second, p->bytes.data(), p->bytes.size(), e == "svg" || e == "bin"); kinds.insert(e); rels += "<Relationship Id=\"rId" + std::to_string(seen.size()) + "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" Target=\"media/" + i->second + "\"/>"; }
        media.push(i->second);
    }
    root.append("media", media);
    zip.add("customXml/4dview/document.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<view xmlns=\"http://www.4d.com/4dview/2026\" version=\"" + std::to_string(kExtensionVersion) + "\">" + xmlEscape(root.dump()) + "</view>");
    if (!seen.empty()) zip.add("customXml/4dview/_rels/document.xml.rels", rels + "</Relationships>");
}

// ---- reading ------------------------------------------------------------------------------------------------------------------

bool extensionIntact(const ZipReader& zip, J& ext, const std::string& styles, const std::string& sheet, Loaded& out) {
    ext = {};
    std::string xml = zip.text(kExtensionPart);
    if (xml.empty()) return false;
    XmlReader x(xml);
    while (true) { auto e = x.next(); if (e == XmlReader::Event::open) break; if (e == XmlReader::Event::end || e == XmlReader::Event::error) return false; }
    int version = std::atoi(x.attribute("version").c_str());
    if (x.name() != "view") return false;
    if (version > kExtensionVersion) { out.warnings.push_back("The 4D View part of this workbook was written by a later version and was not read"); return false; }
    J j;
    if (!json::parse(x.content(), j) || !j.isObject()) { out.warnings.push_back("The 4D View part of this workbook is damaged and was not read"); return false; }
    ext = std::move(j);
    out.ours = true;
    std::string both = styles + sheet;
    return ext["hash"].string() == sha256(Bytes(both.begin(), both.end()));
}
static Pos cellFrom(const std::string& s) { auto f = parseFormula(s, Dialect::view, kMaxColumns, kMaxRows); return f && f->root.op == Op::cell ? Pos{f->root.a.col, f->root.a.row} : Pos{}; }
static void dimsFromJson(const J& j, Runs<Dimension>& r, std::int32_t most) {
    r.clear();
    for (const J& o : j.items()) {
        if (o.size() != 6) continue;
        const auto& i = o.items();
        std::int32_t a = i[0].integer(), b = std::min(i[1].integer(), most);
        if (a < 1 || b < a) continue;
        Dimension d{std::clamp(i[2].integer(-1), -1, 10000), i[3].boolean(), i[4].boolean(), i[5].string()};
        r.change(a, b, [&](Dimension& x) { x = d; });
    }
}
static std::vector<std::string> strings(const J& j) { std::vector<std::string> v; for (const J& x : j.items()) if (x.isString()) v.push_back(x.string()); return v; }

void applyExtension(const J& ext, bool intact, const ExtensionInput& in, Document& d, Loaded& out) {
    const J& doc = ext["document"];
    Sheet& s = d.edit();
    out.area = ext["area"];
    auto valid = [&](const Range& r) { return r.left && d.valid(r); };
    std::map<std::string, PicturePtr> loaded;
    auto media = [&](const J& index) -> PicturePtr {
        std::size_t i = std::size_t(index.integer(-1));
        if (i >= ext["media"].size() || !ext["media"].items()[i].isString()) return nullptr;
        std::string n = ext["media"].items()[i].string();
        auto [k, isNew] = loaded.try_emplace(n, nullptr);
        Bytes b;
        if (isNew && in.zip.read("customXml/4dview/media/" + n, b)) k->second = makePicture(std::move(b));
        return k->second;
    };
    // Style sheets, fonts and formats have no cells to be checked against.
    if (intact) {
        s.fonts.clear(); s.formats.clear();
        for (const auto& [k, v] : doc["fonts"].members()) if (int i = std::atoi(k.c_str()); i > 0 && i < 1000000) s.fonts[i] = v.string();
        for (const auto& [k, v] : doc["formats"].members()) if (int i = std::atoi(k.c_str()); i > 0 && i < 1000000) s.formats[i] = v.string();
        const auto& n = doc["next"].items();
        s.nextSheet = n.size() == 3 ? std::max(1, n[0].integer(1)) : 1;
        s.nextFont = std::max(n.size() == 3 ? n[1].integer(1) : 1, s.fonts.empty() ? 1 : s.fonts.rbegin()->first + 1);
        s.nextFormat = std::max(n.size() == 3 ? n[2].integer(1) : 1, s.formats.empty() ? 1 : s.formats.rbegin()->first + 1);
    }
    std::vector<StyleSheet> sheets;
    std::map<std::int32_t, std::int32_t> fontMap, formatMap;
    auto adapt = [&](Style k) {
        if (intact) return k;
        if (k.has(prop::font)) k.set(prop::font, d.fontId(doc["fonts"][std::to_string(k.get(prop::font))].string()));
        for (std::int32_t p : {prop::formatAlpha, prop::formatNum, prop::formatBool}) if (k.has(p) && k.get(p)) k.set(p, d.formatId(doc["formats"][std::to_string(k.get(p))].string()));
        return k;
    };
    for (const J& o : doc["styleSheets"].items()) {
        StyleSheet k{o["id"].integer(), o["name"].string(), adapt(styleFromJson(o["style"])), o["id"].integer() < 0};
        if (!k.id || k.id < -3 || std::any_of(sheets.begin(), sheets.end(), [&](const StyleSheet& x) { return x.id == k.id; })) continue;
        s.nextSheet = std::max(s.nextSheet, k.id + 1);
        sheets.push_back(k);
    }
    for (std::int32_t id : {-1, -2, -3}) if (std::none_of(sheets.begin(), sheets.end(), [&](const StyleSheet& x) { return x.id == id; })) sheets.push_back(*d.styleSheet(id));
    s.sheets = std::move(sheets);
    d.automatic = !doc["manual"].boolean();
    d.forbidden = doc["forbidden"].boolean();
    d.foreign = doc["foreign"].boolean();
    d.allowedVariables = strings(doc["variables"]);
    d.allowedMethods = strings(doc["methods"]);
    d.allowedCommands = strings(doc["commands"]);

    std::string lost;
    auto drop = [&](const char* what, const std::string& at) { out.warnings.push_back("Dropped, because the cell changed in another application: " + at + ", " + what); };
    if (intact) {
        s.defaultWidth = std::clamp(doc["defaultWidth"].integer(108), 1, 10000);
        s.defaultHeight = std::clamp(doc["defaultHeight"].integer(19), 1, 10000);
        s.regions.clear();
        for (const J& o : doc["regions"].items()) if (o.size() == 2) if (Range r = rangeFromJson(o.items()[0]); valid(r)) s.regions.push_back({r, styleFromJson(o.items()[1])});
        s.borders.clear();
        for (const J& o : doc["borders"].items()) if (o.size() == 7) if (Range r = rangeFromJson(o.items()[0]); valid(r)) { BorderRegion b{r, {}}; for (std::size_t i = 0; i < 6; ++i) b.frame.e[i] = borderFromJson(o.items()[i + 1]); s.borders.push_back(b); }
        dimsFromJson(doc["columnDims"], s.columnDims, s.columns);
        dimsFromJson(doc["rowDims"], s.rowDims, s.rows);
        printFromJson(doc["print"], s.print);
        s.exportArea = rangeFromJson(doc["exportArea"]);
        std::vector<std::int32_t> styles, borders;
        for (const J& o : doc["stylePool"].items()) styles.push_back(d.styleIndex(styleFromJson(o)));
        for (const J& o : doc["borderPool"].items()) borders.push_back(o.size() == 2 ? d.borderIndex({borderFromJson(o.items()[0]), borderFromJson(o.items()[1])}) : -1);
        s.grid.change(d.all(), [](Pos, Cell& c) { c.style = c.border = -1; });
        std::size_t budget = 20000000;
        for (const J& o : doc["cells"].items()) {
            if (o.size() != 5) continue;
            const auto& i = o.items();
            int n = i[2].integer(), x = i[3].integer(-1), y = i[4].integer(-1);
            Pos p{i[1].integer(), i[0].integer()};
            if (n < 1 || !d.valid(p) || p.col + n - 1 > s.columns || std::size_t(n) > budget) continue;
            budget -= std::size_t(n);
            for (int k = 0; k < n; ++k) { Cell& c = s.grid.at({p.col + k, p.row}); if (x >= 0 && std::size_t(x) < styles.size()) c.style = styles[std::size_t(x)]; if (y >= 0 && std::size_t(y) < borders.size()) c.border = borders[std::size_t(y)]; s.grid.settle({p.col + k, p.row}); }
        }
        s.pictures.clear();
        for (const J& o : doc["pictures"].items()) {
            FloatingPicture p;
            p.picture = media(o["m"]);
            p.expression = o["expression"].string();
            p.table = o["table"].integer(); p.field = o["field"].integer();
            Range at = rangeFromJson(o["at"]);
            if (!valid(at) || o["box"].size() != 4 || (!p.picture && p.expression.empty() && !p.table)) continue;
            p.anchor = {at.left, at.top};
            const auto& b = o["box"].items();
            p.dx = b[0].number(); p.dy = b[1].number(); p.width = b[2].number(); p.height = b[3].number();
            p.mapping = std::clamp(o["mapping"].integer(5), 1, 6);
            p.background = o["background"].boolean(); p.locked = o["locked"].boolean(); p.fixedSize = !o["relative"].boolean();
            s.pictures.push_back(std::move(p));
        }
    } else {
        PrintSetup p;
        if (printFromJson(doc["print"], p)) { s.print.destination = p.destination; s.print.documentName = p.documentName; for (std::size_t i = 21; i < p.v.size(); ++i) s.print.v[i] = p.v[i]; }
    }
    // Names that Excel does not accept, and every name when nothing changed.
    if (intact) s.names.clear();
    for (const J& o : doc["names"].items()) {
        Range r = rangeFromJson(o["range"]);
        if (!valid(r) || o["name"].string().empty() || d.name(o["name"].string()) != s.names.end()) continue;
        if (intact || valueText(d.value({r.left, r.top})) == o["v"].string()) s.names.push_back({o["name"].string(), r});
        else drop("The name", o["name"].string());
    }
    for (const J& o : ext["formulas"].items()) {
        Pos p = cellFrom(o["c"].string());
        if (!d.valid(p)) continue;
        auto now = in.formulas.find(p);
        bool same = o.has("x") ? now != in.formulas.end() && now->second == o["x"].string() : now == in.formulas.end() && valueText(d.value(p)) == o["v"].string();
        if (!intact && !same) { drop("The 4D View formula", cellName(p)); continue; }
        auto f = o.has("k") ? parseFormula(o["k"].string(), Dialect::excel, s.columns, s.rows) : parseFormula(o["f"].string(), Dialect::view, s.columns, s.rows);
        if (!f) continue;
        if (o.has("k")) f->supported = false;
        Cell& c = s.grid.at(p);
        c.formula = std::make_shared<const Formula>(std::move(*f));
    }
    for (const J& o : ext["cellPictures"].items()) {
        Pos p = cellFrom(o["c"].string());
        PicturePtr pic = media(o["m"]);
        if (!d.valid(p) || !pic) continue;
        if (!intact && d.contentAt(p)) { drop("The picture", cellName(p)); continue; }
        s.grid.at(p).value = Value::ofPicture(pic);
        if (!intact) std::erase_if(s.pictures, [&](const FloatingPicture& f) { return f.anchor == p && f.dx == 0 && f.dy == 0; });
    }
    for (const J& o : ext["extras"].items()) {
        Pos p = cellFrom(o["c"].string());
        if (!d.valid(p)) continue;
        if (!intact && neighbourhood(d, p) != o["n"].string()) { drop("The control or link", cellName(p)); continue; }
        Extra e;
        const J& k = o["control"];
        if (k.isObject()) e.control = {std::clamp(k["type"].integer(), 0, 5), k["variable"].string(), k["method"].string(), k["title"].string()};
        if (o.has("variable")) e.link = {Link::Kind::variable, o["variable"].string(), 0, 0};
        if (o["field"].size() == 2) e.link = {Link::Kind::field, "", o["field"].items()[0].integer(), o["field"].items()[1].integer()};
        s.grid.at(p).extra = std::make_shared<const Extra>(std::move(e));
        s.grid.settle(p);
    }
    if (const J& y = doc["dynamic"]; y.isObject()) {
        Dynamic k;
        for (const J& c : y["columns"].items()) k.columns.push_back({DynamicColumn::Kind(std::clamp(c["kind"].integer(), 0, 2)), c["variable"].string(), c["method"].string(), c["table"].integer(), c["field"].integer(), c["type"].integer()});
        k.master = y["master"].integer();
        k.rows = std::clamp(y["rows"].integer(), 0, s.rows);
        if (std::int32_t(k.columns.size()) <= s.columns && k.active()) {
            if (intact || dynamicPrint(d, k.range()) == y["n"].string()) { for (const auto& c : s.grid.take(k.rows ? k.range() : Range{})) { Cell x; x.style = c.second.style; x.border = c.second.border; s.grid.set(c.first, x); } s.dynamic = std::move(k); }
            else out.warnings.push_back("The linked columns were dropped, because their cells changed in another application");
        }
    }
}

const char* themeXml() {
    return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<a:theme xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" name=\"4D View\"><a:themeElements><a:clrScheme name=\"4D View\"><a:dk1><a:sysClr val=\"windowText\" lastClr=\"000000\"/></a:dk1><a:lt1><a:sysClr val=\"window\" lastClr=\"FFFFFF\"/></a:lt1><a:dk2><a:srgbClr val=\"44546A\"/></a:dk2><a:lt2><a:srgbClr val=\"E7E6E6\"/></a:lt2><a:accent1><a:srgbClr val=\"4472C4\"/></a:accent1><a:accent2><a:srgbClr val=\"ED7D31\"/></a:accent2><a:accent3><a:srgbClr val=\"A5A5A5\"/></a:accent3><a:accent4><a:srgbClr val=\"FFC000\"/></a:accent4><a:accent5><a:srgbClr val=\"5B9BD5\"/></a:accent5><a:accent6><a:srgbClr val=\"70AD47\"/></a:accent6><a:hlink><a:srgbClr val=\"0563C1\"/></a:hlink><a:folHlink><a:srgbClr val=\"954F72\"/></a:folHlink></a:clrScheme>"
        "<a:fontScheme name=\"4D View\"><a:majorFont><a:latin typeface=\"Arial\"/><a:ea typeface=\"\"/><a:cs typeface=\"\"/></a:majorFont><a:minorFont><a:latin typeface=\"Arial\"/><a:ea typeface=\"\"/><a:cs typeface=\"\"/></a:minorFont></a:fontScheme>"
        "<a:fmtScheme name=\"4D View\"><a:fillStyleLst><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:fillStyleLst><a:lnStyleLst><a:ln w=\"6350\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln><a:ln w=\"12700\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln><a:ln w=\"19050\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln></a:lnStyleLst><a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst><a:bgFillStyleLst><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:bgFillStyleLst></a:fmtScheme></a:themeElements></a:theme>";
}

}  // namespace pv
