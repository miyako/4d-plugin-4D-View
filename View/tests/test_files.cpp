#include "codec/Codec.h"
#include "codec/Zip.h"
#include "core/Format.h"
#include "test.h"
#include <cstdlib>
#include <fstream>
#include <random>

using namespace pv;

static Bytes bytes(const std::string& s) { return Bytes(s.begin(), s.end()); }
static std::string str(const Bytes& b) { return std::string(b.begin(), b.end()); }

static const char kSvg[] = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"20\"><rect width=\"40\" height=\"20\" fill=\"red\"/></svg>";

static void fill(Document& d) {
    d.setText({1, 1}, "Région");
    d.setText({2, 1}, "Total");
    for (int i = 2; i <= 6; ++i) { d.setText({1, i}, "R" + std::to_string(i)); d.setValue({2, i}, Value::of(i * 100.5)); }
    d.setText({2, 7}, "=Sum(B2:B6)");
    d.setText({3, 7}, "=CVCompound(1%;5;B7)");
    d.setText({4, 1}, "=Factorial(3)");
    d.setText({4, 2}, "=2*3^2");
    d.setValue({5, 1}, Value::ofDate(double(daysFrom(2002, 2, 21))));
    d.setValue({5, 2}, Value::ofTime(45000));
    d.setValue({5, 3}, Value::ofDateTime(double(daysFrom(2002, 2, 21)) * 86400 + 45000));
    d.setValue({5, 4}, Value::ofBool(true));
    d.setValue({5, 5}, Value::ofPicture(makePicture(bytes(kSvg))));
    d.setProperty({5, 1, 5, 1}, prop::formatDateTime, 3);
    d.setProperty({1, 1, 2, 1}, prop::bold, 1);
    d.setProperty({1, 1, 2, 1}, prop::backOdd, 0xFFE0A0);
    d.setProperty({2, 2, 2, 65535}, prop::formatNum, d.formatId("###,##0.00"));
    d.setProperty({2, 1, 2, 65535}, prop::minusOdd, 0xFF0000);
    BorderFrame f;
    f.e[1] = {7, 0x0000FF};
    d.setBorders({1, 7, 2, 7}, f);
    d.setSize(false, 1, 1, 150);
    d.setSize(true, 1, 1, 30);
    d.changeDims(false, 6, 6, [](Dimension& k) { k.hidden = true; k.header = "secret"; });
    d.setName({2, 7}, "Grand Total", true);
    d.setName({2, 2}, "First", true);
    d.setControl({6, 1}, {3, "vCheck", "onCheck", "Check me"});
    d.setLink({6, 2}, {Link::Kind::variable, "vLinked", 0, 0});
    d.edit().sheets.push_back({1, "Title", {}, false});
    d.edit().sheets.back().style.set(prop::size, 18);
    d.setProperty({1, 1, 1, 1}, prop::basedOn, 1);
    d.edit().info.title = "Sales <2026>";
    d.edit().print.headers[1] = "#F & page #p";
    d.edit().print.v[19] = 1;
    d.edit().print.area = {1, 1, 5, 7};
    FloatingPicture p;
    p.picture = makePicture(bytes(kSvg));
    p.anchor = {3, 3};
    p.dx = 4; p.width = 80; p.height = 40; p.mapping = 2; p.background = true;
    d.edit().pictures.push_back(p);
    for (int i = 0; i < 3 && !d.ready({4, 1}); ++i) for (const auto& r : d.takeRequests()) d.answer(r, Value::of(6));
}
static void same(Document& a, Document& b) {
    Range u = a.used(false);
    CHECK(u == b.used(false));
    for (int y = 1; y <= u.bottom; ++y) for (int x = 1; x <= u.right; ++x) {
        Pos p{x, y};
        if (x == 4 && y == 1) continue;             // a 4D call: the second document has not made it
        if (!(a.value(p) == b.value(p))) { std::printf("  %s: %s / %s\n", cellName(p).c_str(), a.display(p).c_str(), b.display(p).c_str()); CHECK(false); }
        CHECK(a.formulaText(p) == b.formulaText(p));
        CHECK(a.style(p) == b.style(p));
        CHECK(a.bordersAt(p) == b.bordersAt(p));
    }
}
TEST(xlsx_round_trip) {
    Document d, e;
    fill(d);
    json::Value area = json::Value::object();
    area.append("zoom", 150);
    Bytes x = writeXlsx(d, area);
    if (const char* f = std::getenv("PV_KEEP")) { std::ofstream o(f, std::ios::binary); o.write(reinterpret_cast<const char*>(x.data()), std::streamsize(x.size())); }
    Loaded l = readXlsx(x, e);
    CHECK(l.error == Err::ok && l.ours && l.warnings.empty());
    for (const auto& w : l.warnings) std::printf("  %s\n", w.c_str());
    CHECK_EQ(l.area["zoom"].number(), 150.0);
    same(d, e);
    CHECK(d.sheet().names == e.sheet().names);
    CHECK(d.sheet().sheets == e.sheet().sheets);
    CHECK(d.sheet().print == e.sheet().print);
    CHECK_EQ(e.sheet().pictures.size(), std::size_t(1));
    CHECK(e.sheet().pictures[0].background && e.sheet().pictures[0].picture->bytes == bytes(kSvg));
    CHECK(e.cell({6, 1})->extra->control.variable == "vCheck");
    CHECK(e.cell({6, 2})->extra->link.variable == "vLinked");
    CHECK_EQ(e.sheet().columnDims.at(6).header, "secret");
    CHECK_EQ(e.sheet().info.title, "Sales <2026>");
    Document again;                                                                   // saving what was read loses nothing either
    CHECK(readXlsx(writeXlsx(e, area), again).error == Err::ok);
    same(e, again);
}
// Another application rewrote the ordinary parts: only records whose cell is unchanged survive.
static Bytes rewrite(const Bytes& b, const std::string& part, const std::string& from, const std::string& to) {
    ZipReader r;
    r.open(b);
    ZipWriter w;
    for (const auto& n : r.names()) { std::string t = r.text(n); if (n == part) { std::size_t i = t.find(from); CHECK(i != std::string::npos); if (i != std::string::npos) t.replace(i, from.size(), to); } w.add(n, t); }
    return w.finish();
}
TEST(xlsx_edited_elsewhere) {
    Document d, e;
    fill(d);
    Bytes x = writeXlsx(d);
    Loaded l = readXlsx(rewrite(x, "xl/worksheets/sheet1.xml", "<f>(2*3)^2</f>", "<f>2*3^2</f>"), e);
    CHECK(l.error == Err::ok);
    CHECK_EQ(l.warnings.size(), std::size_t(1));                                      // the formula of D2
    CHECK_EQ(e.value({4, 2}).number, 18.0);
    CHECK_EQ(e.formulaText({3, 7}), "CVCompound(1%;5;B7)");                           // still ours
    CHECK_EQ(e.formulaText({2, 7}), "Sum(B2:B6)");
    CHECK(e.cell({6, 1}) && e.cell({6, 1})->extra);
    CHECK_EQ(e.style({1, 1}).get(prop::bold), 1);
    CHECK_EQ(e.style({1, 1}).get(prop::backOdd), 0xFFE0A0);
    CHECK_EQ(e.bordersAt({1, 6}).bottom.style, 7);
    CHECK_EQ(e.columnWidth(1), 150);
    CHECK_EQ(e.columnWidth(2), 108);
    CHECK_EQ(e.rowHeight(1), 30);
    CHECK_EQ(e.display({2, 2}), "201.00");
    CHECK(e.value({5, 1}).kind == Value::Kind::date);
    CHECK(e.value({5, 3}).kind == Value::Kind::dateTime);
    CHECK(e.name("grand total") != e.sheet().names.end());
    CHECK_EQ(e.sheet().print.headers[1], "#F & page #p");
}
TEST(workbook_for_excel) {
    Document d;
    d.setText({1, 1}, "=If(1>0;\"yes\";\"no\")");
    d.setText({1, 2}, "yes");
    ZipReader z;
    Bytes x_ = writeXlsx(d);
    z.open(x_);
    std::string sheet = z.text("xl/worksheets/sheet1.xml"), styles = z.text("xl/styles.xml");
    auto format = [&](const char* cell) {                                    // the cell's numFmtId
        std::size_t at = sheet.find(cell), end = sheet.find('>', at), n = 0, x = styles.find("<cellXfs");
        at = sheet.find(" s=\"", at);
        if (at < end) n = std::size_t(std::atoi(sheet.c_str() + at + 4));     // without one it is style 0
        for (++n; n--;) x = styles.find("numFmtId=\"", x + 1);
        return std::atoi(styles.c_str() + x + 10);
    };
    CHECK_EQ(format("r=\"A1\""), 0);
    CHECK_EQ(format("r=\"A2\""), 49);
    CHECK(sheet.find("<row r=\"1\" ht=\"19\" customHeight=\"1\">") != std::string::npos);
}
TEST(damaged_workbooks) {
    Document d;
    fill(d);
    Bytes x = writeXlsx(d);
    std::mt19937 g(11);
    for (int i = 0; i < 300; ++i) {
        ZipReader r;
        r.open(x);
        ZipWriter w;                                                                    // valid ZIP, damaged parts
        for (const auto& n : r.names()) { std::string t = r.text(n); if (!t.empty()) for (int k = 0; k < 3; ++k) t[g() % t.size()] = char(g()); if (g() % 4 == 0) t.resize(g() % (t.size() + 1)); w.add(n, t); }
        Document e;
        readXlsx(w.finish(), e);
        for (int y = 1; y < 9; ++y) for (int c = 1; c < 8; ++c) e.display({c, y});
    }
    Document e;
    CHECK(readAny(bytes("4PV\1\2\3"), "old.4PV", e).error == Err::legacyDocument);
    CHECK(readAny(bytes("PK\3\4 nothing"), "x.xlsx", e).error == Err::damaged);
}
TEST(csv) {
    Document d;
    CHECK(readCsv(bytes("a,\"b \"\"q\"\", c\",\r\n1,,\"x\r\ny\"\r\n=1+1,007,1.5\r\n"), d).error == Err::ok);
    CHECK_EQ(d.value({2, 1}).text(), "b \"q\", c");
    CHECK_EQ(d.value({3, 2}).text(), "x\r\ny");
    CHECK_EQ(d.value({1, 3}).text(), "=1+1");
    CHECK(d.cell({1, 3})->formula == nullptr);
    CHECK_EQ(d.value({2, 3}).text(), "007");
    CHECK_EQ(d.value({3, 3}).number, 1.5);
    CHECK_EQ(str(writeCsv(d, d.all(), false)), "a,\"b \"\"q\"\", c\",\r\n1,,\"x\r\ny\"\r\n=1+1,007,1.5\r\n");
    Loaded l = readCsv(bytes("a,b\r\nc,d\"e\r\n"), d);
    CHECK(l.error == Err::malformedCsv && l.warnings[0].find("record 2, field 2") != std::string::npos);
    CHECK(readCsv(bytes("\"abc"), d).error == Err::malformedCsv);
    CHECK(readCsv({}, d).error == Err::ok);
}
TEST(text_sylk_html) {
    Document d, e;
    d.setText({1, 1}, "a;b \"c\"");
    d.setValue({2, 1}, Value::of(-12.5));
    d.setValue({1, 2}, Value::ofDate(double(daysFrom(2026, 1, 2))));
    d.setProperty({1, 1, 1, 1}, prop::bold, 1);
    CHECK_EQ(writeText(d, d.all()), "a;b \"c\"\t-12.5\r01/02/26\t");
    Bytes s = writeSylk(d, d.all());
    CHECK(readAny(s, "x.slk", e).error == Err::ok);
    CHECK_EQ(e.value({1, 1}).text(), "a;b \"c\"");
    CHECK_EQ(e.value({2, 1}).number, -12.5);
    CHECK(e.value({1, 2}) == d.value({1, 2}));
    CHECK_EQ(e.style({1, 1}).get(prop::bold), 1);
    CHECK(writeHtml(d, d.all()).find("a;b &quot;c&quot;") != std::string::npos);
    auto rows = splitText("a\tb\r\n\"x\ny\"\tz\n", {});
    CHECK(rows.size() == 2 && rows[1][0] == "x\ny" && rows[1][1] == "z");
}
TEST(clip_round_trip) {
    Document d, e;
    fill(d);
    Clip k = d.copy({1, 1, 6, 7}), r;
    CHECK(readClip(writeClip(k), r));
    CHECK(e.paste(r, {1, 1}, partAll) == Err::ok);
    CHECK_EQ(e.formulaText({2, 7}), "Sum(B2:B6)");
    CHECK_EQ(e.display({2, 7}), d.display({2, 7}));
    CHECK_EQ(e.style({1, 1}).get(prop::size), 18);
    CHECK_EQ(e.bordersAt({2, 6}).bottom.style, 7);
    CHECK(e.value({5, 5}).picture() != nullptr);
    CHECK(!readClip(bytes("nonsense"), r));
}
TEST(large_workbook) {
    Document d, e;
    for (int r = 1; r <= 20000; ++r) for (int c = 1; c <= 5; ++c) d.setValue({c, r}, c == 1 ? Value::ofText("row " + std::to_string(r)) : Value::of(r * c / 7.0));
    Bytes x = writeXlsx(d);
    CHECK(x.size() < 2500000);
    CHECK(readXlsx(x, e).error == Err::ok);
    CHECK(e.value({5, 20000}) == d.value({5, 20000}));
}
