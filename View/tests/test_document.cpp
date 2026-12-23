#include "core/Document.h"
#include "core/Format.h"
#include "test.h"
#include <chrono>

using namespace pv;

static double at(Document& d, int c, int r) { return d.value({c, r}).number; }

TEST(recalculation) {
    Document d;
    d.setText({1, 1}, "2");
    d.setText({2, 1}, "=A1*10");
    d.setText({3, 1}, "=B1+A1");
    CHECK_EQ(at(d, 3, 1), 22.0);
    d.setText({1, 1}, "3");
    CHECK_EQ(at(d, 3, 1), 33.0);
    d.setText({1, 1}, "=C1");
    CHECK(d.value({3, 1}).error == FormulaError::cycle);
    d.setText({1, 1}, "1");
    CHECK_EQ(at(d, 3, 1), 11.0);
    d.setText({4, 4}, "=D4+1");
    CHECK(d.value({4, 4}).error == FormulaError::cycle);
    d.setText({5, 1}, "=Sum(E2:E4)");
    d.setText({5, 2}, "=E3");
    d.setText({5, 3}, "7");
    CHECK_EQ(at(d, 5, 1), 14.0);
}
TEST(long_chain) {
    Document d;
    d.setText({1, 1}, "1");
    for (int i = 2; i <= 60000; ++i) d.setText({1, i}, "=A" + std::to_string(i - 1) + "+1");
    auto t = std::chrono::steady_clock::now();
    CHECK_EQ(at(d, 1, 60000), 60000.0);
    CHECK(std::chrono::steady_clock::now() - t < std::chrono::seconds(5));
}
TEST(structure) {
    Document d;
    for (int i = 1; i <= 4; ++i) d.setValue({1, i}, Value::of(i));
    d.setText({2, 1}, "=Sum(A1:A4)");
    d.setText({2, 6}, "=A4*2");
    d.setName({1, 3}, "Three", true);
    CHECK(d.insert(true, 3, 2) == Err::ok);
    CHECK_EQ(d.formulaText({2, 1}), "Sum(A1:A6)");
    CHECK_EQ(d.formulaText({2, 8}), "A6*2");
    CHECK_EQ(at(d, 2, 8), 8.0);
    CHECK_EQ(d.nameAt({1, 5}), "Three");
    CHECK(d.remove(true, 6, 1) == Err::ok);
    CHECK_EQ(d.formulaText({2, 7}), "#REF!*2");
    CHECK(d.value({2, 7}).error == FormulaError::reference);
    CHECK_EQ(at(d, 2, 1), 6.0);
    CHECK(d.insert(false, 1, 1) == Err::ok);
    CHECK_EQ(d.formulaText({3, 1}), "Sum(B1:B5)");
    CHECK(d.insertCells({2, 1, 2, 1}, true) == Err::ok);
    CHECK_EQ(at(d, 2, 2), 1.0);
    CHECK_EQ(d.formulaText({3, 1}), "Sum(B2:B6)");
    CHECK(d.deleteCells({2, 1, 2, 1}, true) == Err::ok);
    CHECK_EQ(at(d, 2, 1), 1.0);
    d.setValue({1, 65535}, Value::of(1));
    CHECK(d.insert(true, 1, 1) == Err::outOfRange);
}
TEST(copy_paste_fill_move) {
    Document d;
    d.setText({1, 1}, "5");
    d.setText({2, 1}, "=A1+$A$1");
    d.setProperty({2, 1, 2, 1}, prop::bold, 1);
    Clip k = d.copy({1, 1, 2, 1});
    d.paste(k, {1, 3}, partAll);
    CHECK_EQ(d.formulaText({2, 3}), "A3+$A$1");
    CHECK_EQ(d.style({2, 3}).get(prop::bold), 1);
    d.paste(k, {5, 5}, partValues);
    CHECK_EQ(at(d, 6, 5), 10.0);
    CHECK_EQ(d.formulaText({6, 5}), "");
    d.setText({3, 1}, "=A1*2");
    CHECK(d.fill({3, 1, 3, 10}, true) == Err::ok);
    CHECK_EQ(d.formulaText({3, 10}), "A10*2");
    CHECK(d.move({1, 1, 1, 1}, {8, 8}) == Err::ok);
    CHECK_EQ(d.formulaText({2, 1}), "H8+$H$8");
    CHECK_EQ(at(d, 2, 1), 10.0);
    CHECK(d.value({1, 1}).empty());
}
TEST(styles) {
    Document d;
    std::int32_t s = 5;
    d.edit().sheets.push_back({s, "Title", {}, false});
    d.edit().sheets.back().style.set(prop::size, 20);
    d.setProperty({1, 1, 2048, 65535}, prop::italic, 1);
    d.setProperty({2, 1, 2, 65535}, prop::basedOn, s);
    CHECK_EQ(d.style({2, 9}).get(prop::size), 20);
    CHECK_EQ(d.style({2, 9}).get(prop::italic), 1);
    CHECK_EQ(d.style({2, 9}).get(prop::face), 2);
    CHECK_EQ(d.rangeProperty({1, 1, 2048, 65535}, prop::italic), 1);
    CHECK_EQ(d.rangeProperty({1, 1, 3, 65535}, prop::size), 65535);
    d.setProperty({2, 9, 2, 9}, prop::horizontal, 3);
    CHECK_EQ(d.rangeProperty({1, 1, 3, 65535}, prop::horizontal), 255);
    d.setProperty({1, 1, 2048, 65535}, prop::horizontal, 2);     // the later command wins
    CHECK_EQ(d.style({2, 9}).get(prop::horizontal), 2);
    CHECK(d.setProperty({1, 1, 1, 1}, prop::horizontal, 9) == Err::alignment);
    CHECK(d.setProperty({1, 1, 1, 1}, prop::backEven, -1) == Err::ok);
    CHECK_EQ(d.style({1, 1}).get(prop::backEven), -3);
    CHECK(d.sheet().grid.stored() < 5);
}
TEST(borders) {
    Document d;
    BorderFrame f;
    f.e[1] = {7, 0xFF0000};
    d.setBorders({1, 12, 2, 12}, f);
    CHECK_EQ(d.bordersAt({2, 11}).bottom.style, 7);
    CHECK_EQ(d.bordersAt({3, 11}).bottom.style, 0);
    BorderFrame g;
    for (Edge& e : g.e) e = {1, 0};
    d.setBorders({3, 1, 3, 65535}, g);
    CHECK_EQ(d.bordersAt({2, 500}).right.style, 1);
    CHECK_EQ(d.bordersAt({3, 65535}).bottom.style, 1);
    d.clearBorders({3, 400, 3, 600});
    CHECK_EQ(d.bordersAt({2, 500}).right.style, 0);
    CHECK_EQ(d.bordersAt({2, 300}).right.style, 1);
}
TEST(geometry) {
    Document d;
    d.setSize(false, 2, 3, 50);
    d.changeDims(false, 5, 5, [](Dimension& x) { x.hidden = true; });
    CHECK_EQ(d.columnLeft(4), 208.0);
    CHECK_EQ(d.columnLeft(6), 316.0);
    CHECK_EQ(d.columnAt(207.9), 3);
    CHECK_EQ(d.columnAt(316), 6);
    CHECK_EQ(d.rowTop(65536), 65535.0 * 19);
    CHECK_EQ(d.rowAt(1e9), 65535);
    for (int c : {1, 2, 3, 4, 6, 2048}) CHECK_EQ(d.columnAt(d.columnLeft(c)), c);
}
TEST(sorting) {
    Document d;
    const char* names[] = {"pear", "Apple", "", "fig", "apple"};
    for (int i = 0; i < 5; ++i) { d.setText({1, i + 1}, names[i]); d.setValue({2, i + 1}, Value::of(i)); d.setText({3, i + 1}, "=B" + std::to_string(i + 1) + "*2"); }
    CHECK(d.sort({1, 1, 3, 5}, true, {{1, true}, {2, false}}) == Err::ok);
    CHECK_EQ(d.value({1, 1}).text(), "apple");
    CHECK_EQ(at(d, 2, 1), 4.0);
    CHECK_EQ(at(d, 3, 1), 8.0);
    CHECK_EQ(at(d, 2, 5), 2.0);                   // the blank one is last
    CHECK(d.sort({1, 1, 3, 5}, true, {{7, true}}) == Err::column);
}
TEST(undo) {
    Document d;
    d.setText({1, 1}, "1");
    d.beginProgram();
    CHECK(!d.canUndo());
    d.begin("Typing");
    d.setText({1, 1}, "2");
    d.beginProgram();
    d.setText({1, 2}, "x");
    d.beginProgram();
    d.setText({1, 3}, "y");
    CHECK(d.undo());
    CHECK(d.value({1, 2}).empty() && at(d, 1, 1) == 2);
    CHECK(d.undo());
    CHECK_EQ(at(d, 1, 1), 1.0);
    CHECK(d.redo() && d.redo());
    CHECK_EQ(d.value({1, 3}).text(), "y");
}
TEST(calls_to_4d) {
    Document d;
    d.setText({1, 1}, "=Factorial(4)+vTotal");
    CHECK(!d.ready({1, 1}));
    for (int round = 0; round < 3 && !d.ready({1, 1}); ++round) for (const Request& r : d.takeRequests()) d.answer(r, Value::of(r.call.name == "vTotal" ? 1 : 24));
    CHECK_EQ(at(d, 1, 1), 25.0);
    d.forbidden = true;
    d.recalculate(true);
    CHECK(d.value({1, 1}).error == FormulaError::blocked);
    d.allowedMethods = {"factorial"};
    d.allowedVariables = {"vtotal"};
    d.recalculate(true);
    CHECK(!d.ready({1, 1}));
    CHECK_EQ(d.takeRequests().size(), std::size_t(1));
}
TEST(dynamic_area) {
    Document d;
    Dynamic k;
    k.columns = {{DynamicColumn::Kind::array, "aName", "", 0, 0, 0}, {DynamicColumn::Kind::array, "aQty", "", 0, 0, 0}};
    k.rows = 1000000;
    d.resize(2048, 1000000);
    d.setDynamic(k);
    CHECK(!d.ready({2, 150}));
    auto r = d.takeRequests();
    CHECK(r.size() == 1 && r[0].page == 1);
    std::vector<std::vector<Value>> page(2);
    for (int i = 0; i < 100; ++i) { page[0].push_back(Value::ofText("n")); page[1].push_back(Value::of(i)); }
    d.answerPage(1, page);
    CHECK_EQ(at(d, 2, 150), 49.0);
    CHECK_EQ(d.sheet().grid.stored(), std::size_t(0));
    CHECK(d.insert(true, 5, 1) == Err::linkedArea);
}
TEST(used_range_follows) {
    Document d;
    auto same = [&] { Range u = d.used(false); Document e = d; e.setValue({1000, 1000}, Value::of(1)); e.setValue({1000, 1000}, {}); return u == e.used(false); };
    unsigned x = 1;
    for (int i = 0; i < 2000; ++i) {
        x = x * 1103515245 + 12345;
        Pos p{std::int32_t(x >> 16) % 12 + 1, std::int32_t(x >> 8) % 150 + 1};
        d.setValue(p, i % 3 ? Value{} : Value::of(i));
        if (!same()) { CHECK(same()); break; }
    }
    d.setValue({3, 3}, Value::of(1e50));
    CHECK(!formatDateTime(1e50, 1e50, true, true, 1).empty());
    CHECK(!formatDateTime(-1e50, std::nan(""), true, true, 6).empty());
}
TEST(many_cells) {
    Document d;
    auto t = std::chrono::steady_clock::now();
    for (int r = 1; r <= 20000; ++r) for (int c = 1; c <= 10; ++c) d.setValue({c, r}, Value::of(r * c));
    d.setText({12, 1}, "=Sum(A1:J20000)");
    CHECK_EQ(at(d, 12, 1), 20000.0 * 20001 / 2 * 55);
    CHECK(std::chrono::steady_clock::now() - t < std::chrono::seconds(5));
}
