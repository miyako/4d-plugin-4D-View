// Document to Excel workbook. One pixel of 4D View is one point.
#include "Codec.h"
#include "Extension.h"
#include "Xml.h"
#include "Zip.h"
#include "core/Format.h"
#include "core/Text.h"
#include <cmath>
#include <map>
#include <unordered_map>

namespace pv {
namespace {

const char* const kMain = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
const char* const kRel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
const char* const kHead = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";

std::string num(double v) { return json::formatNumber(v); }
std::string rgb(std::int32_t c) { char b[16]; std::snprintf(b, sizeof b, "FF%06X", unsigned(c & 0xFFFFFF)); return b; }
double columnChars(double px) { return std::max(0.0, std::floor((px * 4 / 3 - 5) / 7 * 256 + 0.5) / 256); }

// What Excel does not know: 4D calls, fields and a few functions. The formula stays in our part, Excel gets the value.
bool excelCanRun(const Document& d, const Node& n) {
    if (n.op == Op::external || n.op == Op::field) return false;
    if (n.op == Op::name && d.name(n.text) == d.sheet().names.end()) return false;
    if (n.op == Op::function) {
        const Function& f = functions()[std::size_t(n.number)];
        static const char* const none[] = {"Eval4D", "Type", "FindCell", "Area", "Random"};
        for (const char* x : none) if (f.view && std::string(f.view) == x) return false;
        if (f.view && std::string(f.view) == "String" && n.args.size() > 1 && n.args[1].op != Op::text) return false;
    }
    for (const Node& a : n.args) if (!excelCanRun(d, a)) return false;
    return true;
}

// Whether Excel finds everything that a formula kept as text refers to. Other sheets, tables and names defined
// elsewhere are not in the file that we write: there the cell gets its value only.
bool standsAlone(const Document& d, const std::string& s) {
    auto letter = [](char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '\\' || static_cast<unsigned char>(c) >= 0x80; };
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (std::size_t i = 0; i < s.size();) {
        char c = s[i];
        if (c == '"') { i = s.find('"', i + 1); if (i == std::string::npos) return true; ++i; continue; }
        if (c == '!' || c == '[' || c == '\'') return false;
        if (c == '#') { while (++i < s.size() && (std::isupper(static_cast<unsigned char>(s[i])) || s[i] == '/' || digit(s[i]))) {} if (i < s.size() && (s[i] == '!' || s[i] == '?')) ++i; continue; }
        if (digit(c)) { while (i < s.size() && (digit(s[i]) || s[i] == '.')) ++i; if (i + 1 < s.size() && (s[i] == 'E' || s[i] == 'e') && (digit(s[i + 1]) || s[i + 1] == '+' || s[i + 1] == '-')) for (i += 2; i < s.size() && digit(s[i]); ++i) {} continue; }
        if (!letter(c)) { ++i; continue; }
        std::size_t from = i;
        while (i < s.size() && (letter(s[i]) || digit(s[i]) || s[i] == '.' || (s[i] == '$' && i + 1 < s.size() && digit(s[i + 1])))) ++i;
        std::string w = s.substr(from, i - from), plain;
        for (char k : w) if (k != '$') plain += k;
        if (i < s.size() && (s[i] == '(' || s[i] == '!' || s[i] == '[')) continue;                       // a function; the others end the search
        std::size_t n = 0;
        while (n < plain.size() && std::isalpha(static_cast<unsigned char>(plain[n]))) ++n;
        bool digits = n < plain.size() && std::all_of(plain.begin() + std::ptrdiff_t(n), plain.end(), digit);
        if (n && n <= 3 && (digits || (n == plain.size() && ((i < s.size() && s[i] == ':') || (from && (s[from - 1] == ':' || s[from - 1] == '$')))))) continue;       // B2, B:C
        if (lower(w) == "true" || lower(w) == "false" || w.rfind("_xl", 0) == 0 || d.name(w) != d.sheet().names.end()) continue;
        return false;
    }
    return true;
}
std::string sheetReference(const std::string& name) { std::string q = "'"; for (char c : name) { if (c == '\'') q += c; q += c; } return name == "Sheet1" ? name : q + "'"; }

struct Styles {
    const Document& d;
    std::vector<std::string> fonts, fills{"<fill><patternFill patternType=\"none\"/></fill>", "<fill><patternFill patternType=\"gray125\"/></fill>"}, borders, formats, xfs;
    std::map<std::string, std::size_t> fontMap, fillMap, borderMap, formatMap, xfMap;
    std::map<std::tuple<Style, Borders, Borders, bool, int>, std::size_t> seen;         // resolved style, edges, left and top edges, odd row, kind
    static std::size_t add(std::vector<std::string>& list, std::map<std::string, std::size_t>& map, const std::string& s) { auto [i, isNew] = map.try_emplace(s, list.size()); if (isNew) list.push_back(s); return i->second; }

