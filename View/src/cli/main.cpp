// viewctl: 4D View documents without 4D.
#include "Files.h"
#include "../commands/Commands.h"
#include "../core/Json.h"
#include "../core/Text.h"
#include "../core/Format.h"
#include "../render/Render.h"
#if defined(VIEW_HAS_UI)
#include "../ui/Editor.h"
#endif
#include "Version.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>

using namespace pv;
using Json = json::Value;

namespace {

struct Usage { std::string message; };
struct Failure { int code; std::string message; };

const char* kHelp =
    "viewctl - 4D View documents without 4D\n\n"
    "  viewctl version\n"
    "  viewctl info INPUT                     sheet size, cells, names, formulas, what 4D View data it holds (JSON)\n"
    "  viewctl validate INPUT...              one JSON line for each file\n"
    "  viewctl convert INPUT OUTPUT [--range A1:C10] [--scale N] [--print] [--formulas]\n"
    "          .xlsx .csv .txt .slk .html .pdf .png .jpg .svg; --print: a PDF with the document's print settings\n"
    "  viewctl run [SCRIPT] [--output FILE] [--root DIR]\n"
    "          PV commands without the area, one JSON array on each line: [\"PV SET CELL NUM VALUE\", 1, 1, 12.5]\n\n"
    "- is standard input or output.\n"
    "Exit codes: 0 success, 1 failed, 2 usage, 3 invalid input, 4 file, 70 internal.\n";

// Files, and the variables and arrays that a script gives.
struct CliHost final : Host {
    std::filesystem::path root;                   // of a script's relative paths
    std::map<std::string, Value> variables;
    std::map<std::string, ArrayValue> arrays;
    std::string place(const std::string& p) const { return p == "-" || root.empty() ? p : utf8Path(root / cli::pathOf(p)); }
    static std::string utf8Path(const std::filesystem::path& p) { auto s = p.u8string(); return {reinterpret_cast<const char*>(s.data()), s.size()}; }
    Result<Bytes> readFile(const std::string& p) override { return cli::readFile(place(p)); }
    Err writeFile(const std::string& p, const Bytes& b) override { return cli::writeFile(place(p), b); }
    bool fileExists(const std::string& p) override { std::error_code e; return std::filesystem::exists(cli::pathOf(place(p)), e); }
    Value external(const ExternalCall& c) override { auto i = variables.find(c.name); return i == variables.end() ? Value::ofError(FormulaError::name) : i->second; }
    Result<Value> readVariable(const std::string& n) override { auto i = variables.find(n); return i == variables.end() ? Result<Value>{{}, Err::variableType} : Result<Value>{i->second, Err::ok}; }
    Err writeVariable(const std::string& n, const Value& v) override { variables[n] = v; return Err::ok; }
    std::int32_t arraySize(const std::string& n) override { auto i = arrays.find(n); return i == arrays.end() ? -1 : std::int32_t(i->second.items.size()); }
    ArrayValue readArray(const std::string& n, std::int32_t first, std::int32_t count) override {
        ArrayValue r;
        auto i = arrays.find(n);
        if (i == arrays.end()) return r;
        r.type = i->second.type;
        for (std::int32_t k = first; k < first + count && k <= std::int32_t(i->second.items.size()); ++k) r.items.push_back(k ? i->second.items[std::size_t(k - 1)] : Value::of(1));
        return r;
    }
    Err writeArray(const std::string& n, std::int32_t row, const Value& v) override { auto i = arrays.find(n); if (i == arrays.end()) return Err::arrayName; if (row) i->second.items[std::size_t(row - 1)] = v; return Err::ok; }
};

std::int32_t formatOf(const std::string& path) {
    static const std::map<std::string, std::int32_t> f{{"xlsx", 0}, {"txt", 1}, {"tsv", 1}, {"slk", 2}, {"html", 3}, {"htm", 3}, {"csv", 102}, {"pdf", 103}, {"png", 104}, {"jpg", 105}, {"jpeg", 105}, {"svg", 106}};
    auto dot = path.rfind('.');
    auto i = f.find(dot == std::string::npos ? "" : lower(path.substr(dot + 1)));
    if (i == f.end()) throw Usage{"Unknown file extension: " + path};
    return i->second;
}
Range rangeOf(const std::string& s) {
    int v[4] = {};
    std::size_t k = 0;
    for (char c : s) {
        if (c == ':' && k == 0) { k = 2; continue; }
        if (c >= 'a' && c <= 'z') c = char(c - 32);
        if (c >= 'A' && c <= 'Z' && !v[k + 1] && v[k] < 1000000) v[k] = v[k] * 26 + c - 'A' + 1;
        else if (c >= '0' && c <= '9' && v[k + 1] < 100000000) v[k + 1] = v[k + 1] * 10 + c - '0';
        else throw Usage{"Not a range of cells: " + s};
    }
    if (!k) { v[2] = v[0]; v[3] = v[1]; }
    if (!v[0] || !v[1] || !v[2] || !v[3]) throw Usage{"Not a range of cells: " + s};
    return {std::min(v[0], v[2]), std::min(v[1], v[3]), std::max(v[0], v[2]), std::max(v[1], v[3])};
}
AreaPtr load(CliHost& h, const std::string& path) {
    AreaPtr a = Registry::shared().create(Area::Kind::offscreen);
    auto b = h.readFile(path);
    if (!b) throw Failure{4, (b.error == Err::notFound ? "File not found: " : "Cannot read ") + path};
    if (Err e = loadBytes(h, a, b.value, path, false); e != Err::ok) throw Failure{3, path + ": " + errorMessage(e)};
    for (const std::string& w : a->warnings) std::cerr << "viewctl: " << path << ": " << w << "\n";
    return a;
}
Json describe(CliHost& h, const AreaPtr& a) {
    settle(h, a);
    std::lock_guard g(a->mutex);
    Document& d = a->document;
    Range u = d.used();
    Json v = Json::object();
    v.append("columns", d.sheet().columns);
    v.append("rows", d.sheet().rows);
    v.append("used", u.left ? columnName(u.right) + std::to_string(u.bottom) : std::string());
    int cells = 0, formulas = 0, errors = 0;
    for (std::int32_t r = 1; r <= u.bottom; ++r) for (std::int32_t c = 1; c <= u.right; ++c) {
        if (d.contentAt({c, r})) ++cells;
        if (!d.formulaText({c, r}).empty()) ++formulas;
        if (d.value({c, r}).kind == Value::Kind::error) ++errors;
    }
    v.append("cells", cells);
    v.append("formulas", formulas);
    v.append("errors", errors);
    v.append("names", std::int64_t(d.sheet().names.size()));
    v.append("pictures", std::int64_t(d.sheet().pictures.size()));
    v.append("dynamicColumns", std::int64_t(d.sheet().dynamic.columns.size()));
    return v;
}

// ---- scripts ------------------------------------------------------------------------------------------------

double secondsOf(const std::string& s) { int h = 0, m = 0, k = 0; if (std::sscanf(s.c_str(), "%d:%d:%d", &h, &m, &k) < 2) throw Failure{3, "Not a time: " + s}; return h * 3600.0 + m * 60 + k; }
double daysOf(const std::string& s) { int y = 0, m = 0, d = 0; if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3) throw Failure{3, "Not a date: " + s}; return double(daysFrom(y, m, d)); }
Value valueOf(CliHost& h, const Json& j) {
    if (j.isNumber()) return Value::of(j.number());
    if (j.isString()) return Value::ofText(j.string());
    if (j.isBool()) return Value::ofBool(j.boolean());
    if (j.has("date")) return Value::ofDate(daysOf(j["date"].string()));
    if (j.has("time")) return Value::ofTime(secondsOf(j["time"].string()));
    if (j.has("picture")) {
        auto b = h.readFile(j["picture"].string());
        auto p = b ? makePicture(b.value) : nullptr;
        if (!p) throw Failure{3, "Not a picture: " + j["picture"].string()};
        return Value::ofPicture(p);
    }
    return {};
}
ArrayValue arrayOf(CliHost& h, const Json& j) {
    using T = ArrayValue::Type;
    ArrayValue a;
    a.type = T::integer;
    for (const Json& i : j.items()) {
        Value v = valueOf(h, i);
        a.type = v.kind == Value::Kind::text ? T::text : v.kind == Value::Kind::boolean ? T::boolean : v.kind == Value::Kind::date ? T::date : v.kind == Value::Kind::time ? T::time : v.kind == Value::Kind::picture ? T::picture : a.type == T::real || !i.isInteger() ? T::real : T::integer;
        a.items.push_back(std::move(v));
    }
    return a;
}
Arg argumentOf(CliHost& h, const Json& j, Kind k) {
    switch (k) {
        case Kind::integer: if (!j.isNumber() && !j.isBool()) throw Failure{3, "A number is needed: " + j.dump()}; return {std::int32_t(j.isBool() ? j.boolean() : j.integer())};
        case Kind::real: return {j.number()};
        case Kind::text: return {j.string()};
        case Kind::blob: { auto b = h.readFile(j.string()); if (!b) throw Failure{4, "Cannot read " + j.string()}; return {std::move(b.value)}; }
        case Kind::array: return {arrayOf(h, j)};
        default: return {valueOf(h, j)};
    }
}
Json jsonOf(const Value& v) {
    char b[40];
    switch (v.kind) {
        case Value::Kind::number: return v.number;
        case Value::Kind::boolean: return v.number != 0;
        case Value::Kind::text: return v.text();
        case Value::Kind::date: case Value::Kind::dateTime: { Civil c = civilFrom(wholeDays(v.number)); std::snprintf(b, sizeof b, "%04d-%02d-%02d", c.year, c.month, c.day); return std::string(b); }
        case Value::Kind::time: std::snprintf(b, sizeof b, "%02d:%02d:%02d", int(v.number) / 3600, int(v.number) / 60 % 60, int(v.number) % 60); return std::string(b);
        default: return nullptr;
    }
}
Json jsonOf(const Arg& a) {
    if (auto* i = std::get_if<std::int32_t>(&a.v)) return *i;
    if (auto* d = std::get_if<double>(&a.v)) return *d;
    if (auto* s = std::get_if<std::string>(&a.v)) return *s;
    if (auto* v = std::get_if<Value>(&a.v)) return jsonOf(*v);
    if (auto* l = std::get_if<ArrayValue>(&a.v)) { Json j = Json::array(); for (const Value& v : l->items) j.push(jsonOf(v)); return j; }
    if (auto* b = std::get_if<Bytes>(&a.v)) { Json j = Json::object(); j.append("bytes", b->size()); return j; }
    return nullptr;
}
#if defined(VIEW_HAS_UI)
// {"snapshot": "form.png", "width": 800, "height": 500, "dark": true, "language": "ja", "scale": 2, "do": [{"click": "B2"}, {"at": [20, 10]}, {"type": "12"}, {"command": 407}]}
void snapshot(CliHost& h, const AreaPtr& a, const Json& j) {
    double w = j["width"].number(800), height = j["height"].number(500), k = j["scale"].number(2);
    if (w < 40 || height < 40 || w * k > 8000 || height * k > 8000 || k < 0.5 || k > 4) throw Failure{3, "A snapshot is 40 to 8000 pixels wide and high"};
    ui::Editor e(a);
    e.setViewport(w, height, k);
    e.setTheme(j["dark"].boolean(), j["contrast"].boolean());
    if (j.has("language")) e.setLanguage(j["language"].string());
    Bytes px(std::size_t(w * k) * std::size_t(height * k) * 4);
    auto frame = [&](int n) { for (int i = 0; i < n; ++i) { e.render(px.data(), int(w * k), int(height * k), std::size_t(w * k) * 4); e.run(h); } };
    using T = ui::Input::Type;
    e.handle(ui::Input{T::focusIn});
    frame(2);
    auto send = [&](ui::Input i) { e.handle(i); e.run(h); frame(1); };
    for (const Json& s : j["do"].items()) {
        ui::Input i{T::mouseMove};
        i.right = s["right"].boolean();
        i.modifiers = std::uint32_t(s["modifiers"].integer());
        if (s.has("click") || s.has("at")) {
            if (s.has("click")) {
                Range r = rangeOf(s["click"].string());
                auto c = e.cellRect({r.left, r.top});
                if (!c) throw Failure{3, "The cell is not on the screen: " + s["click"].string()};
                i.at = {c->x + c->width / 2, c->y + c->height / 2};
            } else if (s["at"].size() == 2) i.at = {s["at"].items()[0].number(), s["at"].items()[1].number()};
            send(i);
            i.clicks = s["clicks"].integer(1);
            i.type = T::mouseDown;
            send(i);
            i.type = T::mouseUp;
            send(i);
        } else if (s.has("type")) { i.type = T::text; i.text = toUtf16(s["type"].string()); send(i); }
        else if (s.has("key")) {
            static const std::map<std::string, ui::Key> keys{{"enter", ui::Key::enter}, {"tab", ui::Key::tab}, {"escape", ui::Key::escape}, {"down", ui::Key::down}, {"up", ui::Key::up}, {"left", ui::Key::left}, {"right", ui::Key::right}, {"edit", ui::Key::edit}};
            auto key = keys.find(s["key"].string());
            if (key == keys.end()) throw Failure{3, "Unknown key: " + s["key"].string()};
            i.type = T::key;
            i.key = key->second;
            send(i);
        } else if (s.has("dialog")) { std::lock_guard g(a->mutex); a->dialog = s["dialog"].integer(); }
        else if (s.has("command")) { userCommand(h, a, s["command"].integer(), 0); e.run(h); }
        frame(3);
    }
    frame(4);
    auto png = render::encodePixels(px.data(), int(w * k), int(height * k), std::size_t(w * k) * 4, k);
    if (!png || h.writeFile(j["snapshot"].string(), png.value) != Err::ok) throw Failure{4, "Cannot write " + j["snapshot"].string()};
}
#endif

