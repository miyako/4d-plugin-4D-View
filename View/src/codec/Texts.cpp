// CSV, tab-separated text, SYLK, HTML and the private clipboard format.
#include "Codec.h"
#include "Extension.h"
#include "Xml.h"
#include "core/Format.h"
#include "core/Text.h"
#include <cmath>

namespace pv {

static Range clipped(Document& d, Range r) {                                          // no trailing blank rows and columns
    Range u = d.used();
    if (!u.left) return {r.left, r.top, r.left, r.top};
    r.right = std::max(r.left, std::min(r.right, u.right));
    r.bottom = std::max(r.top, std::min(r.bottom, u.bottom));
    return r;
}
static std::string fromBytes(const Bytes& b) {                                        // UTF-8 or UTF-16 with a mark; Latin-1 when it is not UTF-8
    if (b.size() >= 2 && ((b[0] == 0xFF && b[1] == 0xFE) || (b[0] == 0xFE && b[1] == 0xFF))) {
        std::u16string s;
        bool little = b[0] == 0xFF;
        for (std::size_t i = 2; i + 1 < b.size(); i += 2) s += char16_t(little ? b[i] | b[i + 1] << 8 : b[i] << 8 | b[i + 1]);
        return toUtf8(s);
    }
    std::string s(b.begin(), b.end());
    if (s.rfind("\xEF\xBB\xBF", 0) == 0) return s.substr(3);
    if (validUtf8(s)) return s;
    std::string o;
    for (unsigned char c : s) appendUtf8(o, c);
    return o;
}
static std::string plain(Document& d, Pos p) {                                        // a value that can be read back
    Value v = d.value(p);
    switch (v.kind) {
        case Value::Kind::number: { std::string s = json::formatNumber(v.number); if (locale().decimal != '.') for (char& c : s) if (c == '.') c = locale().decimal; return s; }
        case Value::Kind::date: { if (v.number == kNullDate) return ""; Civil c = civilFrom(std::int64_t(v.number)); char b[32]; std::snprintf(b, sizeof b, "%04d-%02d-%02d", c.year, c.month, c.day); return b; }
        case Value::Kind::time: return formatDateTime(0, v.number, false, true, 17);
        case Value::Kind::dateTime: { double day = std::floor(v.number / 86400); Civil c = civilFrom(std::int64_t(day)); char b[32]; std::snprintf(b, sizeof b, "%04d-%02d-%02d ", c.year, c.month, c.day); return b + formatDateTime(0, v.number - day * 86400, false, true, 17); }
        case Value::Kind::boolean: return v.number != 0 ? "TRUE" : "FALSE";
        case Value::Kind::text: return v.text();
        case Value::Kind::error: return errorText(v.error);
        default: return "";
    }
}
static Err fit(Document& d, std::size_t columns, std::size_t rows) {
    if (columns > std::size_t(kMaxColumns) || rows > std::size_t(kMaxRows)) return Err::tooManyCells;
    d.reset(std::max(kDefaultColumns, std::int32_t(columns)), std::max(kDefaultRows, std::int32_t(rows)));
    return Err::ok;
}
static void put(Document& d, Pos p, const std::string& s) {                           // never as a formula
    if (s.empty()) return;
    Typed t = recognise(s);
    bool code = s.size() > 1 && s[0] == '0' && s[1] >= '0' && s[1] <= '9' && t.kind == Typed::number;        // 00123 stays as it is
    if (t.kind == Typed::none || code || t.percent) { d.setValue(p, Value::ofText(s)); return; }
    d.setValue(p, t.kind == Typed::number ? Value::of(t.value) : t.kind == Typed::date ? Value::ofDate(t.value) : t.kind == Typed::time ? Value::ofTime(t.value) : t.kind == Typed::dateTime ? Value::ofDateTime(t.value) : Value::ofBool(t.value != 0));
}

// ---- CSV (RFC 4180) ---------------------------------------------------------------------------------------------------------

Bytes writeCsv(Document& d, const Range& range, bool bom) {
    Range r = clipped(d, range);
    std::string o = bom ? "\xEF\xBB\xBF" : "";
    for (std::int32_t y = r.top; y <= r.bottom; ++y) {
        for (std::int32_t x = r.left; x <= r.right; ++x) {
            if (x > r.left) o += ',';
            std::string s = plain(d, {x, y});
            if (s.find_first_of(",\"\r\n") == std::string::npos) { o += s; continue; }
            o += '"';
            for (char c : s) { if (c == '"') o += '"'; o += c; }
            o += '"';
        }
        o += "\r\n";
    }
    return Bytes(o.begin(), o.end());
}
Loaded readCsv(const Bytes& b, Document& d) {
    Loaded out;
    std::string s = fromBytes(b), field;
    std::vector<std::vector<std::string>> rows(1);
    enum { start, bare, quoted, after } state = start;
    auto bad = [&](const char* why) { out.error = Err::malformedCsv; out.warnings.push_back(std::string(why) + " in record " + std::to_string(rows.size()) + ", field " + std::to_string(rows.back().size() + 1)); };
    std::size_t widest = 0;
    auto endField = [&] { rows.back().push_back(std::move(field)); field.clear(); widest = std::max(widest, rows.back().size()); state = start; };
    for (std::size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        bool end = c == '\r' || c == '\n';
        if (state == quoted) { if (c != '"') field += c; else if (i + 1 < s.size() && s[i + 1] == '"') { field += c; ++i; } else state = after; continue; }
        if (c == ',') { endField(); continue; }
        if (end) { if (c == '\r' && i + 1 < s.size() && s[i + 1] == '\n') ++i; endField(); rows.emplace_back(); if (rows.size() > std::size_t(kMaxRows) + 1) { out.error = Err::tooManyCells; return out; } continue; }
        if (c == '"') { if (state == start) { state = quoted; continue; } bad(state == after ? "A quotation mark after a quoted field" : "A quotation mark inside a field"); return out; }
        if (state == after) { bad("Text after a quoted field"); return out; }
        state = bare;
        field += c;
    }
    if (state == quoted) { bad("A field without its closing quotation mark"); return out; }
    if (state != start || !rows.back().empty()) endField(); else rows.pop_back();
    if ((out.error = fit(d, widest, rows.size())) != Err::ok) return out;
    for (std::size_t y = 0; y < rows.size(); ++y) for (std::size_t x = 0; x < rows[y].size(); ++x) put(d, {std::int32_t(x) + 1, std::int32_t(y) + 1}, rows[y][x]);
    d.modified = false;
    return out;
}

// ---- text ----------------------------------------------------------------------------------------------------------------------

std::string writeText(Document& d, const Range& range, const TextOptions& t) {
    Range r = clipped(d, range);
    std::string o;
    bool firstRow = true;
    for (std::int32_t y = r.top; y <= r.bottom; ++y) {
        if (!t.hidden && !d.rowHeight(y)) continue;
        if (!firstRow) o += t.record;
        firstRow = false;
        bool first = true;
        for (std::int32_t x = r.left; x <= r.right; ++x) {
            if (!t.hidden && !d.columnWidth(x)) continue;
            if (!first) o += t.field;
            first = false;
            std::string s = d.style({x, y}).get(prop::hidden) ? "" : d.display({x, y});
            if (t.wrapper.empty()) for (char& c : s) { if (c == '\t' || c == '\r' || c == '\n') c = ' '; }
            o += t.wrapper + s + t.wrapper;
        }
    }
    return o;
}
std::vector<std::vector<std::string>> splitText(const std::string& s, const TextOptions& t) {
    std::vector<std::vector<std::string>> rows(1, std::vector<std::string>(1));
    std::string record = t.record == "\r" || t.record == "\n" ? "" : t.record;           // CR, LF and CR LF are the same thing
    bool quoted = false;
    for (std::size_t i = 0; i < s.size();) {
        std::string& f = rows.back().back();
        if (!t.wrapper.empty() && s.compare(i, t.wrapper.size(), t.wrapper) == 0 && (quoted || f.empty())) { quoted = !quoted; i += t.wrapper.size(); continue; }
        // Excel and Numbers put quotation marks around a cell that has several lines.
        if (t.wrapper.empty() && !quoted && f.empty() && s[i] == '"') { std::size_t e = i + 1; bool lines = false; while (e < s.size()) { if (s[e] == '"') { if (e + 1 < s.size() && s[e + 1] == '"') { e += 2; continue; } break; } lines |= s[e] == '\n' || s[e] == '\r' || s.compare(e, t.field.size(), t.field) == 0; ++e; } if (lines && e < s.size() && (e + 1 == s.size() || s[e + 1] == '\r' || s[e + 1] == '\n' || s.compare(e + 1, t.field.size(), t.field) == 0)) { for (std::size_t k = i + 1; k < e; ++k) { if (s[k] == '"') ++k; f += s[k]; } i = e + 1; continue; } }
        if (!quoted && !t.field.empty() && s.compare(i, t.field.size(), t.field) == 0) { rows.back().emplace_back(); i += t.field.size(); continue; }
        if (!quoted && record.empty() && (s[i] == '\r' || s[i] == '\n')) { i += s[i] == '\r' && i + 1 < s.size() && s[i + 1] == '\n' ? 2 : 1; rows.emplace_back(1); continue; }
        if (!quoted && !record.empty() && s.compare(i, record.size(), record) == 0) { i += record.size(); rows.emplace_back(1); continue; }
        f += s[i++];
    }
    if (rows.size() > 1 && rows.back().size() == 1 && rows.back()[0].empty()) rows.pop_back();
    return rows;
}
Loaded readText(const Bytes& b, Document& d, const TextOptions& t) {
    Loaded out;
    auto rows = splitText(fromBytes(b), t);
    std::size_t widest = 0;
    for (const auto& r : rows) widest = std::max(widest, r.size());
    if ((out.error = fit(d, widest, rows.size())) != Err::ok) return out;
    for (std::size_t y = 0; y < rows.size(); ++y) for (std::size_t x = 0; x < rows[y].size(); ++x) put(d, {std::int32_t(x) + 1, std::int32_t(y) + 1}, rows[y][x]);
    d.modified = false;
    return out;
}

// ---- SYLK: values, widths and simple appearance, as 4D View did ---------------------------------------------------------------------

static std::string sylkText(const std::string& s) {
    std::string o;
    for (std::size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '"') o += "\"\""; else if (c == ';') o += ";;"; else if (c == '\n' || c == '\r') { char b[4]; std::snprintf(b, sizeof b, "\x1b%X%X", c >> 4, (c & 15)); o += b; } else o += char(c);
    }
    return o;
}
Bytes writeSylk(Document& d, const Range& range) {
    Range r = clipped(d, range);
    std::string o = "ID;P4DVIEW;N;E\r\n";
    std::vector<std::string> formats{"General"};
    std::string body;
    for (std::int32_t y = r.top; y <= r.bottom; ++y) for (std::int32_t x = r.left; x <= r.right; ++x) {
        Pos p{x, y};
        Value v = d.value(p);
        Style s = d.style(p);
        Borders b = d.bordersAt(p), l = d.bordersAt({x - 1, y}), t = d.bordersAt({x, y - 1});
        bool look = s.get(prop::horizontal) || s.get(prop::bold) || s.get(prop::italic) || b.right.style || b.bottom.style || l.right.style || t.bottom.style;
        if (v.empty() && !look) continue;
        std::string at = ";Y" + std::to_string(y - r.top + 1) + ";X" + std::to_string(x - r.left + 1);
        std::string code = v.kind == Value::Kind::text || v.empty() ? "General" : excelNumberFormat(d, v, s);
        auto i = std::find(formats.begin(), formats.end(), code);
        std::size_t n = std::size_t(i - formats.begin());
        if (i == formats.end()) formats.push_back(code);
        std::string f = "F;P" + std::to_string(n) + ";F" + (n ? "F" : "G") + "0" + "GLCR"[s.get(prop::horizontal)], sd;
        if (s.get(prop::bold)) sd += 'D';
        if (s.get(prop::italic)) sd += 'I';
        if (l.right.style) sd += 'L';
        if (b.right.style) sd += 'R';
        if (t.bottom.style) sd += 'T';
        if (b.bottom.style) sd += 'B';
        if (look || n) body += f + (sd.empty() ? "" : ";S" + sd) + at + "\r\n";
        if (v.empty() || v.kind == Value::Kind::picture) continue;
        std::string k = v.kind == Value::Kind::text ? "\"" + sylkText(v.text()) + "\"" : v.kind == Value::Kind::boolean ? (v.number != 0 ? "TRUE" : "FALSE") : v.kind == Value::Kind::error ? errorText(v.error) : json::formatNumber(toSerial(v));
        body += "C" + at + ";K" + k + "\r\n";
    }
    for (const std::string& f : formats) o += "P;P" + sylkText(f) + "\r\n";
    for (std::int32_t x = r.left; x <= r.right; ++x) if (int w = d.columnWidth(x); w != 108) o += "F;W" + std::to_string(x - r.left + 1) + " " + std::to_string(x - r.left + 1) + " " + std::to_string(std::max(1, w / 7)) + "\r\n";
    o += "B;Y" + std::to_string(r.bottom - r.top + 1) + ";X" + std::to_string(r.right - r.left + 1) + "\r\n" + body + "E\r\n";
    return Bytes(o.begin(), o.end());
}
Loaded readSylk(const Bytes& b, Document& d) {
    Loaded out;
    std::string s = fromBytes(b);
    if (s.rfind("ID;", 0) != 0) { out.error = Err::notSylk; return out; }
    d.reset();
    std::vector<std::string> formats;
    std::map<Pos, Value::Kind> kinds;
    Pos p{1, 1};
    for (std::size_t i = 0; i < s.size();) {
        std::size_t e = s.find_first_of("\r\n", i);
        std::string line = s.substr(i, e == std::string::npos ? e : e - i);
        i = e == std::string::npos ? s.size() : e + 1;
        std::vector<std::string> f{""};
        for (std::size_t k = 0; k < line.size(); ++k) { if (line[k] == ';') { if (k + 1 < line.size() && line[k + 1] == ';') { f.back() += ';'; ++k; } else f.emplace_back(); } else if (line[k] == '\x1b' && k + 2 < line.size()) { int c = (line[k + 1] & 15) << 4 | (line[k + 2] >= 'A' ? line[k + 2] - 55 : line[k + 2] & 15); f.back() += char(c == 13 ? '\n' : c); k += 2; } else f.back() += line[k]; }
        if (f[0] == "E") break;
        if (f[0] == "P" && f.size() > 1 && !f[1].empty() && f[1][0] == 'P') { formats.push_back(f[1].substr(1)); continue; }
        if (f[0] != "C" && f[0] != "F") continue;
        std::string value;
        bool has = false, formula = false, placed = false;
        std::string shape, side;
        int format = -1;
        for (std::size_t k = 1; k < f.size(); ++k) {
            if (f[k].empty()) continue;
            std::string v = f[k].substr(1);
            switch (f[k][0]) {
                case 'X': p.col = std::atoi(v.c_str()); placed = true; break;
                case 'Y': p.row = std::atoi(v.c_str()); placed = true; break;
                case 'K': value = v; has = true; break;
                case 'E': formula = true; break;
                case 'F': if (f[0] == "F") shape = v; break;
                case 'S': side = v; break;
                case 'P': if (f[0] == "F") format = std::atoi(v.c_str()); break;
                case 'W': if (f[0] == "F") { int a = 0, z = 0, w = 0; if (std::sscanf(v.c_str(), "%d %d %d", &a, &z, &w) == 3 && a >= 1 && z >= a && z <= d.sheet().columns && w >= 0 && w < 300) d.setSize(false, a, z, w * 7); } break;
                default: break;
            }
        }
        if (formula && out.warnings.empty()) out.warnings.push_back("SYLK formulas are read as values");
        if (!d.valid(p)) { out.warnings.push_back("Cells outside the sheet were left out"); p = {1, 1}; continue; }
        Range one{p.col, p.row, p.col, p.row};
        if (f[0] == "F" && placed) {
            if (format >= 0 && std::size_t(format) < formats.size() && formats[std::size_t(format)] != "General") {
                const std::string& c = formats[std::size_t(format)];
                std::string l = lower(c);
                bool time = l.find('h') != std::string::npos, date = l.find('y') != std::string::npos || l.find('d') != std::string::npos;
                if (time || date) kinds[p] = time && date ? Value::Kind::dateTime : date ? Value::Kind::date : Value::Kind::time;
                else d.setProperty(one, prop::formatNum, d.formatId("[x]" + c));
                if (l.find("dddd") != std::string::npos) d.setProperty(one, prop::formatDateTime, 3); else if (l.find("mmmm") != std::string::npos) d.setProperty(one, prop::formatDateTime, 5);
            }
            if (!shape.empty()) { char a = shape.back(); if (int h = a == 'L' ? 1 : a == 'C' ? 2 : a == 'R' ? 3 : 0) d.setProperty(one, prop::horizontal, h); }
            BorderFrame b0;
            for (char c : side) { if (c == 'D') d.setProperty(one, prop::bold, 1); if (c == 'I') d.setProperty(one, prop::italic, 1); if (c == 'L') b0.e[0] = {1, 0}; if (c == 'T') b0.e[1] = {1, 0}; if (c == 'R') b0.e[2] = {1, 0}; if (c == 'B') b0.e[3] = {1, 0}; }
            if (side.find_first_of("LTRB") != std::string::npos) d.setBorders(one, b0);
        }
        if (!has) continue;
        double n = 0;
        if (!value.empty() && value[0] == '"') { std::string t; for (std::size_t k = 1; k < value.size(); ++k) { if (value[k] == '"') { if (k + 1 < value.size() && value[k + 1] == '"') ++k; else break; } t += value[k]; } d.setValue(p, Value::ofText(t)); }
        else if (value == "TRUE" || value == "FALSE") d.setValue(p, Value::ofBool(value == "TRUE"));
        else if (json::parseNumber(value, n)) { auto k = kinds.find(p); d.setValue(p, k == kinds.end() ? Value::of(n) : fromSerial(n, k->second)); }
        else if (!value.empty()) d.setValue(p, Value::ofText(value));
    }
    d.modified = false;
    return out;
}

