#include "codec/Xml.h"
#include "codec/Zip.h"
#include "test.h"
#include <cstdlib>
#include <fstream>
#include <random>

using namespace pv;

TEST(deflate_round_trip) {
    std::mt19937 g(7);
    std::vector<Bytes> list{{}, {1}, Bytes(100000, 65)};
    Bytes noise, xml;
    for (int i = 0; i < 200000; ++i) noise.push_back(std::uint8_t(g()));
    for (int i = 0; i < 40000; ++i) { std::string s = "<c r=\"A" + std::to_string(i) + "\"><v>" + std::to_string(g() % 1000) + "</v></c>"; xml.insert(xml.end(), s.begin(), s.end()); }
    list.push_back(noise);
    list.push_back(xml);
    for (const Bytes& b : list) { Bytes p = deflate(b.data(), b.size()), o; CHECK(inflate(p.data(), p.size(), b.size(), o)); CHECK(o == b); }
    CHECK(deflate(xml.data(), xml.size()).size() < xml.size() / 5);
}
TEST(zip_round_trip) {
    ZipWriter w;
    std::string text(5000, 'x');
    w.add("a/b.xml", text);
    w.add("empty", "");
    w.add("日本.txt", "é");
    Bytes b = w.finish();
    ZipReader r;
    CHECK(r.open(b) == ZipReader::Status::ok);
    CHECK_EQ(r.text("a/b.xml"), text);
    CHECK_EQ(r.text("日本.txt"), "é");
    CHECK(r.has("empty"));
    std::mt19937 g(3);                            // damaged archives give an answer, not a crash
    for (int i = 0; i < 3000; ++i) { Bytes d = b; for (int k = 0; k < 4; ++k) d[g() % d.size()] = std::uint8_t(g()); if (g() % 3 == 0) d.resize(g() % d.size()); ZipReader q; if (q.open(d) == ZipReader::Status::ok) for (const auto& n : q.names()) q.text(n); }
}
TEST(xml_reader) {
    XmlReader x("<?xml version=\"1.0\"?><a:r x='1' r:id=\"i&amp;\"><!-- c --><b/>t&#233;<c><![CDATA[<z>]]></c></a:r>");
    using E = XmlReader::Event;
    CHECK(x.next() == E::open && x.name() == "r" && x.attribute("r:id") == "i&");
    CHECK(x.next() == E::open && x.name() == "b");
    CHECK(x.next() == E::close);
    CHECK(x.next() == E::text && x.text() == "té");
    CHECK(x.next() == E::open && x.content() == "<z>");
    CHECK(x.next() == E::close && x.next() == E::end);
    for (const char* bad : {"<a", "<a b>", "<a></b", "<!DOCTYPE a [<!ENTITY x \"y\">]><a>&x;</a>", "<a b='", "</a>"}) { XmlReader y(bad); E e; do e = y.next(); while (e != E::end && e != E::error); CHECK(e == E::error); }
}
