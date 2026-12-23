// What kind of picture some bytes are, and its size.
#include "Codec.h"
#include "Xml.h"
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace pv {

static Rasterizer& current() { static Rasterizer r; return r; }
void setRasterizer(Rasterizer r) { current() = std::move(r); }
const Rasterizer& rasterizer() { return current(); }

static double length(const std::string& s) {
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    std::string u = end ? end : "";
    if (u == "in") return v * 72;
    if (u == "cm") return v * 72 / 2.54;
    if (u == "mm") return v * 72 / 25.4;
    if (u == "pc") return v * 12;
    if (u == "%") return 0;
    return v;
}
PictureInfo pictureInfo(const Bytes& b) {
    auto be = [&](std::size_t i, int n) { std::uint32_t v = 0; for (int k = 0; k < n; ++k) v = v << 8 | b[i + std::size_t(k)]; return v; };
    auto starts = [&](const char* s, std::size_t n) { return b.size() >= n && !std::memcmp(b.data(), s, n); };
    if (starts("\x89PNG\r\n\x1a\n", 8) && b.size() >= 33) {
        PictureInfo r{"image/png", double(be(16, 4)), double(be(20, 4))};
        for (std::size_t i = 8; i + 12 <= b.size();) {                               // the resolution, when there is one
            std::size_t n = be(i, 4);
            if (!std::memcmp(&b[i + 4], "IDAT", 4) || n > b.size() - i - 12) break;
            if (!std::memcmp(&b[i + 4], "pHYs", 4) && n == 9 && b[i + 16] == 1 && be(i + 8, 4) > 1000) { r.width *= 72 / (be(i + 8, 4) * 0.0254); r.height *= 72 / (be(i + 12, 4) * 0.0254); break; }
            i += n + 12;
        }
        return r;
    }
    if (starts("\xFF\xD8\xFF", 3)) {
        double scale = 1;
        for (std::size_t i = 2; i + 9 < b.size();) {
            if (b[i] != 0xFF) { ++i; continue; }
            int m = b[i + 1];
            if (m == 0xFF || m == 0 || (m >= 0xD0 && m <= 0xD8)) { ++i; continue; }
            std::size_t n = be(i + 2, 2);
            if (m == 0xE0 && n >= 16 && i + 18 < b.size() && !std::memcmp(&b[i + 4], "JFIF", 4)) { double d = be(i + 12, 2) * (b[i + 11] == 2 ? 2.54 : 1); if (b[i + 11] && d >= 30) scale = 72 / d; }
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) return {"image/jpeg", be(i + 7, 2) * scale, be(i + 5, 2) * scale};
            i += n + 2;
        }
        return {};
    }
    if ((starts("GIF87a", 6) || starts("GIF89a", 6)) && b.size() > 10) return {"image/gif", double(b[6] | b[7] << 8), double(b[8] | b[9] << 8)};
    if (starts("BM", 2) && b.size() > 26) return {"image/bmp", double(b[18] | b[19] << 8 | b[20] << 16), std::fabs(double(std::int32_t(std::uint32_t(b[22]) | std::uint32_t(b[23]) << 8 | std::uint32_t(b[24]) << 16 | std::uint32_t(b[25]) << 24)))};
    if (starts("%PDF-", 5)) {
        std::string s(b.begin(), b.end());
        if (std::size_t i = s.find("/MediaBox"); i != std::string::npos && (i = s.find('[', i)) != std::string::npos) {
            double v[4] = {};
            const char* p = s.c_str() + i + 1;
            char* e = nullptr;
            for (double& x : v) { x = std::strtod(p, &e); p = e; }
            if (v[2] > v[0] && v[3] > v[1]) return {"application/pdf", v[2] - v[0], v[3] - v[1]};
        }
        return {"application/pdf", 612, 792};
    }
    std::string head(b.begin(), b.begin() + std::ptrdiff_t(std::min<std::size_t>(b.size(), 4096)));
    if (std::size_t i = head.find("<svg"); i != std::string::npos || head.find(":svg") != std::string::npos) {
        std::string_view all(reinterpret_cast<const char*>(b.data()), b.size());
        if (std::size_t d = head.find("<!DOCTYPE"); d != std::string::npos && d < i && i != std::string::npos) all = all.substr(i);
        XmlReader x(all);
        for (auto e = x.next(); e != XmlReader::Event::end && e != XmlReader::Event::error; e = x.next()) {
            if (e != XmlReader::Event::open) continue;
            if (x.name() != "svg") return {};
            double w = length(x.attribute("width")), h = length(x.attribute("height")), v[4] = {};
            std::string box = x.attribute("viewBox");
            for (char& c : box) if (c == ',') c = ' ';
            const char* p = box.c_str();
            char* q = nullptr;
            for (double& k : v) { k = std::strtod(p, &q); p = q; }
            if (w <= 0) w = h > 0 && v[3] > 0 ? h * v[2] / v[3] : v[2];
            if (h <= 0) h = v[2] > 0 ? w * v[3] / v[2] : v[3];
            return {"image/svg+xml", w > 0 ? w : 300, h > 0 ? h : 150};
        }
    }
    return {};
}
PicturePtr makePicture(Bytes b) {
    PictureInfo i = pictureInfo(b);
    if (i.mime.empty() || !(i.width > 0) || !(i.height > 0) || i.width > 1e6 || i.height > 1e6) return nullptr;
    return std::make_shared<const Picture>(Picture{std::move(b), i.mime, i.width, i.height});
}

}  // namespace pv