// ---- HTML ---------------------------------------------------------------------------------------------------------------------------

std::string writeHtml(Document& d, const Range& range, bool page) {
    Range r = clipped(d, range);
    Range u = d.used(false);
    if (u.left) { r.right = std::max(r.right, std::min(range.right, u.right)); r.bottom = std::max(r.bottom, std::min(range.bottom, u.bottom)); }
    std::string o = page ? "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>" + xmlEscape(d.sheet().info.title.empty() ? "4D View" : d.sheet().info.title) + "</title></head><body>\n" : "<meta charset=\"utf-8\">";
    o += "<table style=\"border-collapse:collapse\">\n<colgroup>";
    for (std::int32_t x = r.left; x <= r.right; ++x) if (int w = d.columnWidth(x)) o += "<col style=\"width:" + std::to_string(w) + "pt\">";
    o += "</colgroup>\n";
    auto merge = [&](Pos p) -> const Range* { for (const Range& m : d.sheet().merged) if (m.contains(p)) return &m; return nullptr; };
    for (std::int32_t y = r.top; y <= r.bottom; ++y) {
        int h = d.rowHeight(y);
        if (!h) continue;
        o += "<tr style=\"height:" + std::to_string(h) + "pt\">";
        for (std::int32_t x = r.left; x <= r.right; ++x) {
            Pos p{x, y};
            if (!d.columnWidth(x)) continue;
            const Range* m = merge(p);
            if (m && (m->left != x || m->top != y)) continue;
            Value v = d.value(p);
            Style s = d.style(p);
            Borders b = d.bordersAt(p), l = d.bordersAt({x - 1, y}), t = d.bordersAt({x, y - 1});
            bool odd = y % 2 == 1, number = v.kind == Value::Kind::number || v.kind == Value::Kind::date || v.kind == Value::Kind::time || v.kind == Value::Kind::dateTime;
            std::int32_t color = odd ? prop::textOdd : prop::textEven, back = s.get(odd ? prop::backOdd : prop::backEven);
            if (v.kind == Value::Kind::number && v.number < 0) color = odd ? prop::minusOdd : prop::minusEven;
            if (v.kind == Value::Kind::number && v.number == 0) color = odd ? prop::zeroOdd : prop::zeroEven;
            auto hex = [](std::int32_t c) { char q[10]; std::snprintf(q, sizeof q, "#%06X", unsigned(c & 0xFFFFFF)); return std::string(q); };
            std::string css = "font:" + std::string(s.get(prop::italic) ? "italic " : "") + (s.get(prop::bold) ? "bold " : "") + std::to_string(s.get(prop::size)) + "pt '" + d.fontName(s.get(prop::font)) + "'";
            for (char& c : css) if (c == ';' || c == '<') c = ' ';
            if (s.get(color)) css += ";color:" + hex(s.get(color));
            if (back >= 0) css += ";background:" + hex(back);
            if (s.get(prop::underline)) css += ";text-decoration:underline";
            static const char* const hor[] = {"", "left", "center", "right"};
            static const char* const ver[] = {"middle", "top", "middle", "bottom"};
            if (int a = s.get(prop::horizontal) ? s.get(prop::horizontal) : number ? 3 : v.kind == Value::Kind::boolean ? 2 : 0) css += std::string(";text-align:") + hor[a];
            css += std::string(";vertical-align:") + ver[s.get(prop::vertical)];
            if (!s.get(prop::wrap)) css += ";white-space:nowrap";
            auto edge = [&](const char* side, const Edge& e) { if (e.style <= 0) return; bool twice = e.style >= 7 && e.style <= 12; css += std::string(";border-") + side + ":" + (twice ? "3px double " : std::to_string(std::clamp(e.style > 12 ? 1 : e.style, 1, 6)) + "px solid ") + hex(e.color); };
            edge("left", l.right); edge("top", t.bottom); edge("right", b.right); edge("bottom", b.bottom);
            o += "<td style=\"" + xmlEscape(css) + "\"";
            if (m) { if (m->right > m->left) o += " colspan=\"" + std::to_string(m->right - m->left + 1) + "\""; if (m->bottom > m->top) o += " rowspan=\"" + std::to_string(m->bottom - m->top + 1) + "\""; }
            o += ">";
            if (!s.get(prop::hidden)) {
                if (v.kind == Value::Kind::picture && v.picture() && v.picture()->mime != "application/pdf") o += "<img alt=\"\" style=\"max-width:100%;max-height:" + std::to_string(h) + "pt\" src=\"data:" + v.picture()->mime + ";base64," + base64(v.picture()->bytes) + "\">";
                else { std::string text = xmlEscape(d.display(p)), broken; for (std::size_t i = 0; i < text.size(); ++i) if (text.compare(i, 5, "&#10;") == 0) { broken += "<br>"; i += 4; } else if (text.compare(i, 5, "&#13;") == 0) { broken += "<br>"; i += 4; } else broken += text[i]; o += broken; }
            }
            o += "</td>";
        }
        o += "</tr>\n";
    }
    return o + "</table>\n" + (page ? "</body></html>\n" : "");
}

