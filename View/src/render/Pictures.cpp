// Pictures: decoding, SVG, the six mapping modes. From 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT).
#include "Skia.h"
#include "third_party/externals/zlib/zlib.h"

#include "include/codec/SkCodec.h"
#include "include/codec/SkGifDecoder.h"
#include "include/codec/SkJpegDecoder.h"
#include "include/codec/SkPngDecoder.h"
#include "include/codec/SkWebpDecoder.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkPngEncoder.h"
#include "modules/skresources/include/SkResources.h"
#include "modules/skshaper/include/SkShaper_factory.h"
#include "modules/skshaper/include/SkShaper_harfbuzz.h"
#include "modules/skshaper/include/SkShaper_skunicode.h"
#include "modules/skunicode/include/SkUnicode_icu.h"
#include "modules/svg/include/SkSVGDOM.h"
#include "modules/svg/include/SkSVGRenderContext.h"
#include "modules/svg/include/SkSVGSVG.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <list>
#include <mutex>

namespace pv::render {

static double linear(double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }
static double gamma(double v) { v = std::clamp(v, 0.0, 1.0); return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055; }
// Lightness inverted in OKLab and kept between the dark page (0.2) and near-white (0.97).
std::uint32_t adaptColor(std::uint32_t c) {
    double r = linear((c >> 16 & 255) / 255.0), g = linear((c >> 8 & 255) / 255.0), b = linear((c & 255) / 255.0);
    double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b), m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b),
           s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    double L = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, A = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s, B = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
    L = 0.97 - L * 0.77;
    l = L + 0.3963377774 * A + 0.2158037573 * B;
    m = L - 0.1055613458 * A - 0.0638541728 * B;
    s = L - 0.0894841775 * A - 1.2914855480 * B;
    l = l * l * l; m = m * m * m; s = s * s * s;
    auto byte = [](double v) { return std::uint32_t(std::lround(gamma(v) * 255)); };
    return byte(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s) << 16 | byte(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s) << 8 | byte(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s);
}

