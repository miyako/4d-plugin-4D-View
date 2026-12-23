// What Skia draws: measured, paginated, and in the four picture formats. PV_KEEP_PNG=folder keeps the pictures.
#include "core/Format.h"
#include "core/Text.h"
#include "fake_host.h"
#include "render/Render.h"
#include "test.h"
#include <cstdlib>
#include <cstring>
#include <fstream>

using namespace pv;
namespace {
void keep(const char* name, const Bytes& b) { if (const char* d = std::getenv("PV_KEEP_PNG")) { std::ofstream f(std::string(d) + "/" + name, std::ios::binary); f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())); } }
std::uint32_t at(const render::Pixels& p, int x, int y) { const std::uint8_t* q = &p.bgra[std::size_t(y * p.width + x) * 4]; return std::uint32_t(q[2]) << 16 | std::uint32_t(q[1]) << 8 | q[0]; }
bool has(const Bytes& b, const char* s) { return std::search(b.begin(), b.end(), s, s + std::strlen(s)) != b.end(); }
int inked(const render::Pixels& p, int x0, int y0, int x1, int y1) { int n = 0; for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { std::uint32_t c = at(p, x, y); if ((c & 255) + (c >> 8 & 255) + (c >> 16) < 300) ++n; } return n; }
}  // namespace