// ---- any file ----------------------------------------------------------------------------------------------------------------------------

Loaded readAny(const Bytes& b, const std::string& name, Document& d) {
    std::string ext = lower(name.substr(name.rfind('.') == std::string::npos ? name.size() : name.rfind('.') + 1));
    if (b.size() > 4 && ((b[0] == 'P' && b[1] == 'K') || (b[0] == 0xD0 && b[1] == 0xCF))) return readXlsx(b, d);
    if (b.size() > 3 && b[0] == 'I' && b[1] == 'D' && b[2] == ';') return readSylk(b, d);
    Loaded out;
    bool binary = false;
    if (!(b.size() > 1 && (b[0] == 0xFF || b[0] == 0xFE))) for (std::size_t i = 0; i < std::min<std::size_t>(b.size(), 4096); ++i) if (b[i] < 9) binary = true;
    if (ext == "4pv" || ext == "4tp" || ext == "4sp" || ext == "4qr" || binary) { out.error = Err::legacyDocument; return out; }
    if (ext == "slk") { out.error = Err::notSylk; return out; }
    if (ext == "htm" || ext == "html" || ext == "pdf" || ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "svg") { out.error = Err::writeOnlyFormat; return out; }
    if (ext == "xlsx" || ext == "xls") { out.error = Err::unsupportedWorkbook; return out; }
    if (ext == "csv") return readCsv(b, d);
    return readText(b, d);
}