using Options = std::map<std::string, std::string>;
int run(CliHost& h, const std::vector<std::string>& p, const Options& o) {
    auto text = cli::readFile(p.empty() ? "-" : p[0]);
    if (!text) throw Failure{4, "Cannot read " + (p.empty() ? "standard input" : p[0])};
    if (o.count("root")) h.root = cli::pathOf(o.at("root"));
    AreaPtr area = Registry::shared().create(Area::Kind::form);
    std::string out, all(text.value.begin(), text.value.end());
    int code = 0;
    for (std::size_t at = 0, line = 1; at < all.size(); ++line) {
        std::size_t e = std::min(all.find('\n', at), all.size());
        std::string s = trim(all.substr(at, e - at));
        at = e + 1;
        if (s.empty() || s.rfind("//", 0) == 0) continue;
        std::string where = "line " + std::to_string(line) + ": ", why;
        Json j;
        if (!json::parse(s, j, &why)) throw Failure{3, where + why};
        try {
            if (j.isObject()) {
                for (const auto& [n, v] : j["variables"].members()) h.variables[n] = valueOf(h, v);
                for (const auto& [n, v] : j["arrays"].members()) h.arrays[n] = arrayOf(h, v);
#if defined(VIEW_HAS_UI)
                if (j.has("snapshot")) snapshot(h, area, j);
#else
                if (j.has("snapshot")) throw Failure{1, "This viewctl was built without the editor"};
#endif
                continue;
            }
            const CommandInfo* c = j.size() && j.items()[0].isString() ? findCommand(j.items()[0].string()) : nullptr;
            if (!c) throw Failure{3, "No such command: " + (j.size() ? j.items()[0].dump() : s)};
            std::vector<Arg> args;
            std::size_t next = 1;
            for (std::size_t i = 0; i < c->parameters.size(); ++i) {
                const ParameterInfo& q = c->parameters[i];
                if (i == 0 && std::string_view(q.name) == "area") args.push_back({area->id});
                else if (q.dir == Dir::out) args.push_back({});
                else if (next < j.size()) args.push_back(argumentOf(h, j.items()[next++], q.kind));
                else if (q.optional || q.dir == Dir::inout) args.push_back({});
                else throw Failure{3, std::string(c->name) + ": " + q.name + " is missing"};
            }
            if (next < j.size()) throw Failure{3, std::string(c->name) + ": too many parameters"};
            CallResult r = call(h, c->selector, args);
            Json a = Json::object();
            a.append("command", c->name);
            a.append("error", std::int32_t(r.error));
            if (r.error != Err::ok) { a.append("message", errorMessage(r.error)); std::cerr << "viewctl: " << where << c->name << ": " << errorMessage(r.error) << "\n"; code = 1; }
            if (c->returns != Kind::none) a.append("result", jsonOf(r.result));
            for (const auto& [i, v] : r.outputs) a.append(c->parameters[std::size_t(i)].name, jsonOf(v));
            out += a.dump() + "\n";
        } catch (const Failure& f) { throw Failure{f.code, where + f.message}; }
    }
    if (cli::writeFile(o.count("output") ? o.at("output") : "-", Bytes(out.begin(), out.end())) != Err::ok) throw Failure{4, "Cannot write " + o.at("output")};
    return code;
}