    std::string font(const Style& s, std::int32_t color, bool hasColor) const {
        std::string x = "<font>";
        if (s.get(prop::bold)) x += "<b/>";
        if (s.get(prop::italic)) x += "<i/>";
        if (s.get(prop::condensed)) x += "<condense/>";
        if (s.get(prop::extended)) x += "<extend/>";
        if (s.get(prop::outline)) x += "<outline/>";
        if (s.get(prop::shadow)) x += "<shadow/>";
        if (s.get(prop::underline)) x += "<u/>";
        x += "<sz val=\"" + std::to_string(s.get(prop::size)) + "\"/>";
        x += hasColor ? "<color rgb=\"" + rgb(color) + "\"/>" : "<color theme=\"1\"/>";
        return x + "<name val=\"" + xmlEscape(d.fontName(s.get(prop::font))) + "\"/><family val=\"2\"/></font>";
    }
    static std::string edge(const char* name, const Edge& e) {
        static const char* const style[] = {"", "thin", "medium", "thick", "thick", "thick", "thick", "double", "double", "double", "double", "double", "double", "hair", "hair"};
        if (e.style <= 0) return "<" + std::string(name) + "/>";
        return "<" + std::string(name) + " style=\"" + style[std::min(e.style, 14)] + "\"><color rgb=\"" + rgb(e.color) + "\"/></" + name + ">";
    }
    std::size_t index(const Style& s, const Borders& b, const Borders& before, bool odd, const Value& v) {
        int kind = int(v.kind) * 4 + (v.kind == Value::Kind::number ? (v.number < 0 ? 1 : v.number == 0 ? 2 : 0) : 0);
        auto [i, isNew] = seen.try_emplace({s, b, before, odd, kind}, 0);
        if (!isNew) return i->second;
        std::int32_t color = odd ? prop::textOdd : prop::textEven, back = s.get(odd ? prop::backOdd : prop::backEven);
        if (v.kind == Value::Kind::number && v.number == 0) color = odd ? prop::zeroOdd : prop::zeroEven;
        if (v.kind == Value::Kind::number && v.number < 0) color = odd ? prop::minusOdd : prop::minusEven;
        std::size_t f = add(fonts, fontMap, font(s, s.get(color), s.has(color)));
        std::size_t l = back < 0 ? 0 : add(fills, fillMap, "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"" + rgb(back) + "\"/><bgColor indexed=\"64\"/></patternFill></fill>");
        std::size_t e = add(borders, borderMap, "<border>" + edge("left", before.right) + edge("right", b.right) + edge("top", before.bottom) + edge("bottom", b.bottom) + "<diagonal/></border>");
        std::string code = excelNumberFormat(d, v, s);
        std::size_t n = code == "General" ? 0 : code == "@" ? 49 : 164 + add(formats, formatMap, code);
        static const char* const hor[] = {"", "left", "center", "right"};
        static const char* const ver[] = {"", "top", "center", "bottom"};
        static const int turn[] = {0, 90, 180, 180};
        std::string x = "<xf numFmtId=\"" + std::to_string(n) + "\" fontId=\"" + std::to_string(f) + "\" fillId=\"" + std::to_string(l) + "\" borderId=\"" + std::to_string(e) + "\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\" applyFill=\"1\" applyBorder=\"1\" applyAlignment=\"1\" applyProtection=\"1\"><alignment";
        if (s.get(prop::horizontal)) x += std::string(" horizontal=\"") + hor[s.get(prop::horizontal)] + "\"";
        x += std::string(" vertical=\"") + ver[s.get(prop::vertical) ? s.get(prop::vertical) : 2] + "\"";
        if (int r = s.get(prop::rotation); r == 1 || r == 3) x += " textRotation=\"" + std::to_string(r == 1 ? 90 : turn[3]) + "\"";
        if (s.get(prop::wrap)) x += " wrapText=\"1\"";
        x += std::string("/><protection locked=\"") + (s.get(prop::locked) || s.get(prop::hidden) ? "1" : "0") + "\"" + (s.get(prop::hidden) ? " hidden=\"1\"" : "") + "/></xf>";
        std::size_t r = add(xfs, xfMap, x);
        seen[{s, b, before, odd, kind}] = r;
        return r;
    }
    std::string xml(const Style& base) const {
        std::string x = std::string(kHead) + "<styleSheet xmlns=\"" + kMain + "\">";
        if (!formats.empty()) { x += "<numFmts count=\"" + std::to_string(formats.size()) + "\">"; for (std::size_t i = 0; i < formats.size(); ++i) x += "<numFmt numFmtId=\"" + std::to_string(164 + i) + "\" formatCode=\"" + xmlEscape(formats[i]) + "\"/>"; x += "</numFmts>"; }
        auto list = [&](const char* name, const std::vector<std::string>& v) { x += "<" + std::string(name) + " count=\"" + std::to_string(v.size()) + "\">"; for (const auto& s : v) x += s; x += "</" + std::string(name) + ">"; };
        (void)base;
        list("fonts", fonts); list("fills", fills); list("borders", borders);
        x += "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>";
        list("cellXfs", xfs);
        return x + "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles><dxfs count=\"0\"/></styleSheet>";
    }
};

std::string isoDate(double seconds) {
    double d = std::floor(seconds / 86400);
    Civil c = civilFrom(std::int64_t(d));
    int s = int(seconds - d * 86400);
    char b[40];
    std::snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02dZ", c.year, c.month, c.day, s / 3600, s / 60 % 60, s % 60);
    return b;
}
std::string headerCode(const std::string& s) {                                   // 4D View's # codes in Excel's & codes
    std::string o;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') { o += "&&"; continue; }
        if (s[i] == '#' && i + 1 < s.size()) {
            if (s.compare(i + 1, 3, "∂") == 0) { o += "&D"; i += 3; continue; }
            const char* r = nullptr;
            switch (s[i + 1]) { case 'd': case 'c': case 'D': r = "&D"; break; case 'p': r = "&P"; break; case 'P': r = "&N"; break; case 'h': case 'H': r = "&T"; break; case 'F': r = "&F"; break; default: break; }
            if (r) { o += r; ++i; continue; }
        }
        o += s[i];
    }
    return o;
}

}  // namespace