// ---- our own cells on the clipboard and in BLOBs ----------------------------------------------------------------------------------------------

using J = json::Value;
static const char kClipMark[] = "4DVIEWCELLS1";

Bytes writeClip(const Clip& k) {
    J o = J::object(), a = J::array(), pictures = J::array();
    auto at = [](Pos p) { J j = J::array(); j.push(p.col); j.push(p.row); return j; };
    o.append("range", rangeToJson(k.range));
    for (const auto& [p, c] : k.cells) {
        J j = J::object();
        j.append("p", at(p));
        if (c.value.kind == Value::Kind::picture && c.value.picture()) { j.append("i", int(pictures.size())); pictures.push(base64(c.value.picture()->bytes)); }
        else if (!c.value.empty()) j.append("v", valueToJson(c.value));
        if (c.formula) { j.append("f", printFormula(*c.formula, c.formula->dialect)); if (c.formula->dialect == Dialect::excel) j.append("x", true); }
        if (c.extra) {
            const Control& t = c.extra->control;
            const Link& l = c.extra->link;
            if (t.type) { J q = J::array(); q.push(t.type); q.push(t.variable); q.push(t.method); q.push(t.title); j.append("control", q); }
            if (l.kind != Link::Kind::none) { J q = J::array(); q.push(l.variable); q.push(l.table); q.push(l.field); j.append("link", q); }
        }
        a.push(j);
    }
    o.append("cells", a);
    a = J::array();
    for (const auto& [p, s] : k.styles) { J j = at(p); j.push(styleToJson(s)); a.push(j); }
    o.append("styles", a);
    a = J::array();
    for (const auto& [p, b] : k.borders) { J j = at(p); j.push(borderToJson(b.right)); j.push(borderToJson(b.bottom)); a.push(j); }
    o.append("borders", a);
    a = J::array();
    for (const StyleSheet& s : k.sheets) { J j = J::object(); j.append("id", s.id); j.append("name", s.name); j.append("style", styleToJson(s.style)); a.push(j); }
    o.append("sheets", a);
    auto table = [](const std::map<std::int32_t, std::string>& m) { J j = J::object(); for (const auto& [i, n] : m) j.append(std::to_string(i), n); return j; };
    o.append("fonts", table(k.fonts));
    o.append("formats", table(k.formats));
    o.append("pictures", pictures);
    std::string s = o.dump();
    ZipWriter z;
    z.add("cells.json", s);
    Bytes body = z.finish(), b(kClipMark, kClipMark + sizeof kClipMark - 1);
    b.insert(b.end(), body.begin(), body.end());
    return b;
}
bool readClip(const Bytes& b, Clip& k) {
    constexpr std::size_t n = sizeof kClipMark - 1;
    if (b.size() < n || !std::equal(kClipMark, kClipMark + n, b.begin())) return false;
    Bytes body(b.begin() + std::ptrdiff_t(n), b.end());
    ZipReader z;
    J o;
    if (z.open(body) != ZipReader::Status::ok || !json::parse(z.text("cells.json"), o)) return false;
    k = {};
    k.range = rangeFromJson(o["range"]);
    if (!k.range.left) return false;
    std::int32_t w = k.range.right - k.range.left + 1, h = k.range.bottom - k.range.top + 1;
    auto at = [&](const J& j) { return j.size() >= 2 && j.items()[0].isNumber() ? Pos{j.items()[0].integer(-1), j.items()[1].integer(-1)} : Pos{-1, -1}; };
    std::vector<PicturePtr> pictures;
    for (const J& j : o["pictures"].items()) { Bytes p; fromBase64(j.string(), p); pictures.push_back(makePicture(std::move(p))); }
    for (const J& j : o["cells"].items()) {
        Pos p = at(j["p"]);
        if (p.col < 1 || p.row < 1 || p.col > w || p.row > h) continue;
        Cell c;
        c.value = valueFromJson(j["v"]);
        if (std::size_t i = std::size_t(j["i"].integer(-1)); i < pictures.size() && pictures[i]) c.value = Value::ofPicture(pictures[i]);
        if (j.has("f")) if (auto f = parseFormula(j["f"].string(), j["x"].boolean() ? Dialect::excel : Dialect::view, kMaxColumns, kMaxRows)) c.formula = std::make_shared<const Formula>(std::move(*f));
        Extra e;
        if (const auto& q = j["control"].items(); q.size() == 4) e.control = {std::clamp(q[0].integer(), 0, 5), q[1].string(), q[2].string(), q[3].string()};
        if (const auto& q = j["link"].items(); q.size() == 3) e.link = {q[1].integer() ? Link::Kind::field : Link::Kind::variable, q[0].string(), q[1].integer(), q[2].integer()};
        if (!(e == Extra{})) c.extra = std::make_shared<const Extra>(e);
        k.cells.push_back({p, std::move(c)});
    }
    for (const J& j : o["styles"].items()) if (Pos p = at(j); j.size() == 3 && p.col >= 1 && p.row >= 1 && p.col <= w && p.row <= h) k.styles.push_back({p, styleFromJson(j.items()[2])});
    for (const J& j : o["borders"].items()) if (Pos p = at(j); j.size() == 4 && p.col >= 0 && p.row >= 0 && p.col <= w && p.row <= h) k.borders.push_back({p, {borderFromJson(j.items()[2]), borderFromJson(j.items()[3])}});
    for (const J& j : o["sheets"].items()) k.sheets.push_back({j["id"].integer(), j["name"].string(), styleFromJson(j["style"]), j["id"].integer() < 0});
    for (const auto& [i, v] : o["fonts"].members()) k.fonts[std::atoi(i.c_str())] = v.string();
    for (const auto& [i, v] : o["formats"].members()) k.formats[std::atoi(i.c_str())] = v.string();
    return true;
}

}  // namespace pv
