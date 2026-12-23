#include "Format.h"
#include "Text.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace pv {

// ---- locale ------------------------------------------------------------------------------------------------

static Locale& current() {
    static Locale l = [] {
        Locale k;
        k.months = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
        k.days = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        return k;
    }();
    return l;
}
const Locale& locale() { return current(); }
void setLocale(Locale l) {
    bool ja = l.language.rfind("ja", 0) == 0;
    if (l.months.size() != 12) {
        l.months = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
        if (ja) for (int i = 0; i < 12; ++i) l.months[std::size_t(i)] = std::to_string(i + 1) + "月";
    }
    if (l.days.size() != 7) {
        l.days = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        if (ja) l.days = {"日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日"};
    }
    if (l.shortDate.empty()) l.shortDate = "MM/dd/yy";
    std::size_t y = l.shortDate.find('y'), m = l.shortDate.find('M'), d = l.shortDate.find('d');
    if (y != std::string::npos && m != std::string::npos && d != std::string::npos) {
        l.order = y < m && y < d ? "ymd" : m < d ? "mdy" : "dmy";
        for (char c : l.shortDate) if (c != 'y' && c != 'M' && c != 'd') { l.dateSeparator = std::string(1, c); break; }
    }
    current() = std::move(l);
}

// ---- dates (Howard Hinnant's civil calendar algorithms) --------------------------------------------------------