// ---- other commands ----------------------------------------------------------------------------------------------

int validate(CliHost& h, const std::vector<std::string>& files) {
    int code = 0;
    for (const auto& f : files) {
        Json v = Json::object();
        v.append("path", f);
        try { AreaPtr a = load(h, f); v.append("valid", true); Registry::shared().destroy(a->id); }
        catch (const Failure& x) { v.append("valid", false); v.append("message", x.message); code = std::max(code, x.code); }
        std::cout << v.dump() << "\n";
    }
    return code;
}
int convert(CliHost& h, const std::vector<std::string>& p, const Options& o) {
    AreaPtr a = load(h, p[0]);
    std::int32_t f = formatOf(p[1]);
    settle(h, a);
    Result<Bytes> r;
    std::optional<Range> part;
    if (o.count("range")) part = rangeOf(o.at("range"));
    if (o.count("print") || o.count("formulas")) {
        if (f != 103) throw Usage{"--print and --formulas make a .pdf"};
        std::lock_guard g(a->mutex);
        r = renderer()->print(*a, o.count("formulas"), nullptr);
    } else if (o.count("scale")) {
        double s;
        if (f < 104 || f > 105 || !json::parseNumber(o.at("scale"), s) || s < 0.1 || s > 16) throw Usage{"--scale is 0.1 to 16, for .png and .jpg"};
        std::lock_guard g(a->mutex);
        Range all = part ? *part : a->document.used(false);
        r = renderer()->picture(*a, all.left ? all : Range{1, 1, 1, 1}, f, s);
    } else r = exportBytes(h, a, f, part ? &*part : nullptr);
    if (!r) throw Failure{1, errorMessage(r.error)};
    if (h.writeFile(p[1], r.value) != Err::ok) throw Failure{4, "Cannot write " + p[1]};
    return 0;
}

