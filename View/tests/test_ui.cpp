// The editor driven as the plugin drives it: input, then run, then a frame. PV_KEEP_PNG=folder keeps the pictures.
#include "ui/Editor.h"
#include "core/Strings.h"
#include "core/Text.h"
#include "fake_host.h"
#include "render/Render.h"
#include "test.h"
#include <cstdlib>
#include <fstream>

using namespace pv;
namespace {
using ui::Input;
using T = Input::Type;
struct Screen {
    Session s;
    AreaPtr a;
    ui::Editor e;
    int w, h;
    double k;
    Bytes px;
    Screen(int width = 900, int height = 600, double scale = 1) : a(s.ptr()), e(s.ptr()), w(width), h(height), k(scale) {
        render::install();
        s.host.dialogs = true;
        a->kind = Area::Kind::form;
        a->properties[area::inputTrigger] = trigger::inputKey | trigger::inputEnter | trigger::doubleClick;
        frame(2);
        send({T::focusIn});
    }
    void frame(int n = 1) { px.resize(std::size_t(w * k) * std::size_t(h * k) * 4); for (int i = 0; i < n; ++i) { e.setViewport(w, h, k); e.render(px.data(), int(w * k), int(h * k), std::size_t(w * k) * 4); e.run(s.host); } }
    bool send(const Input& i) { e.setViewport(w, h, k); bool b = e.handle(i); e.run(s.host); return b; }
    void at(T t, Point p, std::uint32_t m = 0, int clicks = 1, bool right = false) { Input i{t}; i.at = p; i.modifiers = m; i.clicks = clicks; i.right = right; send(i); }
    void click(Point p, std::uint32_t m = 0, int clicks = 1, bool right = false) { at(T::mouseMove, p, m); at(T::mouseDown, p, m, clicks, right); frame(2); at(T::mouseUp, p, m, clicks, right); frame(3); }
    void drag(Point from, Point to, std::uint32_t m = 0) { at(T::mouseDown, from, m); at(T::mouseMove, {(from.x + to.x) / 2, (from.y + to.y) / 2}, m); at(T::mouseMove, to, m); frame(); at(T::mouseUp, to, m); frame(2); }
    void key(ui::Key n, std::uint32_t m = 0) { Input i{T::key}; i.key = n; i.modifiers = m; send(i); frame(2); }
    void type(const char* t, std::uint32_t m = 0) { for (char16_t c : toUtf16(t)) { Input i{T::text}; i.text = std::u16string(1, c); i.modifiers = m; send(i); } frame(2); }
    Point cell(int c, int r) { auto b = e.cellRect({c, r}); return b ? Point{b->x + b->width / 2, b->y + b->height / 2} : Point{-1, -1}; }
    std::string text(int c, int r) { return a->document.display({c, r}); }
    void keep(const char* name) { frame(2); if (const char* d = std::getenv("PV_KEEP_PNG")) { auto b = render::encodePixels(px.data(), int(w * k), int(h * k), std::size_t(w * k) * 4, k); std::ofstream f(std::string(d) + "/" + name, std::ios::binary); f.write(reinterpret_cast<const char*>(b.value.data()), std::streamsize(b.value.size())); } }
};
}  // namespace