std::int64_t daysFrom(int y, int m, int d) {
    y -= m <= 2;
    std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = unsigned(y - era * 400), doy = (153u * unsigned(m + (m > 2 ? -3 : 9)) + 2) / 5 + unsigned(d) - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + std::int64_t(doe) - 719468;
}
std::int64_t wholeDays(double d) { return d == d ? std::int64_t(std::floor(std::max(-1e9, std::min(1e9, d)))) : 0; }
Civil civilFrom(std::int64_t z) {
    z += 719468;
    std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = unsigned(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int m = int(mp < 10 ? mp + 3 : mp - 9);
    return {int(yoe + era * 400) + (m <= 2), m, int(doy - (153 * mp + 2) / 5 + 1)};
}
bool validDate(int y, int m, int d) {
    if (y < 1 || y > 32767 || m < 1 || m > 12 || d < 1) return false;
    static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = (y % 4 == 0 && y % 100) || y % 400 == 0;
    return d <= n[m - 1] + (m == 2 && leap);
}

// ---- numbers -----------------------------------------------------------------------------------------------------

// Plain decimal digits of |v|, from 15 significant digits: 0.29 stays 0.29 when it is cut after two decimals.
static void digitsOf(double v, std::string& whole, std::string& fraction) {
    char b[64];
    std::snprintf(b, sizeof b, "%.14e", std::fabs(v));
    std::string m(1, b[0]);
    m.append(b + 2, 14);
    int e = std::atoi(std::string(b).substr(std::string(b).find('e') + 1).c_str());
    if (e < 0) { whole.clear(); fraction = std::string(std::size_t(-e - 1), '0') + m; }
    else if (e >= 14) { whole = m + std::string(std::size_t(e - 14), '0'); fraction.clear(); }
    else { whole = m.substr(0, std::size_t(e) + 1); fraction = m.substr(std::size_t(e) + 1); }
    std::size_t lead = whole.find_first_not_of('0');
    whole = lead == std::string::npos ? "" : whole.substr(lead);
    while (!fraction.empty() && fraction.back() == '0') fraction.pop_back();
}
std::string generalNumber(double v) {
    if (!std::isfinite(v)) return "";
    if (v == 0) return "0";
    char b[64];
    std::snprintf(b, sizeof b, "%.13g", v);
    std::string s = b;
    if (std::size_t e = s.find('e'); e != std::string::npos && std::fabs(v) < 1 && std::fabs(v) >= 1e-12) {
        std::string w, f;
        double r = std::strtod(b, nullptr);
        digitsOf(r, w, f);
        s = (v < 0 ? "-0." : "0.") + f;
    }
    for (char& c : s) if (c == '.' || c == ',') c = locale().decimal;
    return s;
}
static const char kBlank[] = "\u00A0";                                         // what 4D puts in the place of ^
static bool placeholder(char c) { return c == '#' || c == '0' || c == '^' || c == '*'; }

static std::string excelNumber(double v, std::string f) {
    // Sections: positive;negative;zero;text
    std::vector<std::string> part{""};
    bool quoted = false;
    for (std::size_t i = 0; i < f.size(); ++i) {
        if (f[i] == '"') quoted = !quoted;
        if (f[i] == ';' && !quoted) { part.emplace_back(); continue; }
        if (f[i] == '\\' && i + 1 < f.size()) { part.back() += f[i++]; }
        part.back() += f[i];
    }
    bool own = false;
    f = part[0];
    if (v < 0 && part.size() > 1) { f = part[1]; v = -v; own = true; }
    else if (v == 0 && part.size() > 2) f = part[2];
    if (f == "General" || (f.empty() && !own)) return generalNumber(v);
    // Take out quotes, escapes, colours and padding; keep literals marked with \x01.
    std::string g;
    quoted = false;
    for (std::size_t i = 0; i < f.size(); ++i) {
        char c = f[i];
        if (c == '"') { quoted = !quoted; continue; }
        if (quoted) { g += '\x01'; g += c; continue; }
        if (c == '\\' && i + 1 < f.size()) { g += '\x01'; g += f[++i]; continue; }
        if (c == '_' && i + 1 < f.size()) { ++i; g += "\x01 "; continue; }
        if (c == '*' && i + 1 < f.size()) { ++i; continue; }
        if (c == '[') { std::size_t e = f.find(']', i); if (e == std::string::npos) break; if (f[i + 1] == '$') { std::string k = f.substr(i + 2, e - i - 2); k = k.substr(0, k.find('-')); for (char x : k) { g += '\x01'; g += x; } } i = e; continue; }
        g += c;
    }
    auto isDigit = [&](std::size_t i) { return (g[i] == '0' || g[i] == '#' || g[i] == '?') && (i == 0 || g[i - 1] != '\x01'); };
    std::size_t first = std::string::npos, last = 0;
    int percent = 0;
    for (std::size_t i = 0; i < g.size(); ++i) { if (g[i] == '\x01') { ++i; continue; } if (isDigit(i)) { if (first == std::string::npos) first = i; last = i; } if (g[i] == '%') ++percent; }
    auto literal = [](const std::string& s) { std::string o; for (std::size_t i = 0; i < s.size(); ++i) if (s[i] != '\x01') o += s[i]; return o; };
    if (first == std::string::npos) return (v < 0 && !own ? "-" : "") + literal(g);
    std::string head = g.substr(0, first), body = g.substr(first, last - first + 1), tail = g.substr(last + 1);
    for (int i = 0; i < percent; ++i) v *= 100;
    while (!tail.empty() && tail[0] == ',') { v /= 1000; tail.erase(0, 1); }
    int exponent = -1;
    if (std::size_t e = body.find_first_of("Ee"); e != std::string::npos && e + 1 < body.size() && (body[e + 1] == '+' || body[e + 1] == '-')) { exponent = int(std::count(body.begin() + std::ptrdiff_t(e), body.end(), '0')); body = body.substr(0, e); }
    std::size_t dot = body.find('.');
    std::string wp = body.substr(0, dot), fp = dot == std::string::npos ? "" : body.substr(dot + 1);
    int most = 0, least = 0, whole = 0;
    for (char c : fp) if (c == '0' || c == '#' || c == '?') { ++most; if (c == '0') least = most; }
    for (char c : wp) if (c == '0') ++whole;
    int shown = 0;
    if (exponent >= 0 && v != 0) { shown = int(std::floor(std::log10(std::fabs(v)))); v /= std::pow(10, shown); if (std::fabs(v) + 0.5 * std::pow(10, -most) >= 10) { v /= 10; ++shown; } }
    char b[400];
    std::snprintf(b, sizeof b, "%.*f", most, std::fabs(v) * (1 + 1e-15));
    std::string s = b, ip = s.substr(0, s.find_first_of(".,")), dp = most ? s.substr(ip.size() + 1) : "";
    while (int(dp.size()) > least && dp.back() == '0') dp.pop_back();
    if (ip == "0" && !whole) ip.clear();
    while (int(ip.size()) < whole) ip = "0" + ip;
    if (wp.find(',') != std::string::npos) for (std::ptrdiff_t i = std::ptrdiff_t(ip.size()) - 3; i > 0; i -= 3) ip.insert(std::size_t(i), locale().thousands);
    std::string out = ip + (dp.empty() && !(most && least) ? "" : locale().decimal + dp);
    if (exponent >= 0) { std::snprintf(b, sizeof b, "E%c%0*d", shown < 0 ? '-' : '+', exponent, std::abs(shown)); out += b; }
    if (v < 0 && !own && out.find_first_of("123456789") != std::string::npos) out = "-" + out;
    return literal(head) + out + literal(tail);
}

std::string formatNumber(double v, const std::string& all) {
    if (!std::isfinite(v)) return "";
    if (all.empty()) return generalNumber(v);
    if (all.rfind("[x]", 0) == 0) return excelNumber(v, all.substr(3));
    if (all[0] == '&') {
        if (all.size() > 1 && all[1] >= '0' && all[1] <= '9') { char b[64]; std::snprintf(b, sizeof b, "%.*e", std::clamp(std::atoi(all.c_str() + 1) - 1, 0, 20), v); std::string s = b; for (char& c : s) if (c == '.') c = locale().decimal; return s; }
        return generalNumber(v);
    }
    std::string f = all;
    if (std::size_t a = all.find(';'); a != std::string::npos) {
        std::size_t b = all.find(';', a + 1);
        if (v == 0 && b != std::string::npos) f = all.substr(b + 1);
        else if (v < 0) { f = all.substr(a + 1, b == std::string::npos ? b : b - a - 1); v = -v; }
        else f = all.substr(0, a);
    }
    std::size_t first = f.find_first_of("#0^*");
    if (first == std::string::npos) return f;
    std::size_t dot = f.find('.', first);
    if (dot != std::string::npos && f.find_first_of("#0^*", dot) == std::string::npos) dot = std::string::npos;       // a full stop in the text
    std::string wp = f.substr(0, dot), fp = dot == std::string::npos ? "" : f.substr(dot + 1);
    std::string whole, fraction;
    digitsOf(v, whole, fraction);
    int decimals = int(std::count_if(fp.begin(), fp.end(), placeholder)), places = int(std::count_if(wp.begin(), wp.end(), placeholder));
    fraction = fraction.substr(0, std::size_t(decimals));
    if (v < 0) {                                                                  // -0.25 is -0.25 where the last place is 0, and -.25 where it is #
        std::size_t last = wp.find_last_of("#0^*");
        if (whole.empty() && last != std::string::npos && wp[last] == '0') whole = "-0";
        else if (!whole.empty() || fraction.find_first_not_of('0') != std::string::npos) whole = "-" + whole;
    }
    // Decimals, left to right: a # loses its digit when only zeros follow.
    std::size_t k = 0;
    int dropped = 0;
    bool point = false;
    std::string rest;
    for (std::size_t i = 0; i < fp.size(); ++i) {
        char c = fp[i];
        bool zeros = fraction.find_first_not_of('0', k) == std::string::npos;
        if (!placeholder(c)) {
            std::size_t next = fp.find_first_of("#0^*", i);
            if (next != std::string::npos && zeros && fp.find('0', i) == std::string::npos) ++dropped;
            else rest += c;
            continue;
        }
        if (zeros && c != '0') { if (c == '^') rest += kBlank; else if (c == '*') rest += '*'; else ++dropped; }
        else { rest += k < fraction.size() ? fraction[k] : '0'; if (k == 0) point = true; }
        ++k;
    }
    if (int(whole.size()) > places) return std::string(toUtf16(f).size() - std::size_t(dropped) - (dot != std::string::npos && !point ? 1 : 0), '<');
    // Whole part, right to left.
    std::string out;
    std::ptrdiff_t at = std::ptrdiff_t(whole.size()) - 1;
    std::size_t firstPlace = wp.find_first_of("#0^*"), lastPlace = wp.find_last_of("#0^*");
    if (lastPlace == std::string::npos) { out = wp; firstPlace = lastPlace = 0; }
    else {
        std::string tail = wp.substr(lastPlace + 1);
        std::vector<std::string> pieces;
        for (std::size_t i = lastPlace + 1; i-- > firstPlace;) {
            char c = wp[i];
            if (placeholder(c)) {
                bool last = at == 0;
                if (at >= 0) pieces.push_back(std::string(1, whole[std::size_t(at--)]));
                else if (c != '#') pieces.push_back(c == '^' ? kBlank : std::string(1, c));
                // 4D keeps a - of the format once the digits of a positive number run out next to it.
                if (last && c == '#' && v > 0 && i > firstPlace && wp[i - 1] == '-') { pieces.push_back("-"); at = -2; }
                continue;
            }
            bool digit = at > 0 || (at == 0 && whole[0] != '-');                  // a digit follows on the left
            char next = 0;
            for (std::size_t k = i; k-- > firstPlace;) if (placeholder(wp[k])) { next = wp[k]; break; }
            if (digit || (next == '0' && at < 0)) pieces.push_back(c == ',' ? locale().thousands : std::string(1, c));
            else if (at < 0 && (next == '^' || next == '*')) pieces.push_back(next == '^' ? kBlank : "*");
        }
        for (std::size_t i = pieces.size(); i-- > 0;) out += pieces[i];
        out = wp.substr(0, firstPlace) + out + tail;
    }
    return out + (point ? std::string(1, locale().decimal) : "") + rest;
}

std::string excelFormat(const std::string& f) {
    if (f.empty()) return "General";
    if (f.rfind("[x]", 0) == 0) return f.substr(3);
    if (f[0] == '&') return "0.00000E+00";
    std::string out;
    bool word = false;
    auto flush = [&] { if (word) out += '"'; word = false; };
    for (std::size_t i = 0; i < f.size(); ++i) {
        char c = f[i];
        if (c == '^' || c == '*') { flush(); out += '#'; }                         // Excel has no fill inside digits
        else if (c == '#' || c == '0' || c == ',' || c == '.' || c == ';') { flush(); out += c; }
        else if (c == '"') { flush(); out += "\\\""; }
        else { if (!word) out += '"'; word = true; out += c; }
    }
    flush();
    return out;
}
const std::vector<std::string>& defaultNumberFormats() {
    static const std::vector<std::string> v{
        "####", "####0", "###,##0", "####0.00", "###,##0.00", "###,###,##0", "###,###,##0.00", "^^^^", "^^^^0", "^^^,^^0", "^^^^0.00", "^^^,^^0.00",
        "****", "****0", "***,**0", "****0.00", "***,**0.00", "0000", "00000000", "###,##0;(###,##0)", "###,##0.00;(###,##0.00)",
        "$###,##0.00;$(###,##0.00)", "Positive;Negative;Null", "##_##_##_##", "[x]0%", "[x]0.00%", "&6"};
    return v;
}

// ---- dates and times ---------------------------------------------------------------------------------------------------

static std::string two(int v) { return (v < 10 ? "0" : "") + std::to_string(v); }
static std::string shortDate(Civil c, bool century) {
    const Locale& l = locale();
    std::string y = century ? std::to_string(c.year) : two(c.year % 100), out;
    if (century) while (y.size() < 4) y = "0" + y;
    for (char k : l.order) { if (!out.empty()) out += l.dateSeparator; out += k == 'y' ? y : two(k == 'm' ? c.month : c.day); }
    return out;
}
// The first characters of a name. Three letters, or one ideograph.
static std::string brief(const std::string& s) { std::u16string w = toUtf16(s); return toUtf8(w.substr(0, !w.empty() && w[0] > 0x2E80 ? 1 : 3)); }
std::string formatDateTime(double days, double seconds, bool hasDate, bool hasTime, int code) {
    const Locale& l = locale();
    bool ja = l.language.rfind("ja", 0) == 0;
    std::int64_t s = std::int64_t(std::floor(seconds == seconds ? std::min(std::fabs(seconds), 1e12) + 0.5 : 0));
    int h = int(s / 3600), m = int(s / 60 % 60), k = int(s % 60);
    std::string minus = seconds < 0 && s ? "-" : "";
    std::string hms = minus + two(h) + ":" + two(m) + ":" + two(k), hm = minus + two(h) + ":" + two(m);
    std::string clock = ja ? (h % 24 < 12 ? l.am : l.pm) + std::to_string(h % 12) + ":" + two(m) : std::to_string(h % 12 ? h % 12 : 12) + ":" + two(m) + " " + (h % 24 < 12 ? l.am : l.pm);
    auto plural = [](int n, const char* w) { return std::to_string(n) + " " + w + (n > 1 ? "s" : ""); };
    std::string words = ja ? std::to_string(h) + "時間" + std::to_string(m) + "分" : plural(h, "hour") + " " + plural(m, "minute");
    std::string wordsS = ja ? words + std::to_string(k) + "秒" : words + " " + plural(k, "second");
    Civil c = hasDate && days != kNullDate ? civilFrom(wholeDays(days)) : Civil{};
    bool null = !hasDate || days == kNullDate;
    if (!hasDate) switch (code) {
        case 12: case 13: case 15: case 21: return clock;
        case 16: case 19: return wordsS;
        case 18: return hm;
        case 20: return words;
        default: return hms;
    }
    std::string date, time;
    std::string week, month;
    if (!null) { week = l.days[std::size_t(((wholeDays(days) % 7) + 11) % 7)]; month = l.months[std::size_t(c.month - 1)]; }
    std::string y = std::to_string(c.year), d = std::to_string(c.day);
    int part = code;                                                             // the date part: 1 to 11
    switch (code) {
        case 12: part = 3; time = clock; break;
        case 13: part = 2; time = clock; break;
        case 14: part = 1; time = hms; break;
        case 15: part = 5; time = clock; break;
        case 16: part = 4; time = wordsS; break;
        case 17: return hasTime ? hms : shortDate(c, false);
        case 18: return hasTime ? hm : shortDate(c, false);
        case 19: return hasTime ? wordsS : shortDate(c, false);
        case 20: return hasTime ? words : shortDate(c, false);
        case 21: return hasTime ? clock : shortDate(c, false);
        default: break;
    }
    if (null) date = shortDate({0, 0, 0}, false);
    else switch (part) {
        case 2: date = ja ? y + "年" + std::to_string(c.month) + "月" + d + "日(" + brief(week) + ")" : brief(week) + " " + d + " " + brief(month) + " " + y; break;
        case 3: date = ja ? y + "年" + std::to_string(c.month) + "月" + d + "日 " + week : week + " " + d + " " + month + " " + y; break;
        case 4: date = shortDate(c, true); break;
        case 5: date = ja ? y + "年" + std::to_string(c.month) + "月" + d + "日" : month + " " + d + ", " + y; break;
        case 6: date = ja ? y + "年" + std::to_string(c.month) + "月" + d + "日" : brief(month) + " " + d + ", " + y; break;
        case 7: date = week; break;
        case 8: date = d; break;
        case 9: date = month; break;
        case 10: date = std::to_string(c.month); break;
        case 11: date = y; break;
        default: date = shortDate(c, false); break;
    }
    if (!hasTime) return date;
    if (time.empty()) { if (code) return date; time = hms; }
    return date + (ja ? " " : code == 16 ? " and " : " at ") + time;
}

// ---- recognising what was typed ----------------------------------------------------------------------------------------

bool parseLocalNumber(const std::string& text, double& out) {
    std::string s = trim(text);
    const Locale& l = locale();
    if (s.empty()) return false;
    std::string t;
    std::size_t i = 0;
    if (s[0] == '-' || s[0] == '+') { if (s[0] == '-') t += '-'; ++i; }
    bool point = false, digit = false, exponent = false;
    int group = -1;
    for (; i < s.size();) {
        char c = s[i];
        if (c >= '0' && c <= '9') { t += c; digit = true; if (group >= 0 && !point && !exponent) ++group; ++i; }
        else if (c == l.decimal && !point && !exponent) { if (group >= 0 && group != 3) return false; t += '.'; point = true; ++i; }
        else if (!l.thousands.empty() && l.thousands != " " && s.compare(i, l.thousands.size(), l.thousands) == 0 && digit && !point && !exponent) { if (group >= 0 && group != 3) return false; group = 0; i += l.thousands.size(); }
        else if ((c == 'e' || c == 'E') && digit && !exponent && i + 1 < s.size()) { exponent = true; t += 'e'; ++i; if (s[i] == '-' || s[i] == '+') t += s[i++]; if (i >= s.size()) return false; }
        else return false;
    }
    if (!digit || (group >= 0 && !point && group != 3)) return false;
    out = std::strtod(t.c_str(), nullptr);
    return std::isfinite(out);
}
static bool parseDate(const std::string& s, double& days) {
    int v[3] = {}, digits[3] = {}, n = 0;
    char separator = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') { if (++digits[n] > 4) return false; v[n] = v[n] * 10 + (c - '0'); }
        else if ((c == '/' || c == '-' || c == '.') && digits[n] && n < 2 && (!separator || separator == c)) { separator = c; ++n; }
        else return false;
    }
    if (n != 2 || !digits[2] || (separator != '/' && separator != locale().dateSeparator[0] && digits[0] != 4)) return false;
    std::string order = digits[0] == 4 ? "ymd" : locale().order;
    int y = 0, m = 0, d = 0;
    for (std::size_t i = 0; i < 3; ++i) (order[i] == 'y' ? y : order[i] == 'm' ? m : d) = v[i];
    int width = digits[order.find('y')];
    if (width <= 2) y += y < 30 ? 2000 : 1900;                                     // 4D's default century pivot
    if (!validDate(y, m, d)) return false;
    days = double(daysFrom(y, m, d));
    return true;
}
static bool parseTime(std::string s, double& seconds) {
    int shift = -1;
    std::string low = lower(s);
    for (const std::string& k : {std::string("am"), std::string("pm")}) if (low.size() > 2 && low.compare(low.size() - 2, 2, k) == 0) { shift = k == "pm"; s = trim(s.substr(0, s.size() - 2)); break; }
    int v[3] = {}, digits[3] = {}, n = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') { if (++digits[n] > 4) return false; v[n] = v[n] * 10 + (c - '0'); }
        else if (c == ':' && digits[n] && n < 2) ++n;
        else return false;
    }
    if (!n || !digits[n] || v[1] > 59 || v[2] > 59) return false;
    if (shift >= 0) { if (v[0] < 1 || v[0] > 12) return false; v[0] = v[0] % 12 + shift * 12; }
    seconds = v[0] * 3600.0 + v[1] * 60 + v[2];
    return true;
}
Typed recognise(const std::string& text) {
    std::string s = trim(text);
    Typed t;
    if (s.empty() || s.size() > 64) return t;
    double a = 0, b = 0;
    if (parseLocalNumber(s, a)) return {Typed::number, a};
    if (s.back() == '%' && parseLocalNumber(s.substr(0, s.size() - 1), a)) return {Typed::number, a / 100, true};
    if (parseDate(s, a)) return {Typed::date, a};
    if (parseTime(s, a)) return {Typed::time, a};
    if (std::size_t i = s.find(' '); i != std::string::npos && parseDate(s.substr(0, i), a) && parseTime(trim(s.substr(i)), b)) return {Typed::dateTime, a * 86400 + b};
    std::string l = lower(s);
    if (l == "true" || l == "false") return {Typed::boolean, l == "true" ? 1.0 : 0.0};
    return t;
}

// ---- cell names -----------------------------------------------------------------------------------------------------------

std::string columnName(std::int32_t c) {
    std::string s;
    for (; c > 0; c = (c - 1) / 26) s.insert(s.begin(), char('A' + (c - 1) % 26));
    return s;
}
std::int32_t columnNumber(const std::string& s) {
    if (s.empty() || s.size() > 3) return 0;
    std::int32_t n = 0;
    for (char c : s) { if (c >= 'a' && c <= 'z') c = char(c - 32); if (c < 'A' || c > 'Z') return 0; n = n * 26 + (c - 'A' + 1); }
    return n;
}
std::string cellName(Pos p) { return columnName(p.col) + std::to_string(p.row); }

}  // namespace pv
