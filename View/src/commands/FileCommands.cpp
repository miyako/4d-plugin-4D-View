// Documents, BLOBs, export, pictures of cells and printing.
#include "Internal.h"
#include "core/Strings.h"
#include <algorithm>
#include <cmath>

namespace pv {
using namespace detail;

namespace {
enum : std::int32_t { fView = 0, fText = 1, fSylk = 2, fHtml = 3, fXlsx = 100, fCsv = 102, fPdf = 103, fPng = 104, fJpeg = 105, fSvg = 106 };
bool knownFormat(std::int32_t f) { return (f >= 0 && f <= 3) || f == fXlsx || (f >= fCsv && f <= fSvg); }
Bytes bytesOf(const std::string& s) { return Bytes(s.begin(), s.end()); }
Err ready(Host& host, const AreaPtr& area, const Range& r) {                                // everything calculated before it is written
    for (int i = 0; i < 200; ++i) {
        bool all = true;
        {
            std::lock_guard g(area->mutex);
            Document& d = area->document;
            std::vector<Pos> list;
            d.sheet().grid.each(r, [&](Pos p, const Cell& c) { if (c.formula) list.push_back(p); });
            for (Pos p : list) all = d.ready(p) && all;
            if (d.sheet().dynamic.active()) for (std::int32_t y = std::max(1, r.top); y <= std::min(r.bottom, d.sheet().dynamic.rows); y += Document::kPage) all = d.ready({1, y}) && all;
        }
        if (all) return Err::ok;
        settle(host, area);
    }
    return Err::ok;                                                                          // what is still missing is written as it is
}
}  // namespace

Result<Bytes> exportBytes(Host& host, const AreaPtr& area, std::int32_t format, const Range* part) {
    if (!knownFormat(format)) return {{}, Err::outOfRange};
    Range r;
    {
        std::lock_guard g(area->mutex);
        Range u = area->document.used(false);
        if (!u.left) u = {1, 1, 1, 1};
        r = part && part->left ? *part : u;
        if (!area->document.valid(r)) return {{}, Err::range};
        r = {r.left, r.top, std::max(r.left, std::min(r.right, u.right)), std::max(r.top, std::min(r.bottom, u.bottom))};
    }
    ready(host, area, r);
    std::lock_guard g(area->mutex);
    Document& d = area->document;
    TextOptions o;
    o.record = std::string(1, char(area->get(area::recordTag)));
    o.field = std::string(1, char(area->get(area::fieldTag)));
    if (area->get(area::fieldWrapper)) o.wrapper = std::string(1, char(area->get(area::fieldWrapper)));
    o.hidden = area->get(area::copyHidden) != 0;
    switch (format) {
        case fView: case fXlsx: return {writeXlsx(d, area->toJson(), part && part->left ? &r : nullptr), Err::ok};
        case fText: return {bytesOf(writeText(d, r, o)), Err::ok};
        case fSylk: return {writeSylk(d, r), Err::ok};
        case fHtml: return {bytesOf(writeHtml(d, r)), Err::ok};
        case fCsv: return {writeCsv(d, r), Err::ok};
        default: return renderer() ? renderer()->picture(*area, r, format, 2) : Result<Bytes>{{}, Err::unavailable};
    }
}

Err loadBytes(Host& host, const AreaPtr& area, const Bytes& bytes, const std::string& name, bool trusted, bool undoable) {
    auto d = std::make_unique<Document>();
    Loaded l = readAny(bytes, name, *d);
    if (l.error != Err::ok) { std::lock_guard g(area->mutex); area->warnings = l.warnings; return l.error; }
    if (!trusted) d->foreign = d->forbidden = true;
    {
        std::lock_guard g(area->mutex);
        d->modified = false;
        area->replaceDocument(std::move(*d), undoable ? "undo.open" : nullptr);
        area->entry.reset();
        area->selection.clear();
        area->current = area->previous = {1, 1};
        area->columns = area->rows = {Pane{}};
        area->activeColumnPane = area->activeRowPane = 0;
        area->warnings = l.warnings;
        area->sheets = l.sheets;
        area->sortedColumn = area->sortOrder = 0;
        if (l.area.isObject()) area->fromJson(l.area, trusted); else area->fitDocument();
        area->document.allowUndo = area->get(area::allowUndo) != 0;
        if (!area->document.allowUndo && !undoable) area->document.clearUndo();
        ++area->changes;
    }
    if (trusted) refreshLinks(host, area);
    { std::lock_guard g(area->mutex); area->document.modified = false; }
    host.redraw(*area);
    return Err::ok;
}
// Tells the user what a file held that the document does not: saving it under the same name loses that.
static void tellLoss(Host& host, const AreaPtr& area) {
    std::vector<std::string> list;
    { std::lock_guard g(area->mutex); list = area->warnings; }
    if (list.empty()) return;
    const std::string l = host.language();
    std::string text = tr(l, "loss.title");
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (i == 8 && list.size() > 9) { text += "\n... (" + std::to_string(list.size()) + ")"; break; }
        std::string line = list[i];
        for (const LossKind& k : lossKinds()) if (line.rfind(k.text, 0) == 0) { line = tr(l, (std::string("loss.") + k.kind).c_str()) + line.substr(std::string_view(k.text).size()); break; }
        text += "\n- " + line;
    }
    host.alert(text);
}
static Err fromFile(Host& host, const AreaPtr& area, std::string path, bool asTemplate, bool undoable) {
    std::int32_t format = 0;
    bool asked = path.empty();
    if (asked) {
        auto c = host.chooseFile(false, "", format);
        if (!c) return c.error;
        path = c.value;
    }
    auto bytes = host.readFile(path);
    if (!bytes) return bytes.error;
    if (Err e = loadBytes(host, area, bytes.value, path, false, undoable); e != Err::ok) return e;
    if (asked) tellLoss(host, area);
    std::lock_guard g(area->mutex);
    bool marked = area->templated;
    area->path = asTemplate || marked ? "" : path;
    area->templated = false;
    std::string low = lower(path);
    for (const char* e : {".xlsm", ".xltx", ".xltm"}) if (low.ends_with(e)) area->path.clear();      // what we write is an .xlsx: Excel refuses it under those names
    area->format = low.size() > 5 && low.compare(low.size() - 5, 5, ".xlsx") == 0 ? fView : low.ends_with(".csv") ? fCsv : low.ends_with(".slk") ? fSylk : low.ends_with(".txt") ? fText : fView;
    host.setSystem(true, &path);
    return Err::ok;
}
Err openFile(Host& host, const AreaPtr& area, const std::string& path, bool asTemplate, bool undoable) {
    Err e = fromFile(host, area, path, asTemplate, undoable);
    if (e != Err::ok) host.setSystem(false, nullptr);
    return e == Err::cancelled ? Err::ok : e;                                                 // Cancel is not an error: OK is 0
}
static Err toFile(Host& host, const AreaPtr& area, std::string path, bool replace, std::int32_t format, const Range* part, bool isExport, bool asTemplate) {
    if (!knownFormat(format) || (isExport && format == fView)) return Err::outOfRange;
    if (path.empty()) {
        std::string name;
        { std::lock_guard g(area->mutex); name = area->path.empty() ? area->document.sheet().info.title : area->path; }
        auto c = host.chooseFile(true, name, format);
        if (!c) return c.error;
        path = c.value;
    } else if (!replace && host.fileExists(path)) return Err::exists;
    if (!isExport) for (AreaId id : Registry::shared().ids()) if (auto a = Registry::shared().get(id); a && a != area) { std::lock_guard g(a->mutex); if (!a->path.empty() && a->path == path) return Err::io; }
    if (!isExport) { std::lock_guard g(area->mutex); area->templated = asTemplate; }
    auto bytes = exportBytes(host, area, format, part);
    { std::lock_guard g(area->mutex); area->templated = false; }
    if (!bytes) return bytes.error;
    if (Err e = host.writeFile(path, bytes.value); e != Err::ok) return e;
    if (!isExport) {
        std::lock_guard g(area->mutex);
        if (!asTemplate) { area->path = path; area->format = format; }
        area->document.saved();
        area->warnings.clear();                                                                 // the file has only what the document has
        area->sheets.clear();
        ++area->changes;
    }
    host.setSystem(true, &path);
    return Err::ok;
}
Err saveFile(Host& host, const AreaPtr& area, const std::string& path, bool replace, std::int32_t format, const Range* part) {
    Err e = toFile(host, area, path, replace, format, part, part != nullptr, false);
    if (e != Err::ok) host.setSystem(false, nullptr);
    return e == Err::cancelled ? Err::ok : e;
}
Err printArea(Host& host, const AreaPtr& area, bool formulas) {
    if (!renderer()) return Err::unavailable;
    if (Err e = validateEntry(host, area); e != Err::ok) return e;
    Range all;
    PrintSetup setup;
    { std::lock_guard g(area->mutex); all = area->document.all(); setup = area->document.sheet().print; }
    ready(host, area, all);
    int pages = 0;
    Result<Bytes> pdf;
    { std::lock_guard g(area->mutex); pdf = renderer()->print(*area, formulas, &pages); }
    if (!pdf) return pdf.error;
    if (!pages) return Err::nothingToPrint;
    Err e = Err::ok;
    if (setup.v[24] == 5 || setup.v[24] == 6) {                                              // a file is a PDF
        std::string path = setup.destination;
        if (path.empty()) { std::int32_t f = fPdf; auto c = host.chooseFile(true, setup.documentName, f); if (!c) { host.setSystem(false, nullptr); return c.error == Err::cancelled ? Err::ok : c.error; } path = c.value; }
        e = host.writeFile(path, pdf.value);
        if (e == Err::ok) host.setSystem(true, &path);
    } else if (setup.v[24] == 7) e = Err::obsoleteParameter;                                   // EPS
    else { e = host.print(area, pdf.value, setup, pages, formulas); if (e == Err::ok || e == Err::cancelled) host.setSystem(e == Err::ok, nullptr); }
    if (e == Err::cancelled) return Err::ok;
    if (e != Err::ok) host.setSystem(false, nullptr);
    else { std::lock_guard g(area->mutex); area->document.edit().print.v[20] = std::clamp(area->document.sheet().print.v[20], 1, 10000); }
    return e;
}