TEST(ui_typing) {
    Screen u;
    u.click(u.cell(2, 3));
    CHECK_EQ(u.a->current.col, 2);
    CHECK_EQ(u.a->current.row, 3);
    u.type("12.5");
    CHECK(u.a->entry.has_value());
    CHECK(u.e.caret().has_value());
    u.key(ui::Key::enter);
    CHECK_EQ(u.text(2, 3), std::string("12.5"));
    CHECK_EQ(u.a->current.row, 4);
    u.type("=");
    u.click(u.cell(2, 3));                                    // points at the cell
    CHECK_EQ(toUtf8(u.a->entry->text), std::string("=B3"));
    u.drag(u.cell(2, 1), u.cell(2, 3));
    CHECK_EQ(toUtf8(u.a->entry->text), std::string("=B1:B3"));
    u.type("*2");
    u.key(ui::Key::escape);
    CHECK(!u.a->entry);
    CHECK_EQ(u.text(2, 4), std::string(""));
    u.type("=B3*2");
    u.key(ui::Key::tab);
    CHECK_EQ(u.text(2, 4), std::string("25"));
    CHECK_EQ(u.a->current.col, 3);
    u.click(u.cell(2, 3), 0, 1);
    u.at(T::mouseDown, u.cell(2, 3), 0, 2);
    u.at(T::mouseUp, u.cell(2, 3), 0, 2);
    CHECK(u.a->entry.has_value());
    u.key(ui::Key::backspace);
    u.key(ui::Key::backspace);
    u.key(ui::Key::enter);
    CHECK_EQ(u.text(2, 3), std::string("12"));
    CHECK_EQ(u.text(2, 4), std::string("24"));
    u.type("z", ui::command);
    CHECK_EQ(u.text(2, 4), std::string("25"));
    Input m{T::marked};
    m.text = u"\u306B\u307B";
    m.caretInMarked = 2;
    u.click(u.cell(4, 4));
    u.send(m);
    u.frame(2);
    CHECK(u.a->entry && u.a->entry->text.empty());
    u.keep("ime.png");
    u.type("\u65E5\u672C");
    u.key(ui::Key::enter);
    CHECK_EQ(u.text(4, 4), std::string("\u65E5\u672C"));
}
TEST(ui_selection) {
    Screen u;
    u.drag(u.cell(2, 2), u.cell(4, 5));
    CHECK((u.a->selection.ranges() == std::vector<Range>{{2, 2, 4, 5}}));
    CHECK_EQ(u.a->current.row, 2);
    u.click(u.cell(5, 8), ui::command);
    CHECK_EQ(u.a->selection.ranges().size(), std::size_t(2));
    u.click(u.cell(1, 1));
    u.click(u.cell(3, 3), ui::shift);
    CHECK((u.a->selection.ranges() == std::vector<Range>{{1, 1, 3, 3}}));
    Rect c = u.e.cellsRect();
    u.click({c.x + 150, c.y - 8});
    CHECK_EQ(u.a->selection.ranges()[0].left, 2);
    CHECK_EQ(u.a->selection.ranges()[0].bottom, u.a->document.sheet().rows);
    u.drag({c.x + 107, c.y - 8}, {c.x + 157, c.y - 8});       // the edge of column A
    CHECK_EQ(u.a->document.columnWidth(1), 158);
    u.key(ui::Key::home, ui::command);
    for (int i = 0; i < 60; ++i) u.key(ui::Key::down);
    CHECK_EQ(u.a->current.row, 61);
    CHECK(u.a->rows[0].scroll > 0);
    CHECK(u.e.cellRect({1, 61}).has_value());
    double z = u.a->get(area::zoom);
    Input p{T::magnify};
    p.at = u.cell(2, 61);
    p.dy = 1.5;
    u.send(p);
    CHECK_EQ(double(u.a->get(area::zoom)), z * 1.5);
    Input w{T::wheel};
    w.at = p.at;
    w.dy = 5000;
    u.send(w);
    CHECK_EQ(u.a->rows[0].scroll, 0.0);
}
TEST(ui_panes_and_drag) {
    Screen u;
    u.a->properties[area::dragTrigger] = trigger::click;
    u.a->properties[area::dragAllowed] = u.a->properties[area::dropAllowed] = 1023;
    u.a->properties[area::dropMode] = 2;
    u.s.run("PV SET CELL TEXT VALUE", u.s.area, 1, 1, "moved");
    u.click(u.cell(1, 1));
    u.drag(u.cell(1, 1), u.cell(3, 4));
    CHECK_EQ(u.text(3, 4), std::string("moved"));
    CHECK_EQ(u.text(1, 1), std::string(""));
    Rect c = u.e.cellsRect();
    u.drag({c.right() + 7, c.y - u.a->get(area::columnHeadersHeight) + 4}, {c.right() + 7, c.y + 200});       // the split box
    CHECK_EQ(u.a->rows.size(), std::size_t(2));
    u.frame(2);
    u.keep("panes.png");
}
TEST(ui_menus_and_dialogs) {
    Screen u(900, 600, 2);
    for (int p : {area::menuBar, area::standardBar, area::numbersBar, area::styleBar, area::bordersBar, area::formulaBar}) u.a->properties[std::size_t(p)] = 1;
    for (int r = 1; r <= 12; ++r) for (int c = 1; c <= 5; ++c) u.a->document.setValue({c, r}, c == 1 ? Value::ofText("Row " + std::to_string(r)) : Value::of(r * c * 3.25));
    u.s.host.records = {{Value::ofText("Ann"), Value::ofText("Oslo"), Value::of(1), Value::ofDate(1)}};
    u.s.host.selection = {0};
    u.frame(3);
    u.drag(u.cell(2, 2), u.cell(3, 6));
    u.keep("editor.png");
    u.click({62, 11});
    CHECK(u.e.usesKeyboard());
    u.keep("menu.png");
    u.key(ui::Key::escape);
    u.key(ui::Key::escape);
    CHECK(!u.e.usesKeyboard());
    for (int c : {109, 111, 112, 118, 123, 125, 127, 129, 131, 136, 139, 154, 160, 170, 173, 176, 187, 188, 193, 194, 195, 202, 209, 210, 213, 214, 215, 217, 218, 219, 235}) {
        CHECK_EQ(int(runCommand(u.s.host, u.a, c)), 0);
        u.frame(3);
        u.e.run(u.s.host);
        u.frame(3);
        CHECK(u.e.usesKeyboard());
        u.keep(("dialog" + std::to_string(c) + ".png").c_str());
        u.key(ui::Key::escape);
        if (u.e.usesKeyboard()) { u.key(ui::Key::escape); std::printf("second escape for %d\n", c); }
        CHECK(!u.e.usesKeyboard());
    }
    // Find: type, Return.
    runCommand(u.s.host, u.a, 125);
    u.frame(3);
    u.type("row 7");
    u.key(ui::Key::enter);
    u.frame(3);
    CHECK_EQ(u.a->current.row, 7);
    CHECK_EQ(u.a->current.col, 1);
    // Width.
    runCommand(u.s.host, u.a, 173);
    u.frame(3);
    u.type("a", ui::command);
    u.type("55");
    u.key(ui::Key::enter);
    CHECK_EQ(u.a->document.columnWidth(1), 55);
}
TEST(ui_themes) {
    Screen u(700, 420, 2);
    for (int p : {area::menuBar, area::standardBar, area::styleBar, area::formulaBar}) u.a->properties[std::size_t(p)] = 1;
    u.a->document.setValue({1, 1}, Value::ofText("Dark"));
    u.a->document.setProperty({1, 1, 1, 1}, prop::backEven, 0xFFEE88);
    u.a->document.setProperty({1, 1, 1, 1}, prop::backOdd, 0xFFEE88);
    u.e.setTheme(true, false);
    u.keep("dark.png");
    u.e.setTheme(false, true);
    u.keep("contrast.png");
    u.e.setTheme(false, false);
    u.e.setLanguage("ja");
    u.a->dialog = 187;
    u.frame(3);
    u.keep("japanese.png");
}
TEST(ui_small) {
    Screen u(80, 30, 2);
    u.keep("small.png");
    CHECK(!u.e.takesText());
}
