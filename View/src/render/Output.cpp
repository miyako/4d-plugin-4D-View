// Pictures of cells, pages and the renderer that the commands use.
#include "Skia.h"
#include "Version.h"
#include "core/Format.h"
#include "core/Text.h"

#include "include/core/SkColorSpace.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/docs/SkPDFDocument.h"
#include "include/docs/SkPDFJpegHelpers.h"
#include "include/encode/SkJpegEncoder.h"
#include "include/svg/SkSVGCanvas.h"

#include <algorithm>
#include <cmath>

namespace pv::render {
namespace {
SkImageInfo info(int w, int h) { return SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType, SkColorSpace::MakeSRGB()); }
Bytes bytesOf(SkDynamicMemoryWStream& s) { auto d = s.detachAsData(); return {d->bytes(), d->bytes() + d->size()}; }
SkPDF::Metadata metadata(const Document& d) {
    SkPDF::Metadata m = SkPDF::JPEG::MetadataWithCallbacks();
    m.fTitle = d.sheet().info.title.c_str();
    m.fAuthor = d.sheet().info.author.c_str();
    m.fSubject = d.sheet().info.subject.c_str();
    m.fCreator = "4D View";
    m.fProducer = SkString((std::string("4D View ") + kVersion).c_str());
    return m;
}

Result<Bytes> picture(Area& a, const Range& r, std::int32_t format, double scale) {
    Document& d = a.document;
    if (!d.valid(r)) return {{}, Err::range};
    Rect box = d.cellRect(r);
    if (box.width <= 0 || box.height <= 0) return {{}, Err::emptyPicture};
    CellPaint o;
    o.horizontal = a.get(area::horGrid);
    o.vertical = a.get(area::vertGrid);
    o.pictures = a.pictures;
    o.references = a.references;
    auto draw = [&](SkCanvas& c) { c.translate(SkScalar(-box.x), SkScalar(-box.y)); paintCells(c, a, r, o); };
    SkDynamicMemoryWStream out;
    if (format == 103) {
        if (box.width > 14400 || box.height > 14400) return {{}, Err::tooManyCells};                     // the limit of PDF
        auto pdf = SkPDF::MakeDocument(&out, metadata(d));
        if (!pdf) return {{}, Err::memory};
        draw(*pdf->beginPage(SkScalar(box.width), SkScalar(box.height)));
        pdf->endPage();
        pdf->close();
        return {bytesOf(out), Err::ok};
    }
    if (format == 106) {
        if (r.count() > 200000) return {{}, Err::tooManyCells};
        { auto c = SkSVGCanvas::Make(SkRect::MakeWH(SkScalar(box.width), SkScalar(box.height)), &out, SkSVGCanvas::kConvertTextToPaths_Flag); draw(*c); }
        return {bytesOf(out), Err::ok};
    }
    if (box.width * box.height > 4e8) return {{}, Err::tooManyCells};
    scale = std::min({scale, std::sqrt(1.2e8 / (box.width * box.height)), 32000 / box.width, 32000 / box.height});
    int w = std::max(1, int(std::lround(box.width * scale))), h = std::max(1, int(std::lround(box.height * scale)));
    auto s = SkSurfaces::Raster(info(w, h));
    if (!s) return {{}, Err::memory};
    s->getCanvas()->clear(SK_ColorWHITE);
    s->getCanvas()->scale(SkScalar(scale), SkScalar(scale));
    o.scale = scale;
    draw(*s->getCanvas());
    SkPixmap m;
    if (!s->peekPixels(&m)) return {{}, Err::memory};
    if (format == 105) { SkJpegEncoder::Options q; q.fQuality = 90; if (!SkJpegEncoder::Encode(&out, m, q)) return {{}, Err::memory}; return {bytesOf(out), Err::ok}; }
    return encodePixels(m.addr(), w, h, m.rowBytes(), scale);
}

// #d and the other codes of page headers.
std::string expand(const std::string& text, Area& a, int page, int pages) {
    double now = a.document.time(), day = std::floor(now / 86400), s = now - day * 86400;
    std::string o;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '#' || i + 1 >= text.size()) { o += text[i]; continue; }
        std::string_view rest = std::string_view(text).substr(i + 1);
        if (rest.starts_with("\xE2\x88\x82")) { o += formatDateTime(day, 0, true, false, 4); i += 3; continue; }          // #∂
        switch (rest[0]) {
            case 'd': o += formatDateTime(day, 0, true, false, 2); break;
            case 'c': o += formatDateTime(day, 0, true, false, 4); break;
            case 'D': o += formatDateTime(day, 0, true, false, 3); break;
            case 'p': o += std::to_string(page); break;
            case 'P': o += std::to_string(pages); break;
            case 'h': o += formatDateTime(0, s, false, true, 18); break;
            case 'H': o += formatDateTime(0, s, false, true, 17); break;
            case 'F': o += a.name.empty() ? a.document.sheet().info.title : a.name; break;
            default: o += '#'; continue;
        }
        ++i;
    }
    return o;
}
struct Strip { double left = 0, top = 0; };
Strip strip(Area& a) { const PrintSetup& p = a.document.sheet().print; return p.v[8] ? Strip{double(a.get(area::rowHeadersWidth)), double(a.get(area::columnHeadersHeight))} : Strip{}; }
double headerHeight(Area& a, int from) {
    const PrintSetup& p = a.document.sheet().print;
    double h = 0;
    Look k = lookOf(a.document, a.document.sheetStyle(-3));
    for (int i = from; i < from + 3; ++i) if (!p.headers[std::size_t(i)].empty()) h = std::max(h, measure(toUtf16(p.headers[std::size_t(i)]), k).height + 4);
    return h;
}
void paintPage(SkCanvas& c, Area& a, const Layout& l, std::size_t n) {
    const PrintSetup& p = a.document.sheet().print;
    const Page& page = l.pages[n];
    CellPaint o;
    o.horizontal = o.vertical = p.v[12] != 0;
    o.pictures = a.pictures;
    o.references = a.references;
    Strip t = strip(a);
    Rect whole{1e9, 1e9, 0, 0};
    double right = 0, bottom = 0;
    for (const auto& [r, b] : page.blocks) {
        Rect cells = a.document.cellRect(r);
        c.save();
        c.clipRect(skRect({b.x - (t.left ? t.left * l.scale : 1), b.y - (t.top ? t.top * l.scale : 1), b.width + t.left * l.scale + 2, b.height + t.top * l.scale + 2}));
        c.translate(SkScalar(b.x), SkScalar(b.y));
        c.scale(SkScalar(l.scale), SkScalar(l.scale));
        c.save();
        c.translate(SkScalar(-cells.x), SkScalar(-cells.y));
        paintCells(c, a, r, o);
        c.restore();
        whole.x = std::min(whole.x, b.x); whole.y = std::min(whole.y, b.y);
        right = std::max(right, b.right()); bottom = std::max(bottom, b.bottom());
        if (t.top && b.y <= page.blocks[0].second.y + 0.01) { c.save(); c.translate(0, SkScalar(-t.top)); paintHeaders(c, a, false, r.left, r.right, t.top, o); c.restore(); }
        if (t.left && b.x <= page.blocks[0].second.x + 0.01) { c.save(); c.translate(SkScalar(-t.left), 0); paintHeaders(c, a, true, r.top, r.bottom, t.left, o); c.restore(); }
        c.restore();
    }
    if (p.v[11]) {
        SkPaint q;
        q.setStyle(SkPaint::kStroke_Style);
        q.setStrokeWidth(1);
        q.setAntiAlias(true);
        c.drawRect(skRect({whole.x - t.left * l.scale, whole.y - t.top * l.scale, right - whole.x + t.left * l.scale, bottom - whole.y + t.top * l.scale}), q);
    }
    Style st = a.document.sheetStyle(-3);
    Look k = lookOf(a.document, st);
    k.color = std::uint32_t(std::max(0, st.get(prop::textOdd)));
    double width = l.width - p.v[0] - p.v[2];
    for (int i = 0; i < 6; ++i) {
        if (p.headers[std::size_t(i)].empty()) continue;
        std::u16string text = toUtf16(expand(p.headers[std::size_t(i)], a, int(n) + 1, int(l.pages.size())));
        double h = measure(text, k).height, y = i < 3 ? l.frame.y - 4 - h : l.height - p.v[3] - h;
        paintText(c, text, k, {double(p.v[0]), y, width, h}, Align(i % 3), false);
    }
}
Result<Bytes> pdfOf(Area& a, int* pages) {
    Layout l = paginate(a);
    const PrintSetup& p = a.document.sheet().print;
    int from = p.v[28] > 0 ? p.v[28] : 1, to = p.v[29] > 0 ? std::min<int>(p.v[29], int(l.pages.size())) : int(l.pages.size());
    *pages = std::max(0, to - from + 1);
    if (!*pages) return {{}, Err::nothingToPrint};
    SkDynamicMemoryWStream out;
    auto pdf = SkPDF::MakeDocument(&out, metadata(a.document));
    if (!pdf) return {{}, Err::memory};
    for (int i = from; i <= to; ++i) { paintPage(*pdf->beginPage(SkScalar(l.width), SkScalar(l.height)), a, l, std::size_t(i - 1)); pdf->endPage(); }
    pdf->close();
    return {bytesOf(out), Err::ok};
}
// A list of the cells with a formula, as a sheet of its own.
bool formulaList(Area& a, Area& t) {
    Document& d = a.document;
    Range in = d.sheet().print.area.left ? d.sheet().print.area : d.all();
    std::vector<std::pair<Pos, std::string>> list;
    d.sheet().grid.each(in, [&](Pos p, const Cell& c) { if (c.formula) list.push_back({p, ""}); });
    if (list.empty()) return false;
    t.name = a.name;
    t.document.reset(2, std::int32_t(list.size()));
    t.document.edit().print = d.sheet().print;
    PrintSetup& p = t.document.edit().print;
    p.area = {};
    p.v[4] = p.v[5] = p.v[6] = p.v[7] = p.v[8] = 0;
    double width = p.v[13] - p.v[0] - p.v[2];
    t.document.setSize(false, 1, 1, 70);
    t.document.setSize(false, 2, 2, std::max(60, int(width * 100 / (p.v[20] > 0 ? p.v[20] : 100)) - 71));
    t.document.setProperty({1, 1, 2, std::int32_t(list.size())}, prop::vertical, 1);
    t.document.setProperty({2, 1, 2, std::int32_t(list.size())}, prop::wrap, 1);
    Look k = lookOf(t.document, t.document.style({2, 1}));
    for (std::size_t i = 0; i < list.size(); ++i) {
        std::int32_t y = std::int32_t(i) + 1;
        std::string f = "=" + d.formulaText(list[i].first);
        t.document.setValue({1, y}, Value::ofText(cellName(list[i].first)));
        t.document.setValue({2, y}, Value::ofText(f));
        t.document.setSize(true, y, y, std::max(19, int(std::ceil(measure(toUtf16(f), k, t.document.columnWidth(2) - 6).height)) + 4));
    }
    return true;
}
Result<Bytes> formulas(Area& a, int* pages) {
    Area t;
    if (!formulaList(a, t)) return {{}, Err::nothingToPrint};
    return pdfOf(t, pages);
}