double contrastOf(std::uint32_t a, std::uint32_t b) {
    auto light = [](std::uint32_t c) { return 0.2126 * linear((c >> 16 & 255) / 255.0) + 0.7152 * linear((c >> 8 & 255) / 255.0) + 0.0722 * linear((c & 255) / 255.0); };
    double x = light(a), y = light(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
std::uint32_t adaptText(std::uint32_t c, std::int32_t fill) {
    const std::uint32_t back = fill < 0 ? kDarkPage : adaptColor(std::uint32_t(fill)), text = adaptColor(c);
    const double goal = std::min(4.5, contrastOf(c, fill < 0 ? 0xFFFFFF : std::uint32_t(fill)));
    if (contrastOf(text, back) >= goal) return text;
    const std::uint32_t end = contrastOf(0xFFFFFF, back) >= contrastOf(0, back) ? 0xFFFFFF : 0;
    for (std::uint32_t k = 1; k < 16; ++k) {
        std::uint32_t mixed = 0;
        for (int at : {16, 8, 0}) mixed |= ((text >> at & 255) * (16 - k) + (end >> at & 255) * k) / 16 << at;
        if (contrastOf(mixed, back) >= goal) return mixed;
    }
    return end;
}

static std::unique_ptr<SkCodec> codec(const Bytes& b) {
    auto data = SkData::MakeWithCopy(b.data(), b.size());
    if (SkPngDecoder::IsPng(b.data(), b.size())) return SkPngDecoder::Decode(data, nullptr);
    if (SkJpegDecoder::IsJpeg(b.data(), b.size())) return SkJpegDecoder::Decode(data, nullptr);
    if (SkGifDecoder::IsGif(b.data(), b.size())) return SkGifDecoder::Decode(data, nullptr);
    if (SkWebpDecoder::IsWebp(b.data(), b.size())) return SkWebpDecoder::Decode(data, nullptr);
    return nullptr;
}
namespace {
struct Shapers final : SkShapers::Factory {                  // HarfBuzz with font fallback, for <text> in SVG pictures
    sk_sp<SkUnicode> unicode = SkUnicodes::ICU::Make();
    std::unique_ptr<SkShaper> makeShaper(sk_sp<SkFontMgr> fallback) override { return SkShapers::HB::ShaperDrivenWrapper(unicode, std::move(fallback)); }
    std::unique_ptr<SkShaper::BiDiRunIterator> makeBidiRunIterator(const char* t, size_t n, uint8_t level) override { return SkShapers::unicode::BidiRunIterator(unicode, t, n, level); }
    std::unique_ptr<SkShaper::ScriptRunIterator> makeScriptRunIterator(const char* t, size_t n, SkFourByteTag script) override { return SkShapers::HB::ScriptRunIterator(t, n, script); }
    SkUnicode* getUnicode() override { return unicode.get(); }
};
std::mutex& pictureMutex() { static auto* m = new std::mutex; return *m; }
template <class T> struct Cache {
    std::list<std::pair<PicturePtr, T>> items;
    std::size_t bytes = 0;
    template <class F> T get(const PicturePtr& key, F make) {
        for (auto i = items.begin(); i != items.end(); ++i) if (i->first == key) { items.splice(items.begin(), items, i); return items.front().second; }
        items.emplace_front(key, make(*key));
        bytes += key->bytes.size();
        while (items.size() > 1 && (items.size() > 64 || bytes > 128u << 20)) { bytes -= items.back().first->bytes.size(); items.pop_back(); }
        return items.front().second;
    }
};
// Only data: URIs are resolved, so a picture cannot reach the network or other files.
sk_sp<SkSVGDOM> dom(const Bytes& b) {
    SkMemoryStream s(b.data(), b.size());
    return SkSVGDOM::Builder().setFontManager(fontManager()).setTextShapingFactory(sk_make_sp<Shapers>())
        .setResourceProvider(skresources::DataURIResourceProviderProxy::Make(nullptr, skresources::ImageDecodeStrategy::kPreDecode, fontManager())).make(s);
}
SkSize svgSize(SkSVGDOM& d) {
    SkSize s = d.getRoot()->intrinsicSize(SkSVGLengthContext(SkSize::Make(0, 0)));
    if (s.isEmpty()) if (auto& v = d.getRoot()->getViewBox(); v.has_value()) s = SkSize::Make(v->width(), v->height());
    return s.isEmpty() ? SkSize::Make(300, 150) : s;
}
bool stretch(SkCanvas& canvas, const PicturePtr& p, const Rect& box) {              // the whole picture into the box
    if (p->mime == "image/svg+xml") {
        static auto* cache = new Cache<sk_sp<SkSVGDOM>>;
        std::lock_guard g(pictureMutex());
        auto d = cache->get(p, [](const Picture& k) { return dom(k.bytes); });
        if (!d) return false;
        SkSize s = svgSize(*d);
        canvas.save();
        canvas.translate(SkScalar(box.x), SkScalar(box.y));
        canvas.scale(SkScalar(box.width) / s.width(), SkScalar(box.height) / s.height());
        canvas.clipRect(SkRect::MakeSize(s));
        d->setContainerSize(s);
        d->render(&canvas);
        canvas.restore();
        return true;
    }
    auto i = image(p);
    if (!i) return false;
    canvas.drawImageRect(i, skRect(box), SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear));
    return true;
}
}  // namespace
sk_sp<SkImage> image(const PicturePtr& p) {
    if (!p || p->bytes.empty()) return nullptr;
    static auto* cache = new Cache<sk_sp<SkImage>>;
    std::lock_guard g(pictureMutex());
    return cache->get(p, [](const Picture& k) -> sk_sp<SkImage> { auto c = codec(k.bytes); return c && double(c->dimensions().width()) * c->dimensions().height() <= 1e8 ? SkCodecs::DeferredImage(std::move(c)) : nullptr; });
}
bool paintPicture(SkCanvas& c, const PicturePtr& p, const Rect& box, std::int32_t mapping) {
    if (!p || box.width <= 0 || box.height <= 0) return false;
    double w = p->width > 0 ? p->width : box.width, h = p->height > 0 ? p->height : box.height;
    if (mapping == 5 || mapping == 0) return stretch(c, p, box);
    c.save();
    c.clipRect(skRect(box), true);
    bool ok = false;
    if (mapping == 4 || mapping == 6) {
        double f = std::min(box.width / w, box.height / h);
        double x = mapping == 6 ? (box.width - w * f) / 2 : 0, y = mapping == 6 ? (box.height - h * f) / 2 : 0;
        ok = stretch(c, p, {box.x + x, box.y + y, w * f, h * f});
    } else if (mapping == 2) ok = stretch(c, p, {box.x + (box.width - w) / 2, box.y + (box.height - h) / 2, w, h});
    else if (mapping == 3) { int n = 0; for (double y = 0; y < box.height; y += std::max(1.0, h)) for (double x = 0; x < box.width && n < 10000; x += std::max(1.0, w), ++n) ok = stretch(c, p, {box.x + x, box.y + y, w, h}); }
    else ok = stretch(c, p, {box.x, box.y, w, h});
    c.restore();
    return ok;
}

static SkImageInfo info(int w, int h) { return SkImageInfo::Make(w, h, kBGRA_8888_SkColorType, kPremul_SkAlphaType, SkColorSpace::MakeSRGB()); }
Pixels pixels(const Bytes& b) {
    Pixels p;
    auto c = codec(b);
    if (!c || c->dimensions().width() > 32768 || c->dimensions().height() > 32768) return p;
    p.width = c->dimensions().width();
    p.height = c->dimensions().height();
    p.bgra.resize(std::size_t(p.width) * std::size_t(p.height) * 4);
    if (c->getPixels(info(p.width, p.height), p.bgra.data(), std::size_t(p.width) * 4) != SkCodec::kSuccess) return {};
    return p;
}
static void put32(Bytes& b, std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(std::uint8_t(v >> s)); }
Bytes withResolution(const Bytes& png, double scale) {        // pHYs, so that 4D and others know the size in points
    if (png.size() < 33) return png;
    Bytes out(png.begin(), png.begin() + 33), d;              // signature and IHDR
    std::uint32_t v = std::uint32_t(std::lround(scale * 72 / 0.0254));
    put32(d, v); put32(d, v); d.push_back(1);
    put32(out, 9);
    std::size_t at = out.size();
    for (char c : std::string("pHYs")) out.push_back(std::uint8_t(c));
    out.insert(out.end(), d.begin(), d.end());
    put32(out, std::uint32_t(crc32(0, out.data() + at, 13)));
    out.insert(out.end(), png.begin() + 33, png.end());
    return out;
}
Result<Bytes> encodePixels(const void* bgra, int w, int h, std::size_t row, double scale) {
    SkDynamicMemoryWStream out;
    if (!SkPngEncoder::Encode(&out, SkPixmap(info(w, h), bgra, row), {})) return {{}, Err::memory};
    auto d = out.detachAsData();
    return {withResolution(Bytes(d->bytes(), d->bytes() + d->size()), scale), Err::ok};
}
Bytes rasterize(const Picture& p, double scale) {
    double w = std::max(1.0, p.width), h = std::max(1.0, p.height);
    scale = std::min(scale, std::sqrt(6e7 / (w * h)));
    int x = int(std::ceil(w * scale)), y = int(std::ceil(h * scale));
    auto s = SkSurfaces::Raster(info(x, y));
    if (!s) return {};
    s->getCanvas()->clear(SK_ColorTRANSPARENT);
    if (!paintPicture(*s->getCanvas(), std::make_shared<const Picture>(p), {0, 0, double(x), double(y)}, 5)) return {};
    SkPixmap m;
    if (!s->peekPixels(&m)) return {};
    return encodePixels(m.addr(), x, y, m.rowBytes(), scale).value;
}

}  // namespace pv::render