std::string excelNumberFormat(const Document& d, const Value& v, const Style& s) {
    static const char* const date[] = {"mm/dd/yyyy", "mm/dd/yy", "ddd d mmm yyyy", "dddd d mmmm yyyy", "mm/dd/yyyy", "mmmm d, yyyy", "mmm d, yyyy", "dddd", "d", "mmmm", "m", "yyyy",
        "dddd d mmmm yyyy", "ddd d mmm yyyy", "mm/dd/yy", "mmmm d, yyyy", "mm/dd/yyyy", "mm/dd/yy", "mm/dd/yy", "mm/dd/yy", "mm/dd/yy", "mm/dd/yy"};
    static const char* const both[] = {"mm/dd/yy hh:mm:ss", "mm/dd/yy", "ddd d mmm yyyy", "dddd d mmmm yyyy", "mm/dd/yyyy", "mmmm d, yyyy", "mmm d, yyyy", "dddd", "d", "mmmm", "m", "yyyy",
        "dddd d mmmm yyyy h:mm AM/PM", "ddd d mmm yyyy h:mm AM/PM", "mm/dd/yy hh:mm:ss", "mmmm d, yyyy h:mm AM/PM", "mm/dd/yyyy hh:mm:ss", "hh:mm:ss", "hh:mm", "hh:mm:ss", "hh:mm", "h:mm AM/PM"};
    std::int32_t c = std::clamp(s.get(prop::formatDateTime), 0, 21);
    switch (v.kind) {
        case Value::Kind::number: return excelFormat(d.formatText(s.get(prop::formatNum)));
        case Value::Kind::date: return date[c];
        case Value::Kind::dateTime: return both[c];
        case Value::Kind::time:
            if (c == 12 || c == 13 || c == 15 || c == 21) return "h:mm AM/PM";
            if (c == 16 || c == 19) return "[h]\" hours \"m\" minutes \"s\" seconds\"";
            if (c == 20) return "[h]\" hours \"m\" minutes\"";
            return c == 18 ? "[hh]:mm" : "[hh]:mm:ss";
        case Value::Kind::text: return "@";
        default: return "General";
    }
}