class SkiaRenderer final : public Renderer {
    double textWidth(const std::string& t, const Style& s, const Document& d) override { return measure(toUtf16(t), lookOf(d, s)).width; }
    double textHeight(const std::string& t, const Style& s, const Document& d, double w) override { return measure(toUtf16(t), lookOf(d, s), w).height; }
    Result<Bytes> picture(Area& a, const Range& r, std::int32_t f, double scale) override { return render::picture(a, r, f, scale); }
    Result<Bytes> print(Area& a, bool f, int* pages) override { int n = 0; if (!pages) pages = &n; return f ? formulas(a, pages) : pdfOf(a, pages); }
    int pageCount(Area& a) override { return int(paginate(a).pages.size()); }
    std::vector<std::string> families() override { return render::families(); }
};
}  // namespace

Result<Bytes> sheetImage(Area& a, bool list, int number, double scale, int* width, int* height) {
    Area t;
    if (list && !formulaList(a, t)) return {{}, Err::nothingToPrint};
    Area& shown = list ? t : a;
    const PrintSetup& p = shown.document.sheet().print;
    return pageImage(shown, paginate(shown), std::size_t((p.v[28] > 0 ? p.v[28] : 1) - 1 + number), scale, width, height);
}
Layout paginate(Area& a) {
    Document& d = a.document;
    const PrintSetup& p = d.sheet().print;
    Layout l;
    l.width = std::max(72, p.v[13]);
    l.height = std::max(72, p.v[14]);
    l.scale = p.v[20] >= 10 && p.v[20] <= 1000 ? p.v[20] / 100.0 : 1;
    Range in = p.area;
    if (in.left == 0 || !d.valid(in)) {
        // The whole sheet ends at the last cell in use; "adjust" leaves out cells that only have a style.
        Range u = d.used(p.v[10] != 0);
        for (const FloatingPicture& f : d.sheet().pictures) if (a.pictures) { u.right = std::max(u.right, d.columnAt(d.columnLeft(f.anchor.col) + f.dx + f.width - 1)); u.bottom = std::max(u.bottom, d.rowAt(d.rowTop(f.anchor.row) + f.dy + f.height - 1)); }
        if (!u.right || !u.bottom) return l;
        in = {1, 1, u.right, u.bottom};
    } else if (p.v[10]) { Range u = d.used(true); if (u.left && u.right >= in.left && u.bottom >= in.top) { in.right = std::min(in.right, u.right); in.bottom = std::min(in.bottom, u.bottom); } }
    Strip t = strip(a);
    double above = headerHeight(a, 0), below = headerHeight(a, 3);
    l.frame = {double(p.v[0]), std::max(double(p.v[1]), above + p.v[16]), 0, 0};
    l.frame.width = std::max(20.0, l.width - p.v[0] - p.v[2]);
    l.frame.height = std::max(20.0, l.height - p.v[3] - below - l.frame.y);
    double w = l.frame.width / l.scale - t.left, h = l.frame.height / l.scale - t.top;
    auto repeat = [&](int i, std::int32_t most) { std::pair<std::int32_t, std::int32_t> v{p.v[std::size_t(i)], p.v[std::size_t(i + 1)]}; if (v.second < v.first) v.second = v.first; return v.first >= 1 && v.second <= most ? v : std::pair<std::int32_t, std::int32_t>{0, 0}; };
    auto columns = repeat(4, d.sheet().columns), rows = repeat(6, d.sheet().rows);
    struct Cut { std::int32_t from, to; bool again; };
    auto cut = [&](bool isRows, std::int32_t first, std::int32_t last, double room, std::pair<std::int32_t, std::int32_t> again) {
        std::vector<Cut> v;
        double extra = again.first ? (isRows ? d.rowTop(again.second + 1) - d.rowTop(again.first) : d.columnLeft(again.second + 1) - d.columnLeft(again.first)) : 0;
        if (extra > room * 0.8) extra = 0, again = {0, 0};                                  // would leave no room for the rest
        for (std::int32_t i = first; i <= last;) {
            bool with = again.first && i > again.second;
            double left = room - (with ? extra : 0);
            std::int32_t k = i;
            for (; k <= last; ++k) {
                double size = isRows ? d.rowHeight(k) : d.columnWidth(k);
                if (k > i && ((isRows ? d.sheet().rowDims : d.sheet().columnDims).at(k).breakBefore || size > left + 0.01)) break;
                left -= size;
            }
            v.push_back({i, k - 1, with});
            i = k;
        }
        return v;
    };
    auto xs = cut(false, in.left, in.right, w, columns), ys = cut(true, in.top, in.bottom, h, rows);
    if (std::int64_t(xs.size()) * std::int64_t(ys.size()) > 100000) ys.resize(100000 / xs.size());
    for (const Cut& x : xs) for (const Cut& y : ys) {                                         // down, then to the right
        Page g;
        g.body = {x.from, y.from, x.to, y.to};
        Rect body = d.cellRect(g.body);
        double rx = x.again ? d.columnLeft(columns.second + 1) - d.columnLeft(columns.first) : 0, ry = y.again ? d.rowTop(rows.second + 1) - d.rowTop(rows.first) : 0;
        double left = l.frame.x + t.left * l.scale, top = l.frame.y + t.top * l.scale;
        double bw = std::min(body.width, w - rx), bh = std::min(body.height, h - ry);
        if (p.v[9]) { left += std::max(0.0, (l.frame.width - (t.left + rx + bw) * l.scale) / 2); top += std::max(0.0, (l.frame.height - (t.top + ry + bh) * l.scale) / 2); }
        auto add = [&](const Range& r, double px, double py, double pw, double ph) { if (pw > 0 && ph > 0) g.blocks.push_back({r, {left + px * l.scale, top + py * l.scale, pw * l.scale, ph * l.scale}}); };
        if (rx > 0 && ry > 0) add({columns.first, rows.first, columns.second, rows.second}, 0, 0, rx, ry);
        if (ry > 0) add({x.from, rows.first, x.to, rows.second}, rx, 0, bw, ry);
        if (rx > 0) add({columns.first, y.from, columns.second, y.to}, 0, ry, rx, bh);
        add(g.body, rx, ry, bw, bh);
        if (!g.blocks.empty()) l.pages.push_back(std::move(g));
    }
    return l;
}
Result<Bytes> pageImage(Area& a, const Layout& l, std::size_t page, double scale, int* w, int* h) {
    int x = std::max(1, int(std::lround(l.width * scale))), y = std::max(1, int(std::lround(l.height * scale)));
    if (page >= l.pages.size() || double(x) * y > 1e8) return {{}, Err::outOfRange};
    Bytes b(std::size_t(x) * std::size_t(y) * 4);
    auto s = SkSurfaces::WrapPixels(info(x, y), b.data(), std::size_t(x) * 4);
    s->getCanvas()->clear(SK_ColorWHITE);
    s->getCanvas()->scale(SkScalar(scale), SkScalar(scale));
    paintPage(*s->getCanvas(), a, l, page);
    if (w) *w = x;
    if (h) *h = y;
    return {std::move(b), Err::ok};
}

#if !defined(_WIN32)
bool setIcuData(const void*) { return true; }                // ICU data is inside the static library
static void loadIcu() {}
#else
void loadIcu();
#endif
void install() {
    static const bool once = [] { loadIcu(); setRenderer(new SkiaRenderer); setRasterizer([](const Picture& p, double scale) { return rasterize(p, scale); }); return true; }();
    (void)once;
}

}  // namespace pv::render
