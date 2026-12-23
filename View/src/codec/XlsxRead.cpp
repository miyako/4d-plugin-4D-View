// Excel workbook to document. The active sheet is read; others are named in the warnings.
#include "Codec.h"
#include "Extension.h"
#include "Xml.h"
#include "Zip.h"
#include "core/Format.h"
#include "core/Text.h"
#include <cmath>
#include <map>

namespace pv {
namespace {

using E = XmlReader::Event;

std::int32_t integer(const std::string& s, std::int32_t other = 0) { if (s.empty()) return other; double v = std::strtod(s.c_str(), nullptr); return v >= -2147483647.0 && v <= 2147483647.0 ? std::int32_t(v) : other; }
double real(const std::string& s, double other = 0) { if (s.empty()) return other; double v = std::strtod(s.c_str(), nullptr); return std::isfinite(v) ? v : other; }
bool flag(const std::string& s, bool other = false) { return s.empty() ? other : s == "1" || s == "true"; }
// Every child element of the one that was just opened.
template <class F> void children(XmlReader& x, F fn) {
    int d = x.depth();
    for (;;) {
        E e = x.next();
        if (e == E::end || e == E::error || (e == E::close && x.depth() < d)) return;
        if (e == E::open) { int inner = x.depth(); std::string n = x.name(); fn(n); if (x.depth() >= inner) { while (x.depth() >= inner) { E k = x.next(); if (k == E::end || k == E::error) return; } } }
    }
}
template <class F> void root(const std::string& xml, F fn) { XmlReader x(xml); for (;;) { E e = x.next(); if (e == E::end || e == E::error) return; if (e == E::open) { fn(x); return; } } }

std::string resolve(const std::string& base, const std::string& target) {              // relationship target to part name
    if (!target.empty() && target[0] == '/') return target.substr(1);
    std::string dir = base.substr(0, base.rfind('/') + 1), t = target;
    while (t.rfind("../", 0) == 0) { t = t.substr(3); std::size_t i = dir.size() > 1 ? dir.rfind('/', dir.size() - 2) : std::string::npos; dir = i == std::string::npos ? "" : dir.substr(0, i + 1); }
    return dir + t;
}
struct Rel { std::string type, target; };
std::map<std::string, Rel> relations(const ZipReader& z, const std::string& part) {
    std::map<std::string, Rel> m;
    std::size_t i = part.rfind('/');
    root(z.text(part.substr(0, i + 1) + "_rels/" + part.substr(i + 1) + ".rels"), [&](XmlReader& x) { children(x, [&](const std::string&) { if (x.attribute("TargetMode") != "External") m[x.attribute("Id")] = {x.attribute("Type"), resolve(part, x.attribute("Target"))}; }); });
    return m;
}

struct Colors {
    std::vector<std::int32_t> theme{0xFFFFFF, 0, 0xE7E6E6, 0x44546A, 0x4472C4, 0xED7D31, 0xA5A5A5, 0xFFC000, 0x5B9BD5, 0x70AD47, 0x0563C1, 0x954F72};
    static std::int32_t hex(const std::string& s) { return s.size() < 6 ? 0 : std::int32_t(std::strtoul(s.substr(s.size() - 6).c_str(), nullptr, 16)); }
    void read(const std::string& xml) {
        std::vector<std::int32_t> v;
        XmlReader x(xml);
        bool in = false;
        for (E e = x.next(); e != E::end && e != E::error; e = x.next()) {
            if (x.name() == "clrScheme") { if (e == E::close) break; in = true; }
            else if (in && e == E::open && (x.name() == "srgbClr" || x.name() == "sysClr")) v.push_back(hex(x.name() == "sysClr" ? x.attribute("lastClr", "000000") : x.attribute("val")));
        }
        if (v.size() >= 12) { std::swap(v[0], v[1]); std::swap(v[2], v[3]); v.resize(12); theme = v; }
    }
    static std::int32_t indexed(int i) {
        static const std::int32_t t[56] = {0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00, 0xFF00FF, 0x00FFFF, 0x800000, 0x008000, 0x000080, 0x808000, 0x800080, 0x008080, 0xC0C0C0, 0x808080, 0x9999FF, 0x993366, 0xFFFFCC, 0xCCFFFF, 0x660066, 0xFF8080, 0x0066CC, 0xCCCCFF, 0x000080, 0xFF00FF, 0xFFFF00, 0x00FFFF, 0x800080, 0x800000, 0x008080, 0x0000FF, 0x00CCFF, 0xCCFFFF, 0xCCFFCC, 0xFFFF99, 0x99CCFF, 0xFF99CC, 0xCC99FF, 0xFFCC99, 0x3366FF, 0x33CCCC, 0x99CC00, 0xFFCC00, 0xFF9900, 0xFF6600, 0x666699, 0x969696, 0x003366, 0x339966, 0x003300, 0x333300, 0x993300, 0x993366, 0x333399, 0x333333};
        if (i < 8) return t[std::max(0, i)];
        return i < 64 ? t[i - 8] : i == 65 ? 0xFFFFFF : 0;
    }
    std::optional<std::int32_t> read(XmlReader& x) const {                                  // from the attributes of a colour element
        std::int32_t c = 0;
        if (x.has("rgb")) c = hex(x.attribute("rgb"));
        else if (x.has("theme")) { std::size_t i = std::size_t(integer(x.attribute("theme"))); if (i == 1 && !x.has("tint")) return {}; c = i < theme.size() ? theme[i] : 0; }
        else if (x.has("indexed")) { int i = integer(x.attribute("indexed")); if (i >= 64) return {}; c = indexed(i); }
        else return {};
        double tint = real(x.attribute("tint"));
        if (tint != 0) {                                                                     // on the lightness
            double r = (c >> 16 & 255) / 255.0, g = (c >> 8 & 255) / 255.0, b = (c & 255) / 255.0, hi = std::max({r, g, b}), lo = std::min({r, g, b}), l = (hi + lo) / 2, n = tint < 0 ? l * (1 + tint) : l * (1 - tint) + tint;
            auto f = [&](double v) { double s = hi == lo ? 0 : (hi - lo) / (1 - std::fabs(2 * l - 1)), m = hi == lo ? 0 : (v - l) / ((hi - lo) / 2); return std::clamp(n + m * s * (1 - std::fabs(2 * n - 1)) / 2, 0.0, 1.0); };
            c = std::int32_t(std::lround(f(r) * 255)) << 16 | std::int32_t(std::lround(f(g) * 255)) << 8 | std::int32_t(std::lround(f(b) * 255));
        }
        return c;
    }
};

const char* builtInFormat(int id) {
    switch (id) {
        case 1: return "0"; case 2: return "0.00"; case 3: return "#,##0"; case 4: return "#,##0.00"; case 9: return "0%"; case 10: return "0.00%"; case 11: return "0.00E+00"; case 12: return "# ?/?"; case 13: return "# ?\?/?\?";
        case 14: return "mm/dd/yyyy"; case 15: return "d-mmm-yy"; case 16: return "d-mmm"; case 17: return "mmm-yy"; case 18: return "h:mm AM/PM"; case 19: return "h:mm:ss AM/PM"; case 20: return "h:mm"; case 21: return "h:mm:ss"; case 22: return "m/d/yy h:mm";
        case 37: case 38: return "#,##0;(#,##0)"; case 39: case 40: return "#,##0.00;(#,##0.00)"; case 41: case 43: return "#,##0.00"; case 45: return "mm:ss"; case 46: return "[h]:mm:ss"; case 47: return "mm:ss"; case 48: return "##0.0E+0"; case 49: return "@";
        default: return "General";
    }
}
struct FormatKind { Value::Kind kind = Value::Kind::number; int code = 0; };
FormatKind classify(const std::string& f) {                                          // is it a date, and which of our codes is the closest?
    std::string s;
    bool quoted = false;
    for (std::size_t i = 0; i < f.size(); ++i) {
        char c = f[i];
        if (c == '"') { quoted = !quoted; continue; }
        if (quoted) continue;
        if (c == '\\' || c == '_' || c == '*') { ++i; continue; }
        if (c == '[') { std::size_t e = f.find(']', i); if (e == std::string::npos) break; std::string b = lower(f.substr(i + 1, e - i - 1)); if (b == "h" || b == "hh" || b == "m" || b == "mm" || b == "s" || b == "ss") s += b; i = e; continue; }
        if (c == ';') break;
        s += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    if (s.find("general") != std::string::npos) return {};
    bool ampm = s.find("am/pm") != std::string::npos || s.find("a/p") != std::string::npos;
    if (ampm) { std::size_t i = s.find("am/pm"); if (i != std::string::npos) s.erase(i, 5); else s.erase(s.find("a/p"), 3); }
    bool y = s.find('y') != std::string::npos, d = s.find('d') != std::string::npos, h = s.find('h') != std::string::npos, sec = s.find('s') != std::string::npos, m = s.find('m') != std::string::npos;
    if (!y && !d && !h && !sec && !m) return {};
    bool date = y || d || (m && !h && !sec), time = h || sec;
    int longDay = s.find("dddd") != std::string::npos ? 2 : s.find("ddd") != std::string::npos ? 1 : 0, longMonth = s.find("mmmm") != std::string::npos ? 2 : s.find("mmm") != std::string::npos ? 1 : 0;
    std::size_t dayFirst = s.find('d') < s.find('m');
    int code = 0;
    if (date) {
        if (d && !m && !y) code = longDay ? 7 : 8;
        else if (m && !d && !y) code = longMonth ? 9 : 10;
        else if (y && !d && !m) code = 11;
        else if (longDay) code = longDay == 2 ? 3 : 2;
        else if (longMonth) code = dayFirst ? 2 : longMonth == 2 ? 5 : 6;
        else code = s.find("yyyy") != std::string::npos ? 4 : 1;
        if (time) code = longDay == 2 ? 12 : longDay ? 13 : longMonth ? 15 : 14;
        return {time ? Value::Kind::dateTime : Value::Kind::date, code};
    }
    return {Value::Kind::time, ampm ? 21 : f.find("hours") != std::string::npos ? (sec ? 19 : 20) : sec ? 17 : 18};
}
std::int32_t edgeStyle(const std::string& s) {
    static const std::map<std::string, std::int32_t> m{{"thin", 1}, {"medium", 2}, {"thick", 3}, {"double", 7}, {"hair", 13}, {"dashed", 1}, {"dotted", 1}, {"dashDot", 1}, {"dashDotDot", 1}, {"mediumDashed", 2}, {"mediumDashDot", 2}, {"mediumDashDotDot", 2}, {"slantDashDot", 2}};
    auto i = m.find(s);
    return i == m.end() ? 0 : i->second;
}
struct Look { Style style; Edge left, right, top, bottom; FormatKind kind; bool any = false; };

struct Reader {
    const ZipReader& z;
    Document& d;
    Loaded& out;
    Colors colors;
    std::vector<Look> looks;
    std::vector<std::string> strings;
    std::map<Pos, std::string> formulas;
    std::vector<std::string> unsupported;
    std::set<std::string> elsewhere;                                                 // names in the workbook that are not cells of this sheet
    std::set<std::size_t> rich;                                                      // shared strings with more than one format

    void lose(const char* kind) { for (const LossKind& k : lossKinds()) if (std::string_view(k.kind) == kind && std::find(out.warnings.begin(), out.warnings.end(), k.text) == out.warnings.end()) out.warnings.push_back(k.text); }
    void sharedStrings(const std::string& xml) {
        root(xml, [&](XmlReader& x) { children(x, [&](const std::string& n) { if (n != "si") return; std::string t; bool mixed = false; children(x, [&](const std::string& k) { if (k == "t") t += x.content(); else if (k == "r") children(x, [&](const std::string& q) { if (q == "t") t += x.content(); else if (q == "rPr") mixed = true; }); }); if (mixed) rich.insert(strings.size()); strings.push_back(t); }); });
    }
    void styles(const std::string& xml) {
        std::vector<Style> fonts;
        std::vector<std::optional<std::int32_t>> fills;
        std::vector<std::array<Edge, 4>> borders;
        std::map<int, std::string> formats;
        root(xml, [&](XmlReader& x) { children(x, [&](const std::string& part) {
            if (part == "numFmts") children(x, [&](const std::string&) { formats[integer(x.attribute("numFmtId"))] = x.attribute("formatCode"); });
            else if (part == "fonts") children(x, [&](const std::string&) {
                Style s;
                children(x, [&](const std::string& n) {
                    bool on = flag(x.attribute("val"), true);
                    if (n == "b") s.set(prop::bold, on); else if (n == "i") s.set(prop::italic, on);
                    else if (n == "u") s.set(prop::underline, x.attribute("val") != "none");
                    else if (n == "outline") s.set(prop::outline, on); else if (n == "shadow") s.set(prop::shadow, on);
                    else if (n == "condense") s.set(prop::condensed, on); else if (n == "extend") s.set(prop::extended, on);
                    else if (n == "sz") s.set(prop::size, std::clamp(integer(x.attribute("val"), 11), 1, 1000));
                    else if (n == "name") s.set(prop::font, d.fontId(x.attribute("val", "Arial")));
                    else if (n == "color") { if (auto c = colors.read(x)) for (int p : {prop::textEven, prop::textOdd}) s.set(p, *c); }
                });
                fonts.push_back(s);
            });
            else if (part == "fills") children(x, [&](const std::string&) {
                std::optional<std::int32_t> c;
                children(x, [&](const std::string& n) {
                    if (n == "patternFill") { std::string type = x.attribute("patternType", "none"); children(x, [&](const std::string& k) { if (k == "fgColor" && type != "none") c = colors.read(x).value_or(type == "solid" ? 0xFFFFFF : 0xC0C0C0); }); if (type == "gray125") c.reset(); }
                    else if (n == "gradientFill") children(x, [&](const std::string&) { children(x, [&](const std::string&) { if (!c) c = colors.read(x); }); });
                });
                fills.push_back(c);
            });
            else if (part == "borders") children(x, [&](const std::string&) {
                std::array<Edge, 4> e;
                children(x, [&](const std::string& n) {
                    std::size_t i = n == "left" || n == "start" ? 0 : n == "right" || n == "end" ? 1 : n == "top" ? 2 : n == "bottom" ? 3 : 4;
                    if (i > 3) return;
                    if (std::int32_t s = edgeStyle(x.attribute("style"))) { e[i] = {s, 0}; children(x, [&](const std::string&) { e[i].color = colors.read(x).value_or(0); }); }
                });
                borders.push_back(e);
            });
            else if (part == "cellXfs") children(x, [&](const std::string&) {
                Look l;
                std::size_t f = std::size_t(integer(x.attribute("fontId"))), g = std::size_t(integer(x.attribute("fillId"))), b = std::size_t(integer(x.attribute("borderId")));
                int id = integer(x.attribute("numFmtId"));
                if (f < fonts.size()) l.style = fonts[f];
                if (g < fills.size() && fills[g]) for (int p : {prop::backEven, prop::backOdd}) l.style.set(p, *fills[g]);
                if (b < borders.size()) { l.left = borders[b][0]; l.right = borders[b][1]; l.top = borders[b][2]; l.bottom = borders[b][3]; }
                std::string code = formats.count(id) ? formats[id] : builtInFormat(id);
                l.kind = classify(code);
                if (l.kind.kind != Value::Kind::number) l.style.set(prop::formatDateTime, l.kind.code);
                else if (code != "General" && code != "@") l.style.set(prop::formatNum, number(code));
                bool locked = true, hidden = false;
                children(x, [&](const std::string& n) {
                    if (n == "alignment") {
                        std::string h = x.attribute("horizontal"), v = x.attribute("vertical");
                        if (int k = h == "left" ? 1 : h == "center" || h == "centerContinuous" ? 2 : h == "right" ? 3 : 0) l.style.set(prop::horizontal, k);
                        l.style.set(prop::vertical, v == "top" ? 1 : v == "center" ? 2 : 3);
                        int r = integer(x.attribute("textRotation"));
                        if (r) l.style.set(prop::rotation, r == 255 || r > 90 ? 3 : r > 45 ? 1 : 0);
                        if (flag(x.attribute("wrapText"))) l.style.set(prop::wrap, 1);
                    } else if (n == "protection") { locked = flag(x.attribute("locked"), true); hidden = flag(x.attribute("hidden")); }
                });
                (void)locked;                                                         // applies only when the sheet is protected; see sheetProtection
                if (locked) l.style.set(prop::locked, 1);
                if (hidden) l.style.set(prop::hidden, 1);
                looks.push_back(l);
            });
        }); });
    }
    std::int32_t number(const std::string& code) {                                    // one of our own formats when Excel's text is the same
        for (const auto& [i, f] : d.sheet().formats) if (excelFormat(f) == code) return i;
        return d.formatId("[x]" + code);
    }
    static Pos position(const std::string& s) { std::size_t i = 0; while (i < s.size() && s[i] >= 'A') ++i; return {columnNumber(s.substr(0, i)), integer(s.substr(i))}; }
    static Range area(const std::string& s) { std::string t; for (char c : s) if (c != '$') t += c; std::size_t i = t.find(':'); Pos a = position(t.substr(0, i)), b = i == std::string::npos ? a : position(t.substr(i + 1)); return {std::min(a.col, b.col), std::min(a.row, b.row), std::max(a.col, b.col), std::max(a.row, b.row)}; }

    void look(Pos p, std::size_t i, bool protect) {
        if (i >= looks.size() || !d.valid(p)) return;
        const Look& l = looks[i];
        Style s = l.style;
        if (!protect) { s.clear(prop::locked); s.clear(prop::hidden); }
        const Style& base = looks[0].style;                                           // what Normal already says needs no copy
        for (int k = 0; k < prop::count; ++k) if (s.has(k) && base.has(k) && s.get(k) == base.get(k) && k != prop::locked && k != prop::hidden && k != prop::vertical) s.clear(k);
        if (!s.has(prop::vertical) || s.get(prop::vertical) == 3) s.set(prop::vertical, 3);
        if (s.mask) d.edit().grid.at(p).style = d.styleIndex(s);
        auto edge = [&](Pos q, bool right, Edge e) {
            if (e.style <= 0) return;
            if (q.col < 1 || q.row < 1) { BorderFrame f; f.e[right ? 0 : 1] = e; d.setBorders({p.col, p.row, p.col, p.row}, f); return; }
            Cell& c = d.edit().grid.at(q);
            Borders b = c.border >= 0 ? d.pooledBorders(c.border) : Borders{};
            (right ? b.right : b.bottom) = e;
            c.border = d.borderIndex(b);
        };
        edge(p, true, l.right);
        edge(p, false, l.bottom);
        edge({p.col - 1, p.row}, true, l.left);
        edge({p.col, p.row - 1}, false, l.top);
    }

    void sheet(const std::string& xml, bool intact, bool date1904) {
        Sheet& s = d.edit();
        bool protect = xml.find("<sheetProtection") != std::string::npos && xml.find("sheet=\"1\"") != std::string::npos;
        if (intact) protect = true;
        std::map<int, std::pair<Pos, std::string>> sharedFormulas;
        std::string dimension;
        std::int32_t lastRow = 0;
        root(xml, [&](XmlReader& x) { children(x, [&](const std::string& part) {
            if (part == "sheetViews") children(x, [&](const std::string&) {
                json::Value v = json::Value::object();
                if (x.attribute("showGridLines") == "0") { json::Value p = json::Value::object(); p.append("31", 0); p.append("32", 0); v.append("properties", p); }
                if (x.has("zoomScale")) v.append("zoom", real(x.attribute("zoomScale"), 100));
                children(x, [&](const std::string& n) { if (n == "selection" && x.has("activeCell")) v.set("active", x.attribute("activeCell")); else if (n == "pane" && x.attribute("state").rfind("frozen", 0) == 0) lose("frozen"); });
                if (!intact) out.area = v;
            });
            else if (part == "sheetFormatPr" && !intact) {
                if (double h = real(x.attribute("defaultRowHeight")); h > 0) s.defaultHeight = std::clamp(int(std::lround(h)), 1, 409);
                double w = real(x.attribute("defaultColWidth"), real(x.attribute("baseColWidth"), 8) + 0.83);
                s.defaultWidth = std::clamp(int(std::lround((w * 7 + 5) * 3 / 4)), 1, 2000);
            }
            else if (part == "cols" && !intact) children(x, [&](const std::string&) {
                if (integer(x.attribute("outlineLevel"))) lose("outline");
                std::int32_t a = integer(x.attribute("min")), b = std::min(integer(x.attribute("max")), s.columns);
                if (a < 1 || b < a) return;
                int w = x.has("width") ? std::clamp(int(std::lround((real(x.attribute("width")) * 7 + 5) * 3 / 4)), 0, 2000) : -1;
                bool hidden = flag(x.attribute("hidden"));
                if (w != s.defaultWidth || hidden) s.columnDims.change(a, b, [&](Dimension& k) { k.size = w == s.defaultWidth ? -1 : w; k.hidden = hidden; });
                std::size_t i = std::size_t(integer(x.attribute("style")));
                if (i && i < looks.size()) { Style k = looks[i].style; if (!protect) { k.clear(prop::locked); k.clear(prop::hidden); } if (k.mask) s.regions.push_back({{a, 1, b, s.rows}, k}); }
            });
            else if (part == "sheetData") children(x, [&](const std::string&) {
                std::int32_t r = integer(x.attribute("r"), lastRow + 1), col = 0;
                lastRow = r;
                if (r < 1 || r > s.rows) { x.skip(); return; }
                if (!intact) {
                    if (integer(x.attribute("outlineLevel"))) lose("outline");
                    bool hidden = flag(x.attribute("hidden"));
                    int h = x.has("ht") ? std::clamp(int(std::lround(real(x.attribute("ht")))), 0, 409) : -1;
                    if (h == s.defaultHeight) h = -1;
                    if (h >= 0 || hidden) s.rowDims.change(r, r, [&](Dimension& k) { k.size = h; k.hidden = hidden; });
                }
                children(x, [&](const std::string&) {
                    Pos p = x.has("r") ? position(x.attribute("r")) : Pos{col + 1, r};
                    col = p.col;
                    std::string type = x.attribute("t", "n"), v, f, inline_;
                    std::size_t style = std::size_t(integer(x.attribute("s")));
                    bool hasFormula = false, hasValue = false, array = false;
                    int si = -1;
                    children(x, [&](const std::string& n) {
                        if (n == "v") { v = x.content(); hasValue = true; }
                        else if (n == "f") { hasFormula = true; array = x.attribute("t") == "array" || x.attribute("t") == "dataTable"; if (x.attribute("t") == "shared") si = integer(x.attribute("si"), -1); f = x.content(); }
                        else if (n == "is") children(x, [&](const std::string& k) { if (k == "t") inline_ += x.content(); else if (k == "r") children(x, [&](const std::string& q) { if (q == "t") inline_ += x.content(); else if (q == "rPr") lose("rich"); }); });
                    });
                    if (!d.valid(p)) return;
                    Value value;
                    if (type == "s") { std::size_t i = std::size_t(integer(v, -1)); if (i < strings.size()) value = Value::ofText(strings[i]); if (rich.count(i)) lose("rich"); }
                    else if (type == "str") value = Value::ofText(v);
                    else if (type == "inlineStr") value = Value::ofText(inline_);
                    else if (type == "b") value = Value::ofBool(v == "1" || v == "true");
                    else if (type == "e") { FormulaError e = FormulaError::value; for (int i = 1; i <= int(FormulaError::unsupported); ++i) if (v == errorText(FormulaError(i))) e = FormulaError(i); value = Value::ofError(e); }
                    else if (type == "d") { Typed t = recognise(v.substr(0, 10)); if (t.kind == Typed::date) value = Value::ofDate(t.value); }
                    else if (hasValue && !v.empty()) {
                        double n = real(v);
                        Value::Kind k = style < looks.size() ? looks[style].kind.kind : Value::Kind::number;
                        if (date1904 && (k == Value::Kind::date || k == Value::Kind::dateTime)) n += 1462;
                        if (k == Value::Kind::date && n != std::floor(n)) k = Value::Kind::dateTime;
                        value = k == Value::Kind::number ? Value::of(n) : k == Value::Kind::date && n == 0 ? Value::ofDate(kNullDate) : fromSerial(n, k);
                    }
                    if (value.kind != Value::Kind::none || hasFormula) {
                        Cell& c = s.grid.at(p);
                        c.value = value;
                        if (hasFormula) {
                            if (si >= 0) {
                                if (!f.empty()) sharedFormulas[si] = {p, f};
                                else if (auto i = sharedFormulas.find(si); i != sharedFormulas.end()) { auto g = parseFormula(i->second.second, Dialect::excel, s.columns, s.rows); if (g && g->supported) { Formula m = moved(*g, p.col - i->second.first.col, p.row - i->second.first.row, s.columns, s.rows); f = printFormula(m, Dialect::excel); } }
                            }
                            if (!f.empty()) {
                                auto g = parseFormula(f, Dialect::excel, s.columns, s.rows);
                                if (array) g->supported = false;
                                if (!elsewhere.empty()) visitRefs(g->root, [&](const Node& n) { if (n.op == Op::name && elsewhere.count(lower(n.text))) g->supported = false; });
                                if (!g->supported) unsupported.push_back(cellName(p));
                                c.formula = std::make_shared<const Formula>(std::move(*g));
                                formulas[p] = f;
                            }
                        }
                    }
                    if (!intact && style) look(p, style, protect);
                });
            });
            else if (part == "mergeCells") children(x, [&](const std::string&) { Range r = area(x.attribute("ref")); if (d.valid(r) && !r.single() && s.merged.size() < 100000) s.merged.push_back(r); });
            else if (part == "printOptions" && !intact) { s.print.v[9] = flag(x.attribute("horizontalCentered")); s.print.v[8] = flag(x.attribute("headings")); s.print.v[12] = flag(x.attribute("gridLines")); }
            else if (part == "pageMargins" && !intact) { const char* n[] = {"left", "top", "right", "bottom"}; for (std::size_t i = 0; i < 4; ++i) s.print.v[i] = std::clamp(int(std::lround(real(x.attribute(n[i]), 0.5) * 72)), 0, 2000); }
            else if (part == "pageSetup" && !intact) { s.print.v[20] = std::clamp(integer(x.attribute("scale"), 100), 10, 400); s.print.v[19] = x.attribute("orientation") == "landscape"; if (x.attribute("paperSize") == "9") { s.print.v[13] = 595; s.print.v[14] = 842; } }
            else if (part == "sheetPr" && !intact) children(x, [&](const std::string& n) { if (n == "pageSetUpPr") s.print.v[10] = flag(x.attribute("fitToPage")); else if (n == "tabColor") lose("tab"); });
            else if (part == "headerFooter" && !intact) children(x, [&](const std::string& n) { if (n == "oddHeader" || n == "oddFooter") header(x.content(), n == "oddHeader" ? 0 : 3); });
            else if ((part == "rowBreaks" || part == "colBreaks") && !intact) children(x, [&](const std::string&) { std::int32_t i = integer(x.attribute("id")) + 1; bool rows = part == "rowBreaks"; if (i > 1 && i <= (rows ? s.rows : s.columns)) (rows ? s.rowDims : s.columnDims).change(i, i, [](Dimension& k) { k.breakBefore = true; }); });
            else if (part == "conditionalFormatting") lose("conditional");
            else if (part == "dataValidations") lose("validation");
            else if (part == "autoFilter") lose("filter");
            else if (part == "tableParts") { if (x.attribute("count") != "0") lose("tables"); }
            else if (part == "hyperlinks") lose("links");
            else if (part == "sheetProtection" && x.attribute("sheet") == "1") lose("protection");
        }); });
    }
    void header(const std::string& t, std::size_t at) {
        std::size_t to = at + 1;
        for (std::size_t i = 0; i < t.size(); ++i) {
            std::string& s = d.edit().print.headers[to];
            if (t[i] != '&' || i + 1 >= t.size()) { s += t[i]; continue; }
            char c = t[++i];
            if (c == 'L') to = at; else if (c == 'C') to = at + 1; else if (c == 'R') to = at + 2;
            else if (c == 'D') s += "#c"; else if (c == 'T') s += "#h"; else if (c == 'P') s += "#p"; else if (c == 'N') s += "#P"; else if (c == 'F' || c == 'A') s += "#F"; else if (c == '&') s += '&';
            else if (c == '"') { i = t.find('"', i + 1); if (i == std::string::npos) return; }                         // a font
            else if (c >= '0' && c <= '9') { while (i + 1 < t.size() && t[i + 1] >= '0' && t[i + 1] <= '9') ++i; }       // a size
        }
    }
    void drawing(const std::string& part) {
        auto rels = relations(z, part);
        std::map<std::string, PicturePtr> media;
        root(z.text(part), [&](XmlReader& x) { children(x, [&](const std::string& kind) {
            FloatingPicture p;
            Pos to{};
            double toX = 0, toY = 0, w = 0, h = 0;
            std::string id;
            std::string edit = x.attribute("editAs", "twoCell");
            int level = x.depth();
            bool shape = false;
            Pos* at = &p.anchor;
            double *dx = &p.dx, *dy = &p.dy;
            for (E e = x.next(); e != E::end && e != E::error && x.depth() >= level; e = x.next()) {
                if (e != E::open) continue;
                const std::string n = x.name();
                if (n == "from") { at = &p.anchor; dx = &p.dx; dy = &p.dy; }
                else if (n == "to") { at = &to; dx = &toX; dy = &toY; }
                else if (n == "col" || n == "row" || n == "colOff" || n == "rowOff") { double v = real(x.content()); if (n == "col") at->col = std::int32_t(v) + 1; else if (n == "row") at->row = std::int32_t(v) + 1; else (n == "colOff" ? *dx : *dy) = v / 12700; }
                else if (n == "ext" && x.has("cx")) { w = real(x.attribute("cx")) / 12700; h = real(x.attribute("cy")) / 12700; }
                else if (n == "sp" || n == "cxnSp") shape = true;
                else if (n == "blip" && id.empty()) id = x.attribute("r:embed");
            }
            if (shape) lose("shapes");
            auto r = rels.find(id);
            if (r == rels.end() || !d.valid(p.anchor)) return;
            auto [m, isNew] = media.try_emplace(r->second.target, nullptr);
            Bytes b;
            if (isNew && z.read(r->second.target, b)) m->second = makePicture(std::move(b));
            if (!m->second) { out.warnings.push_back("A picture in a format that is not supported was left out"); return; }
            p.picture = m->second;
            if (kind == "twoCellAnchor" && d.valid(to)) { w = d.columnLeft(to.col) + toX - d.columnLeft(p.anchor.col) - p.dx; h = d.rowTop(to.row) + toY - d.rowTop(p.anchor.row) - p.dy; }
            p.width = w > 0 ? w : m->second->width;
            p.height = h > 0 ? h : m->second->height;
            p.fixedSize = edit != "twoCell" || kind != "twoCellAnchor";
            d.edit().pictures.push_back(std::move(p));
        }); });
    }
};

}  // namespace

const std::vector<LossKind>& lossKinds() {
    static const std::vector<LossKind> v{
        {"sheets", "Only the active sheet was read"},
        {"formulas", "Formulas kept with their last value"},
        {"conditional", "Conditional formats were not read"},
        {"validation", "Data validation was not read"},
        {"picture", "A picture in a format that is not supported was left out"},
        {"charts", "Charts were not read"},
        {"comments", "Comments were not read"},
        {"pivots", "Pivot tables were read as plain cells"},
        {"frozen", "Frozen panes were not read"},
        {"filter", "The filter was not read"},
        {"tables", "Tables were read as plain cells"},
        {"links", "Hyperlinks were not read"},
        {"outline", "Outline levels were not read"},
        {"protection", "The protection of the sheet is not saved again"},
        {"tab", "The color of the sheet tab was not read"},
        {"rich", "Mixed formats inside a cell were not read"},
        {"shapes", "Shapes and text boxes were not read"},
        {"sparklines", "Sparklines were not read"},
        {"macros", "Macros were not read"},
        {"cell", "Dropped, because the cell changed in another application"},
        {"columns", "The linked columns were dropped, because their cells changed in another application"},
        {"sylk", "SYLK formulas are read as values"},
        {"outside", "Cells outside the sheet were left out"},
        {"later", "The 4D View part of this workbook was written by a later version and was not read"},
        {"damaged", "The 4D View part of this workbook is damaged and was not read"},
    };
    return v;
}
Loaded readXlsx(const Bytes& bytes, Document& d) {
    Loaded out;
    ZipReader z;
    if (bytes.size() > 8 && bytes[0] == 0xD0 && bytes[1] == 0xCF && bytes[2] == 0x11 && bytes[3] == 0xE0) {
        // An OLE file: a protected workbook, or the old XLS format.
        std::string s(bytes.begin(), bytes.end());
        std::string mark;
        for (char c : std::string("EncryptedPackage")) { mark += c; mark += '\0'; }
        out.error = s.find(mark) != std::string::npos ? Err::encrypted : Err::unsupportedWorkbook;
        return out;
    }
    switch (z.open(bytes)) {
        case ZipReader::Status::ok: break;
        case ZipReader::Status::encrypted: out.error = Err::encrypted; return out;
        case ZipReader::Status::damaged: out.error = Err::damaged; return out;
        case ZipReader::Status::notZip: out.error = Err::unsupportedWorkbook; return out;
    }
    std::string book;
    root(z.text("_rels/.rels"), [&](XmlReader& x) { children(x, [&](const std::string&) { std::string t = x.attribute("Type"); if (t.size() > 15 && t.compare(t.size() - 15, 15, "/officeDocument") == 0) book = resolve("", x.attribute("Target")); }); });
    if (book.empty() || !z.has(book)) { out.error = Err::unsupportedWorkbook; return out; }
    auto rels = relations(z, book);
    struct Entry { std::string name, part; };
    std::vector<Entry> sheets;
    std::vector<std::tuple<std::string, std::string, int>> names;
    std::size_t active = 0;
    bool date1904 = false, manual = false;
    root(z.text(book), [&](XmlReader& x) {
        if (x.name() != "workbook") return;
        children(x, [&](const std::string& n) {
            if (n == "workbookPr") date1904 = flag(x.attribute("date1904"));
            else if (n == "bookViews") children(x, [&](const std::string&) { active = std::size_t(std::max(0, integer(x.attribute("activeTab")))); });
            else if (n == "sheets") children(x, [&](const std::string&) { sheets.push_back({x.attribute("name"), rels[x.attribute("r:id")].target}); });
            else if (n == "definedNames") children(x, [&](const std::string&) { std::string k = x.attribute("name"); int local = integer(x.attribute("localSheetId"), -1); names.push_back({k, x.content(), local}); });
            else if (n == "calcPr") manual = x.attribute("calcMode") == "manual";
        });
    });
    if (sheets.empty()) { out.error = Err::unsupportedWorkbook; return out; }
    if (active >= sheets.size() || sheets[active].part.find("worksheets/") == std::string::npos) { active = 0; while (active < sheets.size() && sheets[active].part.find("chartsheets/") != std::string::npos) ++active; }
    if (active >= sheets.size() || !z.has(sheets[active].part)) { out.error = Err::damaged; return out; }
    std::string stylesXml, sharedXml, themePart, sheetXml;
    for (const auto& [id, r] : rels) { auto is = [&](const char* t) { std::string k = std::string("/") + t; return r.type.size() > k.size() && r.type.compare(r.type.size() - k.size(), k.size(), k) == 0; }; if (is("styles")) stylesXml = z.text(r.target); else if (is("sharedStrings")) sharedXml = z.text(r.target); else if (is("theme")) themePart = r.target; }
    Bytes raw;
    if (!z.read(sheets[active].part, raw)) { out.error = Err::damaged; return out; }
    sheetXml.assign(raw.begin(), raw.end());
    { XmlReader x(sheetXml); E e; do e = x.next(); while (e != E::end && e != E::error); if (e == E::error) { out.error = Err::damaged; return out; } }

    json::Value ext;
    bool intact = extensionIntact(z, ext, stylesXml, sheetXml, out);

    // The size of the sheet: ours when it is known, otherwise the default, larger when the cells need it.
    std::int32_t columns = kDefaultColumns, rows = kDefaultRows;
    if (ext.isObject()) { columns = std::clamp(ext["document"]["columns"].integer(columns), 1, kMaxColumns); rows = std::clamp(ext["document"]["rows"].integer(rows), 1, kMaxRows); }
    std::int32_t needRow = 0, needColumn = 0;
    for (std::size_t i = 0; (i = sheetXml.find("<c r=\"", i)) != std::string::npos;) { i += 6; Pos p = Reader::position(sheetXml.substr(i, std::min<std::size_t>(12, sheetXml.find('"', i) - i))); needColumn = std::max(needColumn, p.col); needRow = std::max(needRow, p.row); }
    columns = std::clamp(needColumn, columns, kMaxColumns);
    rows = std::clamp(needRow, rows, kMaxRows);
    d.reset(columns, rows);
    d.edit().name = sheets[active].name;
    d.automatic = !manual;
    for (const auto& k : sheets) out.sheets.push_back(k.name);
    Reader r{z, d, out, {}, {}, {}, {}, {}, {}, {}};
    if (!themePart.empty()) r.colors.read(z.text(themePart));
    r.sharedStrings(sharedXml);
    r.styles(stylesXml);
    if (!intact && !r.looks.empty()) {                                              // Normal becomes the style sheet Cells
        Style base = r.looks[0].style;
        base.clear(prop::locked);
        base.clear(prop::hidden);
        for (StyleSheet& s : d.edit().sheets) if (s.id == -1) { s.style = base; if (!s.style.has(prop::vertical)) s.style.set(prop::vertical, 3); }
    }
    auto own = [&](std::string t, std::string& cells) {                             // Sheet!$A$1 of this sheet
        std::size_t i = t.rfind('!');
        if (i == std::string::npos) return false;
        std::string n = t.substr(0, i);
        if (n.size() > 1 && n[0] == '\'') { n = n.substr(1, n.size() - 2); for (std::size_t k = 0; (k = n.find("''", k)) != std::string::npos; ++k) n.erase(k, 1); }
        cells = t.substr(i + 1);
        return n == sheets[active].name;
    };
    for (const auto& [n, value, local] : names) { std::string cells; if (n.rfind("_xlnm", 0) != 0 && !(own(value, cells) && d.valid(Reader::area(cells)))) r.elsewhere.insert(lower(n)); }
    r.sheet(sheetXml, intact, date1904);
    if (!r.unsupported.empty()) out.warnings.push_back("Formulas kept with their last value: " + std::to_string(r.unsupported.size()) + " (" + r.unsupported[0] + (r.unsupported.size() > 1 ? "..." : "") + ")");
    if (sheets.size() > 1) out.warnings.push_back("Only the active sheet was read: " + sheets[active].name + " (1/" + std::to_string(sheets.size()) + ")");
    bool charts = false, comments = false, pivots = false;
    for (const std::string& n : z.names()) { charts = charts || n.rfind("xl/charts/", 0) == 0; comments = comments || n.rfind("xl/comments", 0) == 0; pivots = pivots || n.rfind("xl/pivotTables/", 0) == 0; }
    if (charts) r.lose("charts");
    if (comments) r.lose("comments");
    if (pivots) r.lose("pivots");
    if (z.has("xl/vbaProject.bin")) r.lose("macros");
    if (sheetXml.find("sparklineGroup") != std::string::npos) r.lose("sparklines");
    for (const auto& [n, value, local] : names) {
        std::string cells;
        if (n == "_xlnm.Print_Area" && std::size_t(local) == active && own(value.substr(0, value.find(',')), cells)) { Range a = Reader::area(cells); if (d.valid(a) && !intact) d.edit().print.area = a; continue; }
        if (n == "_xlnm.Print_Titles" && std::size_t(local) == active && !intact) {
            std::string rest = value;
            while (!rest.empty()) {
                std::size_t i = rest.find(',');
                if (own(rest.substr(0, i), cells)) { std::string t; for (char c : cells) if (c != '$') t += c; std::size_t k = t.find(':'); std::string a = t.substr(0, k), b = k == std::string::npos ? a : t.substr(k + 1); auto& v = d.edit().print.v; if (columnNumber(a)) { v[4] = columnNumber(a); v[5] = columnNumber(b); } else { v[6] = integer(a); v[7] = integer(b); } }
                rest = i == std::string::npos ? "" : rest.substr(i + 1);
            }
            continue;
        }
        if (n.rfind("_xlnm", 0) == 0) continue;
        if (own(value, cells)) { Range a = Reader::area(cells); if (d.valid(a)) d.edit().names.push_back({n, a}); }
    }
    for (const auto& [id, k] : relations(z, sheets[active].part)) if (!intact && k.type.size() > 8 && k.type.compare(k.type.size() - 8, 8, "/drawing") == 0) { d.replaced(); r.drawing(k.target); }
    root(z.text("docProps/core.xml"), [&](XmlReader& x) { children(x, [&](const std::string& n) {
        Information& i = d.edit().info;
        auto date = [&](const std::string& t) { double s = 0; if (t.size() >= 19) { Typed a = recognise(t.substr(0, 10)), b = recognise(t.substr(11, 8)); if (a.kind == Typed::date && b.kind == Typed::time) s = a.value * 86400 + b.value; } return s; };
        if (n == "title") i.title = x.content(); else if (n == "subject") i.subject = x.content(); else if (n == "creator") i.author = x.content(); else if (n == "description") i.comment = x.content();
        else if (n == "created") i.created = date(x.content()); else if (n == "modified") i.modified = date(x.content());
    }); });
    root(z.text("docProps/app.xml"), [&](XmlReader& x) { children(x, [&](const std::string& n) { if (n == "Company") d.edit().info.company = x.content(); }); });

    // Imported values stay until something they depend on changes; the formulas that have none are calculated.
    ExtensionInput in{z, std::move(r.formulas), stylesXml, sheetXml};
    if (ext.isObject()) { d.replaced(); applyExtension(ext, intact, in, d, out); }
    d.replaced();
    d.clearUndo();
    d.modified = false;
    return out;
}

}  // namespace pv