int start(const std::vector<std::string>& a) {
    static const std::set<std::string> flags{"print", "formulas"}, values{"range", "scale", "output", "root"};
    static const std::map<std::string, std::set<std::string>> allowed{{"version", {}}, {"info", {}}, {"validate", {}}, {"convert", {"range", "scale", "print", "formulas"}}, {"run", {"output", "root"}}};
    std::vector<std::string> p;
    Options o;
    for (std::size_t i = 1; i < a.size(); ++i) {
        std::string s = a[i];
        if (s == "--help" || s == "-h") { std::cout << kHelp; return 0; }
        if (s == "--version") s = "version";
        if (s.rfind("--", 0) != 0) { p.push_back(s); continue; }
        std::string k = s.substr(2);
        if (flags.count(k)) o[k] = "";
        else if (values.count(k)) { if (++i >= a.size()) throw Usage{s + " needs a value."}; o[k] = a[i]; }
        else throw Usage{"Unknown option " + s};
    }
    if (p.empty()) throw Usage{"A command is required. See viewctl --help."};
    std::string c = p[0];
    p.erase(p.begin());
    auto k = allowed.find(c);
    if (k == allowed.end()) throw Usage{"Unknown command: " + c};
    for (const auto& [n, v] : o) if (!k->second.count(n)) throw Usage{"--" + n + " is not an option of " + c + "."};
    auto count = [&](std::size_t lo, std::size_t hi) { if (p.size() < lo) throw Usage{"An argument is missing."}; if (p.size() > hi) throw Usage{"Too many arguments: " + p[hi]}; };
    render::install();
    setLocale({});
    CliHost h;
    if (c == "version") { count(0, 0); std::cout << "viewctl " << kVersion << "\n"; return 0; }
    if (c == "info") { count(1, 1); std::cout << describe(h, load(h, p[0])).dump() << "\n"; return 0; }
    if (c == "validate") { count(1, SIZE_MAX); return validate(h, p); }
    if (c == "convert") { count(2, 2); return convert(h, p, o); }
    count(0, 1);
    return run(h, p, o);
}
int guarded(const std::vector<std::string>& a) {
    cli::binaryStreams();
    try { return start(a); }
    catch (const Usage& u) { std::cerr << "viewctl: " << u.message << "\n"; return 2; }
    catch (const Failure& f) { std::cerr << "viewctl: " << f.message << "\n"; return f.code; }
    catch (const std::exception& e) { std::cerr << "viewctl: " << e.what() << "\n"; return 70; }
}

}  // namespace

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> a;
    for (int i = 0; i < argc; ++i) a.push_back(toUtf8(std::u16string_view(reinterpret_cast<const char16_t*>(argv[i]))));
    return guarded(a);
}
#else
int main(int argc, char** argv) { return guarded({argv, argv + argc}); }
#endif