namespace detail {
namespace {

void toBlob(Ctx& c) {
    c.open();
    auto b = c.unlocked([&] { return exportBytes(c.host, c.area, fView, nullptr); });
    require(bool(b), b.error);
    c.result({std::move(b.value)});
}
void fromBlob(Ctx& c) {
    c.open();
    Bytes b = c.blob(1);
    require(!b.empty(), Err::badFormatOfDocument);
    c.unlocked([&] { check(loadBytes(c.host, c.area, b, "", true)); return 0; });
}
void open(Ctx& c) { c.open(); bool t = c.on(2); c.unlocked([&] { check(openFile(c.host, c.area, c.s(1), t)); return 0; }); }
void save(Ctx& c) {
    c.open();
    bool t = c.on(2), replace = c.on(3);
    c.unlocked([&] {
        check(validateEntry(c.host, c.area));
        Err e = toFile(c.host, c.area, c.s(1), replace, c.i(4), nullptr, false, t);
        if (e != Err::ok) c.host.setSystem(false, nullptr);
        if (e != Err::cancelled) check(e);
        return 0;
    });
}
void exporting(Ctx& c) {
    c.open();
    bool replace = c.on(2);
    Range part = c.doc().sheet().exportArea;
    require(c.i(3) != fView, Err::outOfRange);
    c.unlocked([&] {
        Err e = toFile(c.host, c.area, c.s(1), replace, c.i(3), part.left ? &part : nullptr, true, false);
        if (e != Err::ok) c.host.setSystem(false, nullptr);
        if (e != Err::cancelled) check(e);
        return 0;
    });
}
// What a file held and the document does not. text is English; kind is for code.
void report(Ctx& c) {
    using J = json::Value;
    c.open();
    const Area& a = *c.area;
    J o = J::object(), sheets = J::array(), lost = J::array(), warnings = J::array();
    auto sheet = [&](const std::string& n, bool edited) { J k = J::object(); k.append("name", n); k.append("edited", edited); sheets.push(k); };
    const std::string& name = a.document.sheet().name;
    if (std::find(a.sheets.begin(), a.sheets.end(), name) == a.sheets.end()) sheet(name, true);
    else for (const std::string& n : a.sheets) sheet(n, n == name);
    for (const std::string& w : a.warnings) {
        auto k = std::find_if(lossKinds().begin(), lossKinds().end(), [&](const LossKind& x) { return w.rfind(x.text, 0) == 0; });
        if (k == lossKinds().end()) { warnings.push(w); continue; }
        J l = J::object();
        l.append("kind", k->kind);
        l.append("text", w);
        lost.push(l);
    }
    o.append("sheets", sheets); o.append("kept", J::array()); o.append("lost", lost); o.append("warnings", warnings);
    c.result({o.dump()});
}
void picture(Ctx& c) {
    c.open();
    Range r = c.range(1);
    require(renderer() != nullptr, Err::unavailable);
    if (c.on(5)) {
        Range u = c.doc().used();
        for (const FloatingPicture& p : c.doc().sheet().pictures) { u = {1, 1, std::max(u.right, p.anchor.col), std::max(u.bottom, p.anchor.row)}; }
        require(u.left && u.right >= r.left && u.bottom >= r.top, Err::emptyPicture);
        r.right = std::min(r.right, u.right);
        r.bottom = std::min(r.bottom, u.bottom);
    }
    c.unlocked([&] { ready(c.host, c.area, r); return 0; });
    auto b = renderer()->picture(*c.area, r, fPng, 2);
    require(bool(b), b.error);
    c.result({Value::ofPicture(makePicture(std::move(b.value)))});
}

// ---- printing ----------------------------------------------------------------------------------------------------------------

template <bool Formulas> void print(Ctx& c) { c.open(); c.unlocked([&] { check(printArea(c.host, c.area, Formulas)); return 0; }); }
std::size_t header(Ctx& c) { std::int32_t h = c.i(1); require(h >= 1 && h <= 6, Err::headerType); return std::size_t(h - 1); }
void setHeader(Ctx& c) { c.open(); std::size_t h = header(c); c.edit().edit().print.headers[h] = c.s(2); }
void getHeader(Ctx& c) { c.open(); c.result({c.doc().sheet().print.headers[header(c)]}); }
void setPrint(Ctx& c) {
    c.open();
    std::int32_t p = c.i(1), v = c.i(2);
    require(p >= 0 && p <= 29, Err::property);
    require(p != 13 && p != 14 && !(p >= 15 && p <= 18), Err::readOnly);
    auto within = [&](std::int32_t a, std::int32_t b) { require(v >= a && v <= b, Err::outOfRange); };
    if (p <= 3) within(0, 5000);
    else if (p <= 5) within(0, c.doc().sheet().columns);
    else if (p <= 7) within(0, c.doc().sheet().rows);
    else if (p <= 12 || p == 25 || p == 19) within(0, 1);
    else if (p == 21) within(1, 9999);
    else if (p == 22) within(0, 9999);
    else if (p == 23) within(2, 3);
    else if (p == 24) within(4, 7);
    else if (p == 26) within(8, 9);
    else if (p >= 28) within(0, 1000000);
    PrintSetup& s = c.edit().edit().print;
    if (p == 19 && s.v[19] != v) { std::swap(s.v[13], s.v[14]); }
    s.v[std::size_t(p)] = v;                                                                  // a scale out of bounds is 100 when it prints
    if (p == 24 && c.given(3)) s.destination = c.s(3);
    if (p == 27) s.documentName = c.s(3);
}
void getPrint(Ctx& c) {
    c.open();
    std::int32_t p = c.i(1);
    require(p >= 0 && p <= 29, Err::property);
    const PrintSetup& s = c.doc().sheet().print;
    c.result({s.v[std::size_t(p)]});
    if (c.args.size() > 2) c.out(2, {p == 24 ? s.destination : p == 27 ? s.documentName : std::string()});
}
void printToBlob(Ctx& c) { c.open(); c.result({bytesOf("4DVP1" + printToJson(c.doc().sheet().print).dump())}); }
void blobToPrint(Ctx& c) {
    c.open();
    const Bytes& b = c.blob(1);
    std::string s(b.begin(), b.end());
    json::Value j;
    PrintSetup p;
    require(s.compare(0, 5, "4DVP1") == 0 && json::parse(s.substr(5), j) && printFromJson(j, p), Err::badFormatOfDocument);
    c.edit().edit().print = p;
}

}  // namespace

std::span<const Command> fileHandlers() {
    static const Command t[] = {
        {"PV BLOB TO AREA", fromBlob}, {"PV Area to blob", toBlob}, {"PV OPEN DOCUMENT", open}, {"PV SAVE DOCUMENT", save}, {"PV EXPORT", exporting}, {"PV Get document report", report}, {"PV Create picture", picture},
        {"PV PRINT", print<false>}, {"PV PRINT FORMULAS", print<true>}, {"PV SET HEADER", setHeader}, {"PV Get header", getHeader}, {"PV SET PRINT PROPERTY", setPrint},
        {"PV Get print property", getPrint}, {"PV Print settings to blob", printToBlob}, {"PV BLOB TO PRINT SETTINGS", blobToPrint},
    };
    return t;
}

}  // namespace detail
}  // namespace pv