Bytes writeXlsx(Document& d, const json::Value& area, const Range* part) {
    const Sheet& s = d.sheet();
    Range whole = part ? *part : d.all();
    ZipWriter zip;
    Styles styles{d, {}, {"<fill><patternFill patternType=\"none\"/></fill>", "<fill><patternFill patternType=\"gray125\"/></fill>"}, {}, {}, {}, {}, {}, {}, {}, {}, {}};
    Style base = d.sheetStyle(-1);
    styles.index(base, {{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}, true, {});              // xf 0 is the style of empty cells

    // Which cells to write: those that hold something, and those that a region or a border gives a look.
    Range used = d.used(false);
    auto grow = [&](Range r) {
        bool tall = r.top <= 1 && r.bottom >= s.rows, wide = r.left <= 1 && r.right >= s.columns;
        if (tall && wide) return;
        if (tall) r.bottom = std::max(1, used.bottom);                                // the column itself carries the style further down
        if (wide) r.right = std::max(1, used.right);
        if (r.count() > 500000) return;
        used = used.left ? Range{std::min(used.left, r.left), std::min(used.top, r.top), std::max(used.right, r.right), std::max(used.bottom, r.bottom)} : r;
    };
    for (const StyleRegion& r : s.regions) grow(r.range);
    for (const BorderRegion& r : s.borders) grow({std::max(1, r.range.left), std::max(1, r.range.top), std::min(s.columns, r.range.right + 1), std::min(s.rows, r.range.bottom + 1)});
    if (used.left) used = {std::max(used.left, whole.left), std::max(used.top, whole.top), std::min(used.right, whole.right), std::min(used.bottom, whole.bottom)};
    bool some = used.left && used.left <= used.right && used.top <= used.bottom;
    bool dense = some && used.count() <= 3000000 && !(s.regions.empty() && s.borders.empty());

    ExtensionWriter extension(d);
    std::vector<std::string> shared;
    std::unordered_map<std::string, std::size_t> sharedMap;
    struct Anchored { PicturePtr picture; Pos at; double dx, dy, w, h; };
    std::vector<Anchored> anchored;
    std::string rows;
    std::string line;
    auto cell = [&](Pos p, bool force) {
        const Cell* c = s.grid.find(p);
        Value v = d.value(p);
        Style look = d.style(p);
        Borders b = d.bordersAt(p), left = d.bordersAt({p.col - 1, p.row}), top = d.bordersAt({p.col, p.row - 1});
        std::size_t x = styles.index(look, b, {left.right, top.bottom}, p.row % 2 == 1, c && c->formula && v.kind == Value::Kind::text ? Value{} : v);   // a formula in a cell with the format Text would become a text when edited in Excel
        if (v.empty() && !(c && (c->formula || c->extra)) && !x && !force) return;
        std::string f;
        if (c && c->formula) { if (!c->formula->supported) { if (standsAlone(d, c->formula->source)) f = c->formula->source; } else if (excelCanRun(d, c->formula->root)) f = d.formulaText(p, Dialect::excel); }
        std::string text;
        line += "<c r=\"" + cellName(p) + "\"";
        if (x) line += " s=\"" + std::to_string(x) + "\"";
        switch (v.kind) {
            case Value::Kind::text:
                if (!f.empty()) { line += " t=\"str\"><f>" + xmlEscape(f) + "</f><v>" + xmlEscape(v.text()) + "</v></c>"; break; }
                { auto [i, isNew] = sharedMap.try_emplace(v.text(), shared.size()); if (isNew) shared.push_back(v.text()); line += " t=\"s\"><v>" + std::to_string(i->second) + "</v></c>"; }
                break;
            case Value::Kind::boolean: line += " t=\"b\">" + (f.empty() ? "" : "<f>" + xmlEscape(f) + "</f>") + "<v>" + (v.number != 0 ? "1" : "0") + "</v></c>"; break;
            case Value::Kind::error: {
                static const char* const known[] = {"#VALUE!", "#DIV/0!", "#REF!", "#NAME?", "#NUM!", "#N/A"};
                std::string e = errorText(v.error);
                if (std::find_if(std::begin(known), std::end(known), [&](const char* k) { return e == k; }) == std::end(known)) e = "#VALUE!";
                line += " t=\"e\">" + (f.empty() ? "" : "<f>" + xmlEscape(f) + "</f>") + "<v>" + e + "</v></c>";
                break;
            }
            case Value::Kind::none: line += f.empty() ? "/>" : "><f>" + xmlEscape(f) + "</f></c>"; break;
            case Value::Kind::picture: { line += "/>"; Rect r = d.cellRect({p.col, p.row, p.col, p.row}); if (v.picture()) anchored.push_back({v.picture(), p, 0, 0, std::min(r.width, v.picture()->width * std::min(1.0, r.height / v.picture()->height)), std::min(r.height, v.picture()->height * std::min(1.0, r.width / v.picture()->width))}); break; }
            default: line += ">" + (f.empty() ? "" : "<f>" + xmlEscape(f) + "</f>") + "<v>" + num(toSerial(v)) + "</v></c>"; break;
        }
        extension.cell(p, c, v, f);
    };
    auto row = [&](std::int32_t r) {
        const Dimension& k = s.rowDims.at(r);
        bool own = k.size >= 0 || k.hidden;
        if (line.empty() && !own) return;
        rows += "<row r=\"" + std::to_string(r) + "\"";
        rows += " ht=\"" + std::to_string(std::min(k.size >= 0 ? k.size : s.defaultHeight, 409)) + "\" customHeight=\"1\"";   // also the default height: Excel would fit the row to its text
        if (k.hidden) rows += " hidden=\"1\"";
        rows += line.empty() ? "/>" : ">" + line + "</row>";
        line.clear();
    };
    std::int32_t next = whole.top;
    auto gap = [&](std::int32_t to) { if (to > next) s.rowDims.each([&](std::int32_t a, std::int32_t b, const Dimension& k) { if (k.size < 0 && !k.hidden) return; for (std::int32_t r = std::max(a, next); r <= std::min({b, to - 1, next + 100000}); ++r) row(r); }); next = std::max(next, to); };
    if (dense || (some && s.dynamic.active())) {
        for (std::int32_t r = used.top; r <= used.bottom; ++r) { gap(r); for (std::int32_t c = used.left; c <= used.right; ++c) cell({c, r}, false); row(r); next = r + 1; }
    } else if (some) {
        std::vector<Pos> list;
        s.grid.each(used, [&](Pos p, const Cell&) { list.push_back(p); });
        for (std::size_t i = 0; i < list.size();) { std::int32_t r = list[i].row; gap(r); for (; i < list.size() && list[i].row == r; ++i) cell(list[i], false); row(r); next = r + 1; }
    }
    gap(whole.bottom + 1);

    // Columns
    std::set<std::int32_t> cuts{whole.left};
    s.columnDims.each([&](std::int32_t a, std::int32_t b, const Dimension&) { cuts.insert(a); cuts.insert(b + 1); });
    std::int32_t below = std::min(s.rows, std::max(1, some ? used.bottom + 1 : 1));
    for (const StyleRegion& r : s.regions) if (r.range.bottom >= s.rows && r.range.top <= below) { cuts.insert(r.range.left); cuts.insert(r.range.right + 1); }
    std::string cols;
    for (auto i = cuts.begin(); i != cuts.end(); ++i) {
        std::int32_t a = *i, b = std::next(i) == cuts.end() ? whole.right : *std::next(i) - 1;
        if (a > whole.right || a < whole.left) continue;
        const Dimension& k = s.columnDims.at(a);
        std::size_t x = 0;
        if (std::any_of(s.regions.begin(), s.regions.end(), [&](const StyleRegion& r) { return r.range.contains(Pos{a, below}) && r.range.contains(Pos{a, s.rows}); })) x = styles.index(d.style({a, below}), {{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}, below % 2 == 1, {});
        if (k.size < 0 && !k.hidden && !x) continue;
        cols += "<col min=\"" + std::to_string(a) + "\" max=\"" + std::to_string(std::min(b, whole.right)) + "\" width=\"" + num(columnChars(k.size < 0 ? s.defaultWidth : k.size)) + "\"";
        if (x) cols += " style=\"" + std::to_string(x) + "\"";
        if (k.hidden) cols += " hidden=\"1\"";
        cols += " customWidth=\"1\"/>";
    }
    const auto& pr = s.print.v;
    bool grid = !area["properties"]["31"].isNumber() || area["properties"]["31"].number() != 0;
    std::string x = std::string(kHead) + "<worksheet xmlns=\"" + kMain + "\" xmlns:r=\"" + kRel + "\"><sheetPr>" + (pr[10] ? "<pageSetUpPr fitToPage=\"1\"/>" : "") + "</sheetPr>";
    x += "<dimension ref=\"" + (some ? cellName({used.left, used.top}) + ":" + cellName({used.right, used.bottom}) : "A1") + "\"/>";
    x += std::string("<sheetViews><sheetView") + (grid ? "" : " showGridLines=\"0\"") + " tabSelected=\"1\" workbookViewId=\"0\"";
    if (double z = area["zoom"].number(100); z != 100) x += " zoomScale=\"" + num(std::clamp(z, 10.0, 400.0)) + "\"";
    std::string active = area["active"].string().empty() ? "A1" : area["active"].string();
    x += "><selection activeCell=\"" + xmlEscape(active) + "\" sqref=\"" + xmlEscape(active) + "\"/></sheetView></sheetViews>";
    x += "<sheetFormatPr defaultColWidth=\"" + num(columnChars(s.defaultWidth)) + "\" defaultRowHeight=\"" + std::to_string(s.defaultHeight) + "\" customHeight=\"1\"/>";
    if (!cols.empty()) x += "<cols>" + cols + "</cols>";
    x += "<sheetData>" + rows + "</sheetData>";
    if (!s.merged.empty()) { x += "<mergeCells count=\"" + std::to_string(s.merged.size()) + "\">"; for (const Range& r : s.merged) x += "<mergeCell ref=\"" + cellName({r.left, r.top}) + ":" + cellName({r.right, r.bottom}) + "\"/>"; x += "</mergeCells>"; }
    x += std::string("<printOptions") + (pr[9] ? " horizontalCentered=\"1\" verticalCentered=\"1\"" : "") + (pr[8] ? " headings=\"1\"" : "") + (pr[12] ? " gridLines=\"1\"" : "") + "/>";
    x += "<pageMargins left=\"" + num(pr[0] / 72.0) + "\" right=\"" + num(pr[2] / 72.0) + "\" top=\"" + num(pr[1] / 72.0) + "\" bottom=\"" + num(pr[3] / 72.0) + "\" header=\"0.3\" footer=\"0.3\"/>";
    x += "<pageSetup" + std::string(pr[13] == 595 || pr[14] == 595 ? " paperSize=\"9\"" : "") + " scale=\"" + std::to_string(std::clamp(pr[20], 10, 400)) + "\" orientation=\"" + (pr[19] == 1 ? "landscape" : "portrait") + "\"" + (pr[10] ? " fitToHeight=\"0\"" : "") + "/>";
    auto parts = [&](std::size_t i) { std::string t; static const char* const k[] = {"&L", "&C", "&R"}; for (std::size_t j = 0; j < 3; ++j) if (!s.print.headers[i + j].empty()) t += k[j] + headerCode(s.print.headers[i + j]); return t; };
    if (std::string h = parts(0), f = parts(3); !h.empty() || !f.empty()) x += "<headerFooter>" + (h.empty() ? "" : "<oddHeader>" + xmlEscape(h) + "</oddHeader>") + (f.empty() ? "" : "<oddFooter>" + xmlEscape(f) + "</oddFooter>") + "</headerFooter>";
    auto breaks = [&](const char* name, const Runs<Dimension>& r, std::int32_t max) { std::string t; int n = 0; r.each([&](std::int32_t a, std::int32_t b, const Dimension& k) { if (k.breakBefore) for (std::int32_t i = a; i <= b && n < 1000; ++i) if (i > 1) { t += "<brk id=\"" + std::to_string(i - 1) + "\" max=\"" + std::to_string(max) + "\" man=\"1\"/>"; ++n; } }); if (n) x += "<" + std::string(name) + " count=\"" + std::to_string(n) + "\" manualBreakCount=\"" + std::to_string(n) + "\">" + t + "</" + name + ">"; };
    breaks("rowBreaks", s.rowDims, 16383);
    breaks("colBreaks", s.columnDims, 1048575);

    // Pictures
    for (const FloatingPicture& p : s.pictures) if (p.picture && whole.contains(p.anchor)) anchored.push_back({p.picture, p.anchor, p.dx, p.dy, p.width, p.height});
    std::string drawing, drawingRels;
    std::set<std::string> kinds;
    std::map<std::string, std::string> media;                                       // sha -> name
    std::vector<std::string> originals;
    std::vector<bool> shown;
    int id = 0;
    for (const Anchored& p : anchored) {
        Bytes b = p.picture->bytes;
        std::string ext = p.picture->mime == "image/png" ? "png" : p.picture->mime == "image/jpeg" ? "jpeg" : p.picture->mime == "image/gif" ? "gif" : "";
        if (ext.empty()) { if (rasterizer()) b = rasterizer()(*p.picture, 2); else b.clear(); ext = "png"; if (b.empty()) continue; }
        std::string hash = sha256(b);
        auto [m, isNew] = media.try_emplace(hash, "image" + std::to_string(media.size() + 1) + "." + ext);
        if (isNew) { zip.add("xl/media/" + m->second, b.data(), b.size(), false); kinds.insert(ext); drawingRels += "<Relationship Id=\"rId" + std::to_string(media.size()) + "\" Type=\"" + kRel + "/image\" Target=\"../media/" + m->second + "\"/>"; }
        std::string rid = m->second.substr(5, m->second.find('.') - 5);
        ++id;
        auto emu = [](double px) { return std::to_string(std::int64_t(std::llround(px * 12700))); };
        drawing += "<xdr:oneCellAnchor><xdr:from><xdr:col>" + std::to_string(p.at.col - 1) + "</xdr:col><xdr:colOff>" + emu(p.dx) + "</xdr:colOff><xdr:row>" + std::to_string(p.at.row - 1) + "</xdr:row><xdr:rowOff>" + emu(p.dy) + "</xdr:rowOff></xdr:from><xdr:ext cx=\"" + emu(p.w) + "\" cy=\"" + emu(p.h) + "\"/><xdr:pic><xdr:nvPicPr><xdr:cNvPr id=\"" + std::to_string(id + 1) + "\" name=\"Picture " + std::to_string(id) + "\"/><xdr:cNvPicPr/></xdr:nvPicPr><xdr:blipFill><a:blip r:embed=\"rId" + rid + "\"/><a:stretch><a:fillRect/></a:stretch></xdr:blipFill><xdr:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"" + emu(p.w) + "\" cy=\"" + emu(p.h) + "\"/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></xdr:spPr></xdr:pic><xdr:clientData/></xdr:oneCellAnchor>";
    }
    if (!drawing.empty()) x += "<drawing r:id=\"rId1\"/>";
    x += "</worksheet>";

    std::string stylesXml = styles.xml(base), sheet = sheetReference(s.name);
    zip.add("xl/worksheets/sheet1.xml", x);
    zip.add("xl/styles.xml", stylesXml);
    if (!drawing.empty()) {
        zip.add("xl/worksheets/_rels/sheet1.xml.rels", std::string(kHead) + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"" + kRel + "/drawing\" Target=\"../drawings/drawing1.xml\"/></Relationships>");
        zip.add("xl/drawings/drawing1.xml", std::string(kHead) + "<xdr:wsDr xmlns:xdr=\"http://schemas.openxmlformats.org/drawingml/2006/spreadsheetDrawing\" xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:r=\"" + kRel + "\">" + drawing + "</xdr:wsDr>");
        zip.add("xl/drawings/_rels/drawing1.xml.rels", std::string(kHead) + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">" + drawingRels + "</Relationships>");
    }
    std::string sst = std::string(kHead) + "<sst xmlns=\"" + kMain + "\" uniqueCount=\"" + std::to_string(shared.size()) + "\">";
    for (const std::string& t : shared) sst += "<si><t xml:space=\"preserve\">" + xmlEscape(t) + "</t></si>";
    zip.add("xl/sharedStrings.xml", sst + "</sst>");

    std::string names;
    std::map<std::string, std::string> defined;
    auto ref = [&](const Range& r) { std::string t = sheet + "!$" + columnName(r.left) + "$" + std::to_string(r.top); return r.single() ? t : t + ":$" + columnName(r.right) + "$" + std::to_string(r.bottom); };
    if (!part) for (const NamedRange& n : s.names) {
        bool plain = !n.name.empty() && n.name.find(' ') == std::string::npos && !columnNumber(n.name) && lower(n.name) != "r" && lower(n.name) != "c";
        if (auto f = parseFormula(n.name, Dialect::excel, kMaxColumns, kMaxRows); !f || !f->supported || f->root.op != Op::name) plain = false;
        if (plain) defined[n.name] = ref(n.range);
    }
    if (s.print.area.left) defined["_xlnm.Print_Area"] = ref(s.print.area);
    std::string titles;
    if (pr[4] > 0 && pr[5] >= pr[4]) titles = sheet + "!$" + columnName(pr[4]) + ":$" + columnName(pr[5]);
    if (pr[6] > 0 && pr[7] >= pr[6]) titles += (titles.empty() ? "" : ",") + sheet + "!$" + std::to_string(pr[6]) + ":$" + std::to_string(pr[7]);
    if (!titles.empty()) defined["_xlnm.Print_Titles"] = titles;
    for (const auto& [n, r] : defined) names += "<definedName name=\"" + xmlEscape(n) + "\"" + (n[0] == '_' && n.rfind("_xlnm", 0) == 0 ? " localSheetId=\"0\"" : "") + ">" + xmlEscape(r) + "</definedName>";
    zip.add("xl/workbook.xml", std::string(kHead) + "<workbook xmlns=\"" + kMain + "\" xmlns:r=\"" + kRel + "\"><workbookPr/><bookViews><workbookView/></bookViews><sheets><sheet name=\"" + xmlEscape(s.name) + "\" sheetId=\"1\" r:id=\"rId1\"/></sheets>" + (names.empty() ? "" : "<definedNames>" + names + "</definedNames>") + "<calcPr calcId=\"191029\" fullCalcOnLoad=\"1\"" + (d.automatic ? "" : " calcMode=\"manual\"") + "/></workbook>");
    zip.add("xl/_rels/workbook.xml.rels", std::string(kHead) + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"" + kRel + "/worksheet\" Target=\"worksheets/sheet1.xml\"/><Relationship Id=\"rId2\" Type=\"" + kRel + "/styles\" Target=\"styles.xml\"/><Relationship Id=\"rId3\" Type=\"" + kRel + "/sharedStrings\" Target=\"sharedStrings.xml\"/><Relationship Id=\"rId4\" Type=\"" + kRel + "/theme\" Target=\"theme/theme1.xml\"/></Relationships>");
    zip.add("xl/theme/theme1.xml", themeXml());

    std::string types = std::string(kHead) + "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>";
    std::string rels = std::string(kHead) + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"" + kRel + "/officeDocument\" Target=\"xl/workbook.xml\"/><Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/><Relationship Id=\"rId3\" Type=\"" + kRel + "/extended-properties\" Target=\"docProps/app.xml\"/>";
    if (!part) {
        extension.finish(zip, area, stylesXml, x, kinds);
        rels += "<Relationship Id=\"rId4\" Type=\"" + std::string(kRel) + "/customXml\" Target=\"customXml/4dview/document.xml\"/>";
    }
    for (const std::string& k : kinds) types += "<Default Extension=\"" + k + "\" ContentType=\"" + (k == "svg" ? "image/svg+xml" : k == "pdf" ? "application/pdf" : "image/" + k) + "\"/>";
    types += "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/><Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/><Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/><Override PartName=\"/xl/sharedStrings.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sharedStrings+xml\"/><Override PartName=\"/xl/theme/theme1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/><Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/><Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>";
    if (!drawing.empty()) types += "<Override PartName=\"/xl/drawings/drawing1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.drawing+xml\"/>";
    const Information& i = s.info;
    zip.add("docProps/core.xml", std::string(kHead) + "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:dcterms=\"http://purl.org/dc/terms/\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"><dc:title>" + xmlEscape(i.title) + "</dc:title><dc:subject>" + xmlEscape(i.subject) + "</dc:subject><dc:creator>" + xmlEscape(i.author) + "</dc:creator><dc:description>" + xmlEscape(i.comment) + "</dc:description><dcterms:created xsi:type=\"dcterms:W3CDTF\">" + isoDate(i.created) + "</dcterms:created><dcterms:modified xsi:type=\"dcterms:W3CDTF\">" + isoDate(i.modified) + "</dcterms:modified></cp:coreProperties>");
    zip.add("docProps/app.xml", std::string(kHead) + "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\"><Application>4D View</Application><Company>" + xmlEscape(i.company) + "</Company></Properties>");
    zip.add("_rels/.rels", rels + "</Relationships>");
    zip.add("[Content_Types].xml", types + "</Types>");
    return zip.finish();
}

}  // namespace pv
