// Damaged input for every reader: view_fuzz [seconds [seed]]. Reports the input that crashes in fuzz-last.bin.
// Build it with -fsanitize=address,undefined to see what an ordinary build hides.
#include "codec/Codec.h"
#include "codec/Zip.h"
#include "core/Json.h"
#include "formula/Formula.h"
#include "render/Render.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>

using namespace pv;
namespace {
std::mt19937 rng;
Bytes bytes(const std::string& s) { return {s.begin(), s.end()}; }
std::string text(const Bytes& b) { return {b.begin(), b.end()}; }

Bytes damage(Bytes b) {
    static const char* kNasty[] = {"\"", "<", ">", "&#x110000;", "&#0;", "\xff\xfe", "\xed\xa0\x80", "-1", "2147483648", "1e999", "NaN", "\r", "\0", "]]>", "<!DOCTYPE a [<!ENTITY b \"c\">]>", "((((((((", "XFD1048576", "{{{{", "[[[["};
    for (int n = 1 + int(rng() % 6); n--;) {
        if (b.empty()) b.push_back(1);
        std::size_t at = rng() % b.size(), len = std::min<std::size_t>(1 + rng() % 40, b.size() - at);
        switch (rng() % 7) {
            case 0: b[at] = std::uint8_t(rng()); break;
            case 1: b[at] ^= std::uint8_t(1u << (rng() % 8)); break;
            case 2: b.erase(b.begin() + long(at), b.begin() + long(at + len)); break;
            case 3: { Bytes c(b.begin() + long(at), b.begin() + long(at + len)); b.insert(b.begin() + long(rng() % (b.size() + 1)), c.begin(), c.end()); break; }
            case 4: { std::string s = kNasty[rng() % std::size(kNasty)]; b.insert(b.begin() + long(at), s.begin(), s.end()); break; }
            case 5: if (rng() % 4 == 0) b.resize(at); break;
            default: for (std::size_t k = at; k < at + len; ++k) if (b[k] >= '0' && b[k] <= '9') b[k] = std::uint8_t('0' + rng() % 10);
        }
    }
    return b;
}
void touch(Document& d) {
    for (std::int32_t r = 1; r <= 6; ++r) for (std::int32_t c = 1; c <= 6; ++c) d.display({c, r});
}
}  // namespace

int main(int argc, char** argv) {
    double seconds = argc > 1 ? std::atof(argv[1]) : 1;
    unsigned seed = argc > 2 ? unsigned(std::atoi(argv[2])) : 1;
    rng.seed(seed);
    render::install();
    Document d;
    d.setText({1, 1}, "a \"b\", <c>");
    d.setText({2, 1}, "12.5");
    d.setText({3, 1}, "=Sum(B1:B1)*2");
    d.setText({4, 2}, "=If(B1>3;\"yes\";\"no\")");
    d.setText({5, 3}, "2024-02-29");
    const Range used = d.used();
    const std::string svg = R"~(<svg xmlns="http://www.w3.org/2000/svg" width="40" height="30"><defs><linearGradient id="g"><stop offset="0" stop-color="red"/></linearGradient></defs><g transform="scale(2)"><path d="M0 0L10 10C1 2 3 4 5 6Z" fill="url(#g)"/><text x="1" y="9">x</text></g></svg>)~";
    const Bytes xlsx = writeXlsx(d);
    struct Target { const char* name; Bytes seed; std::function<void(const Bytes&)> run; long count = 0; };
    std::vector<Target> targets{
        {"csv", writeCsv(d, used), [](const Bytes& b) { Document e; readCsv(b, e); touch(e); }},
        {"text", bytes(writeText(d, used)), [](const Bytes& b) { Document e; readText(b, e); touch(e); }},
        {"sylk", writeSylk(d, used), [](const Bytes& b) { Document e; readSylk(b, e); touch(e); }},
        {"json", bytes(R"({"a":[1,2.5e3,"x\u00e9\ud83d\ude00",null,true,{"b":{}}],"c":"\n"})"), [](const Bytes& b) { json::Value v; if (json::parse(text(b), v)) { json::Value w; if (!json::parse(v.dump(), w)) std::abort(); } }},
        {"formula", bytes("=If(And(A1>2;$B$3<=Sum(A1:C9));\"x\"+String(-1.5);Round(Pi*2^3;2))"), [](const Bytes& b) { Document e; e.setText({1, 1}, text(b)); touch(e); }},
        {"zip", xlsx, [](const Bytes& b) { Document e; readXlsx(b, e); touch(e); }},
        {"ooxml", xlsx, [](const Bytes& b) {                     // a sound ZIP with one damaged part
            ZipReader r; r.open(b); ZipWriter w; auto names = r.names(); std::size_t k = rng() % names.size(), i = 0;
            for (const auto& n : names) { std::string t = r.text(n); if (i++ == k) t = text(damage(bytes(t))); w.add(n, t); }
            Document e; readXlsx(w.finish(), e); touch(e); }},
        {"svg", bytes(svg), [](const Bytes& b) { makePicture(b); }},
    };
    auto start = std::chrono::steady_clock::now();
    auto now = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
    double worst = 0;
    const char* slow = "";
    while (now() < seconds) for (Target& t : targets) for (int i = 0; i < 20; ++i) {
        Bytes b = std::string(t.name) == "ooxml" ? t.seed : damage(t.seed);
        { std::ofstream f("fuzz-last.bin", std::ios::binary); f.write(reinterpret_cast<const char*>(b.data()), long(b.size())); }
        double at = now();
        t.run(b);
        ++t.count;
        if (now() - at > worst) { worst = now() - at; slow = t.name; if (worst > 2) { std::printf("fuzz: %s took %.1f s\n", slow, worst); return 1; } }
    }
    std::remove("fuzz-last.bin");
    for (const Target& t : targets) std::printf("%s %ld  ", t.name, t.count);
    std::printf("\nfuzz: ok, seed %u, slowest %.0f ms (%s)\n", seed, worst * 1000, slow);
}