TEST(render_text) {
    render::install();
    render::Look k;
    auto one = render::measure(u"Hello", k), wrapped = render::measure(u"Hello Hello Hello Hello", k, 60);
    CHECK(one.width > 20 && one.width < 45 && one.height > 10 && one.height < 20);
    CHECK(wrapped.height > one.height * 1.9);
    k.face = render::bold;
    CHECK(render::measure(u"Hello", k).width > one.width);
    CHECK_EQ(render::hitText(u"Hello", k, 200, {0, 5}), 0);
    CHECK_EQ(render::hitText(u"Hello", k, 200, {199, 5}), 5);
    CHECK_NEAR(render::caretRect(u"Hello", k, 200, 5).x, render::measure(u"Hello", k).width, 1);
    CHECK_NEAR(render::caretRect(u"", k, 200, 0, render::Align::right).x, 200, 0.01);
    CHECK(render::caretRect(u"a\nb", k, 200, 2).y > 5);
    CHECK_EQ(render::selectionRects(u"Hello", k, 200, 1, 3).size(), std::size_t(1));
    CHECK_EQ(render::clusterStart(u"e\u0301x", 1), 0);
    CHECK_EQ(render::clusterEnd(u"e\u0301x", 1), 2);
    CHECK(!render::families().empty());
}
TEST(render_cells) {
    render::install();
    Area a;
    Document& d = a.document;
    d.reset(10, 30);
    d.setValue({1, 1}, Value::ofText("A long text that runs over"));
    d.setValue({1, 2}, Value::ofText("Cut by its neighbour"));
    d.setValue({2, 2}, Value::of(-1234.5));
    d.setSize(false, 3, 3, 30);
    d.setValue({3, 3}, Value::of(123456789));
    d.setProperty({1, 4, 1, 4}, prop::backEven, 0xFF0000);
    d.setProperty({2, 4, 2, 4}, prop::rotation, 1);
    d.setSize(true, 4, 4, 60);
    d.setValue({2, 4}, Value::ofText("Turned"));
    auto r = renderer()->picture(a, {1, 1, 4, 6}, 104, 2);
    CHECK_EQ(int(r.error), 0);
    keep("cells.png", r.value);
    auto p = render::pixels(r.value);
    CHECK_EQ(p.width, int(d.cellRect({1, 1, 4, 6}).width) * 2);
    CHECK_EQ(at(p, 20, (19 * 3 + 30) * 2), 0xFF0000u);
    CHECK(inked(p, 218, 4, 270, 34) > 10);                    // the text of A1 over B1
    CHECK(inked(p, 216 + 4, 4 + 114, 216 + 200, 114 + 110) > 10);
    CHECK(has(r.value, "pHYs"));
    CHECK_EQ(int(renderer()->picture(a, {1, 1, 4, 6}, 103, 1).error), 0);
    CHECK(has(renderer()->picture(a, {1, 1, 4, 6}, 106, 1).value, "</svg>"));
    auto j = renderer()->picture(a, {1, 1, 4, 6}, 105, 1);
    CHECK(j.value.size() > 100 && j.value[0] == 0xFF && j.value[1] == 0xD8);
}
TEST(render_dark_text) {                                      // no text gets harder to read than it was, below 4.5
    for (std::uint32_t c : {0x000000u, 0x2E8540u, 0xC2334Du, 0x5B6673u, 0xFFFFFFu, 0x1F6FB4u, 0xDDDDDDu})
        for (std::int32_t f : {-1, 0xFFFFFF, 0x1F6FB4, 0x1B2A4A, 0xFFEE88, 0x808080, 0}) {
            double was = render::contrastOf(c, f < 0 ? 0xFFFFFF : std::uint32_t(f)), now = render::contrastOf(render::adaptText(c, f), f < 0 ? render::kDarkPage : render::adaptColor(std::uint32_t(f)));
            CHECK(now >= std::min(4.5, was) - 0.01);
        }
}
TEST(render_mapping) {                                        // a red 20 x 10 picture in each of the six ways
    render::install();
    Bytes red(20 * 10 * 4);
    for (std::size_t i = 0; i < red.size(); i += 4) { red[i + 2] = 255; red[i + 3] = 255; }
    auto png = render::encodePixels(red.data(), 20, 10, 80, 1);
    auto pic = makePicture(png.value);
    CHECK(pic != nullptr);
    if (!pic) return;
    const int expect[7][4] = {{}, {1, 0, 0, 0}, {0, 1, 0, 0}, {1, 1, 1, 1}, {1, 1, 0, 1}, {1, 1, 1, 1}, {0, 1, 0, 1}};      // corner, middle, bottom right, right middle
    for (int m = 1; m <= 6; ++m) {
        Area a;
        a.document.reset(3, 3);
        a.document.setSize(false, 1, 1, 101);
        a.document.setSize(true, 1, 1, 101);
        a.document.setValue({1, 1}, Value::ofPicture(pic));
        a.document.setProperty({1, 1, 1, 1}, prop::formatPicture, m);
        auto p = render::pixels(renderer()->picture(a, {1, 1, 1, 1}, 104, 1).value);
        auto red4 = [&](int x, int y) { return at(p, x, y) == 0xFF0000u ? 1 : 0; };
        int middle = m == 4 ? 25 : 50;
        CHECK_EQ(red4(2, 2), expect[m][0]);
        CHECK_EQ(red4(50, middle), expect[m][1]);
        CHECK_EQ(red4(97, 97), expect[m][2]);
        CHECK_EQ(red4(97, middle), expect[m][3]);
    }
}
TEST(render_pages) {
    render::install();
    Area a;
    Document& d = a.document;
    d.reset(20, 200);
    for (int y = 1; y <= 100; ++y) for (int x = 1; x <= 8; ++x) d.setValue({x, y}, Value::of(x * 1000 + y));
    PrintSetup& p = d.edit().print;
    p.headers[1] = "Page #p of #P";
    p.v[8] = p.v[12] = 1;
    p.v[6] = p.v[7] = 1;                                      // row 1 again on each page
    auto l = render::paginate(a);
    CHECK_EQ(l.pages.size() % 2, std::size_t(0));             // two pages wide
    CHECK(l.pages.size() >= 4);
    std::int64_t cells = 0;
    for (const auto& g : l.pages) { cells += g.body.count(); for (const auto& b : g.blocks) CHECK(b.second.right() <= l.frame.right() + 0.5 && b.second.bottom() <= l.frame.bottom() + 0.5); }
    CHECK_EQ(cells, std::int64_t(800));
    CHECK_EQ(l.pages[1].blocks.size(), std::size_t(2));
    int w = 0, h = 0;
    auto image = render::pageImage(a, l, 1, 1.5, &w, &h);
    CHECK_EQ(int(image.error), 0);
    keep("page2.png", render::encodePixels(image.value.data(), w, h, std::size_t(w) * 4, 1.5).value);
    int pages = 0;
    auto pdf = renderer()->print(a, false, &pages);
    CHECK_EQ(pages, int(l.pages.size()));
    CHECK(has(pdf.value, "%PDF"));
    keep("pages.pdf", pdf.value);
    p.v[28] = 2; p.v[29] = 3;
    renderer()->print(a, false, &pages);
    CHECK_EQ(pages, 2);
    CHECK_EQ(int(renderer()->print(a, true, &pages).error), int(Err::nothingToPrint));
    Area empty;
    CHECK_EQ(int(renderer()->print(empty, false, &pages).error), int(Err::nothingToPrint));
}
