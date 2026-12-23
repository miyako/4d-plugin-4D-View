#include "codec/Zip.h"
#include "commands/Internal.h"
#include "core/Strings.h"
#include "fake_host.h"
#include "test.h"
#include <fstream>

using namespace pv;

TEST(every_command_is_there) {
    CHECK_EQ(commandTable().size(), std::size_t(171));
    std::set<std::string> done;
    for (auto l : {detail::areaHandlers(), detail::cellHandlers(), detail::dataHandlers(), detail::fileHandlers()}) for (const auto& c : l) { CHECK(findCommand(c.name)); CHECK(done.insert(c.name).second); }
    CHECK_EQ(done.size(), std::size_t(171));
    for (std::size_t i = 0; i < commandTable().size(); ++i) CHECK_EQ(commandTable()[i].selector, int(i) + 2);
    for (std::int32_t c : allCommands()) for (const char* l : {"en", "ja"}) CHECK(commandName(l, c).rfind("cmd.", 0) != 0);
}
// Wrong areas, positions and types never crash and always give an error or a neutral result.
TEST(bad_arguments) {
    Session s;
    for (const CommandInfo& c : commandTable()) for (int mode = 0; mode < 5; ++mode) {
        std::vector<Arg> v;
        for (const auto& p : c.parameters) {
            std::string n = p.name;
            if (n == "area") { v.push_back({mode == 0 ? 999 : s.area}); continue; }
            if (mode == 4) { v.push_back({}); continue; }
            std::int32_t x = mode == 1 ? -1 : mode == 2 ? INT32_MAX : INT32_MIN;
            switch (p.kind) {
                case Kind::text: v.push_back({std::string(mode == 1 ? "" : "\xFF=(")}); break;
                case Kind::real: v.push_back({double(x) * 1e300}); break;
                case Kind::date: v.push_back({Value::ofDate(kNullDate)}); break;
                case Kind::time: v.push_back({Value::ofTime(x)}); break;
                case Kind::blob: v.push_back({Bytes{1, 2, 3}}); break;
                case Kind::picture: v.push_back({Value{}}); break;
                case Kind::array: v.push_back({mode == 1 ? ints({-1, 0}) : mode == 2 ? strings({"", "x"}) : ints({INT32_MAX})}); break;
                default: v.push_back({x});
            }
        }
        if (std::string(c.name) == "PV DELETE OFFSCREEN AREA" && mode) continue;
        CallResult r = call(s.host, c.selector, v);
        if (mode == 0 && !c.parameters.empty() && std::string(c.parameters[0].name) == "area") CHECK_EQ(int(r.error), 15);
    }
    CHECK_EQ(s.run("PV GOTO CELL", s.area, 1, 1), Err::ok);
}
TEST(values_and_formulas) {
    Session s;
    int a = s.area;
    s.run("PV SET CELL NUM VALUE", a, 1, 1, 12.5);
    CHECK_EQ(s.run("PV SET CELL FORMULA", a, 2, 1, "=A1*2"), Err::ok);
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 1), 25, 1e-9);
    CHECK_EQ(s.text("PV Get cell formula", a, 2, 1), std::string("=A1*2"));
    CHECK_EQ(s.run("PV SET CELL FORMULA", a, 2, 2, "=A1*("), Err::formula);
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 1), 1);
    s.run("PV SET CELL STRING VALUE", a, 1, 2, "=A1+1");
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 2), 13.5, 1e-9);
    s.run("PV SET CELL TEXT VALUE", a, 1, 3, "=A1+1");
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 3), std::string("=A1+1"));
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 1), std::string());
    double d = double(daysFrom(2026, 2, 3));
    s.run("PV SET CELL DATE TIME VALUE", a, 1, 4, Value::ofDate(d), Value::ofTime(3661));
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 4), 5);
    s.run("PV GET CELL DATE TIME VALUE", a, 1, 4);
    CHECK_EQ(s.out<Value>(3).number, d);
    CHECK_EQ(s.out<Value>(4).number, 3661.0);
    CHECK_EQ(s.run("PV SET CELL NUM VALUE", a, 51, 1, 1.0), Err::column);
    CHECK_EQ(s.run("PV SET CELL NUM VALUE", a, 1, 1001, 1.0), Err::row);
    s.run("PV GET LAST ERROR", a);
    CHECK_EQ(s.out<std::int32_t>(1), 61);
    s.run("PV GOTO CELL", a, 1, 1);
    s.run("PV GET LAST ERROR", 0);
    CHECK_EQ(s.out<std::int32_t>(1), 0);
    s.run("PV SET CELL NAME", a, 1, 1, "Price", 0);
    s.run("PV SET CELL FORMULA", a, 3, 1, "=Price+1");
    CHECK_NEAR(s.real("PV Get cell num value", a, 3, 1), 13.5, 1e-9);
    CHECK_EQ(s.run("PV SET CELL NAME", a, 1, 1, "12ab", 0), Err::cellName);
}
TEST(manual_copy_between_ranges) {                                            // the example of PV Copy to blob
    Session s;
    int a = s.area;
    const char* v[] = {"a", "b", "c", "d", "e", "f", "g", "h"};
    for (int i = 0; i < 8; ++i) s.run("PV SET CELL TEXT VALUE", a, i % 2 + 1, i / 2 + 1, v[i]);
    s.run("PV SELECT RANGE", a, 1, 1, 2, 2, 0);
    s.run("PV SPECIAL CUT", a, 1, 1, 1);
    s.run("PV SELECT RANGE", a, 1, 3, 2, 4, 0);
    s.run("PV Copy to blob", a);
    Bytes b = std::get<Bytes>(s.last.result.v);
    CHECK_EQ(s.run("PV SPECIAL PASTE", a, 1, 1, 1), Err::ok);
    s.run("PV GOTO CELL", a, 1, 1);
    CHECK_EQ(s.run("PV PASTE FROM BLOB", a, b, 1, 1, 1, 1), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 1), std::string("e"));
    CHECK_EQ(s.text("PV Get cell text value", a, 2, 2), std::string("h"));
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 3), std::string("a"));
    CHECK_EQ(s.text("PV Get cell text value", a, 2, 4), std::string("d"));
}
TEST(manual_sort_example) {
    Session s;
    int a = s.area, k[] = {3, 1, 2, 1}, m[] = {5, 6, 7, 8};
    for (int i = 0; i < 4; ++i) { s.run("PV SET CELL NUM VALUE", a, 3, i + 2, double(k[i])); s.run("PV SET CELL NUM VALUE", a, 4, i + 2, double(m[i])); }
    CHECK_EQ(s.run("PV SORT MANY", a, 2, 2, 6, 5, 1, ints({3, 4}), ints({0, 1})), Err::ok);
    int want[] = {8, 6, 7, 5};
    for (int i = 0; i < 4; ++i) CHECK_NEAR(s.real("PV Get cell num value", a, 4, i + 2), want[i], 0);
    CHECK_EQ(s.run("PV SORT COLUMN", a, 3, 2), Err::sort);                    // not allowed yet
    s.run("PV SET AREA PROPERTY", a, 20, 1);
    CHECK_EQ(s.run("PV SORT COLUMN", a, 4, 3), Err::ok);
    CHECK_NEAR(s.real("PV Get cell num value", a, 4, 1), 8, 0);
}
TEST(selection_commands) {
    Session s;
    int a = s.area;
    s.run("PV SELECT CELL", a, 1, 1, 0);
    s.run("PV SELECT CELL", a, 3, 3, 1);
    CHECK_EQ(s.number("PV Is cell selected", a, 3, 3), 1);
    CHECK_EQ(s.number("PV Is range selected", a, 1, 1, 3, 3), 0);
    s.run("PV SELECT RANGE", a, 1, 1, 5, 5, 0);
    s.run("PV SELECT RANGE", a, 2, 2, 3, 3, 2);
    s.run("PV GET SELECTED RANGES LIST", a);
    int n = 0;
    auto l = s.list(1), t = s.list(2), r = s.list(3), b = s.list(4);
    for (std::size_t i = 0; i < l.size(); ++i) n += (r[i] - l[i] + 1) * (b[i] - t[i] + 1);
    CHECK_EQ(n, 21);
    s.run("PV SELECT COLUMNS", a, 2, 3, 0);
    CHECK_EQ(s.number("PV Is column selected", a, 2), 1);
    CHECK_EQ(s.number("PV Is column selected", a, 4), 0);
    s.run("PV SELECT ALL", a, 0);
    CHECK_EQ(s.number("PV Is all selected", a), 1);
    s.run("PV SELECT ALL", a, 1);
    CHECK_EQ(s.number("PV Is all selected", a), 0);
    CHECK_EQ(s.run("PV SELECT CELL", a, 1, 1, 3), Err::selectAction);
    s.run("PV SELECT RANGE", a, 1, 1, 1, 3, 0);                              // Edit > Move
    for (int i = 1; i <= 3; ++i) s.run("PV SET CELL NUM VALUE", a, 1, i, double(i));
    s.run("PV SELECT CELL", a, 1, 4, 1);
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 124), Err::ok);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 6), 3, 0);
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 1), 0);
}
TEST(events_and_undo) {
    Session s;
    int a = s.area;
    int calls = 0;
    bool cancel = false;
    std::vector<std::int32_t> seen;
    s.host.methods["Event"] = [&](const std::vector<Arg>& v) { ++calls; seen.clear(); for (const Arg& x : v) seen.push_back(std::get<std::int32_t>(x.v)); s.run("PV GOTO CELL", a, 9, 9); return Value::ofBool(cancel); };
    s.run("PV ON EVENT", a, 8, "Event");
    CHECK_EQ(s.text("PV Get on event method", a, 8), std::string("Event"));
    s.run("PV GOTO CELL", a, 2, 3);
    CHECK_EQ(calls, 1);                                                      // the command in the method does not call it again
    CHECK((seen == std::vector<std::int32_t>{a, 8, 0, 2, 3, 0}));
    s.run("PV ON EVENT", a, 8, "");
    s.host.methods["No"] = [&](const std::vector<Arg>&) { return Value::ofBool(true); };
    s.run("PV ON EVENT", a, 8, "No");
    s.run("PV GOTO CELL", a, 4, 4);
    s.run("PV GET CURRENT CELL", a);
    CHECK_EQ(s.out<std::int32_t>(1), 9);
    s.run("PV ON EVENT", a, 8, "");
    s.run("PV ON EVENT", a, 9, "No");
    s.run("PV SET CELL NUM VALUE", a, 1, 1, 5.0);
    CHECK_EQ(enterText(s.host, s.ptr(), {1, 1}, "7"), Err::cancelled);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 5, 0);
    s.run("PV ON EVENT", a, 9, "");
    CHECK_EQ(enterText(s.host, s.ptr(), {1, 1}, "7"), Err::ok);
    s.run("PV SET CELL NUM VALUE", a, 1, 1, 8.0);
    s.run("PV SET CELL NUM VALUE", a, 1, 2, 8.0);
    s.run("PV EXECUTE COMMAND", a, 1);                                      // both changes of the method
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 7, 0);
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 2), 0);
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 5, 0);
    s.run("PV EXECUTE COMMAND", a, 2);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 7, 0);
    std::vector<std::int32_t> error;
    s.host.methods["Oops"] = [&](const std::vector<Arg>& v) { error.push_back(std::get<std::int32_t>(v[1].v)); s.run("PV GOTO CELL", a, 0, 0); return Value{}; };
    s.run("PV ON ERROR", "Oops");
    s.run("PV GOTO CELL", a, 0, 1);
    CHECK((error == std::vector<std::int32_t>{60}));
    s.run("PV ON ERROR", "");
}
TEST(menu_commands) {
    Session s;
    int a = s.area;
    s.run("PV GET COMMAND STATUS", a, 3);
    CHECK_EQ(s.out<std::int32_t>(2), 1);
    CHECK_EQ(s.out<std::string>(4), std::string("Cut"));
    s.run("PV SET COMMAND STATUS", a, 196, 0);
    s.run("PV EXECUTE COMMAND", a, 196);
    CHECK_EQ(s.number("PV Get cell property", a, 1, 1, 22), 0);
    s.run("PV SET COMMAND STATUS", a, 0, 1);
    s.run("PV EXECUTE COMMAND", a, 196);
    CHECK_EQ(s.number("PV Get cell property", a, 1, 1, 22), 1);
    s.run("PV GET COMMAND STATUS", a, 196);
    CHECK_EQ(s.out<std::int32_t>(3), 1);
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 187), Err::unavailable);         // a dialog offscreen
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 6), Err::invalidCommand);
    s.host.methods["Mine"] = [](const std::vector<Arg>&) { return Value{}; };
    s.run("PV ON COMMAND", a, 197, "Mine");
    userCommand(s.host, s.ptr(), 197, 0);
    CHECK_EQ(s.number("PV Get cell property", a, 1, 1, 23), 0);
    CHECK_EQ(s.host.log.back(), std::string("Mine"));
    s.run("PV EXECUTE COMMAND", a, 197);
    CHECK_EQ(s.number("PV Get cell property", a, 1, 1, 23), 1);
    for (std::int32_t c : allCommands()) if (!isDialogCommand(c)) s.run("PV EXECUTE COMMAND", a, c);      // none may crash
}
TEST(find_and_replace) {
    Session s;
    int a = s.area;
    s.run("PV SET CELL TEXT VALUE", a, 2, 2, "Amount due");
    s.run("PV SET CELL TEXT VALUE", a, 1, 5, "amount");
    s.run("PV SET CELL FORMULA", a, 1, 6, "=B2");
    s.run("PV FIND ONE", a, "AMOUNT", 1, 0, 0, 0);
    CHECK_EQ(s.out<std::int32_t>(4), 2);
    CHECK_EQ(s.out<std::int32_t>(5), 2);
    s.run("PV FIND ONE", a, "amount", 1, 1);
    s.run("PV GET CURRENT CELL", a);
    CHECK_EQ(s.out<std::int32_t>(2), 5);
    s.run("PV FIND ONE", a, "nothing", 1, 0, 1, 1);
    CHECK_EQ(s.out<std::int32_t>(4), 0);
    s.run("PV FIND ONE", a, "am@", 1, 1);
    s.run("PV GET CURRENT CELL", a);
    CHECK_EQ(s.out<std::int32_t>(1), 2);
    CHECK_EQ(s.run("PV REPLACE ALL", a, "amount", "TOTAL", 1, 0), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 2, 2), std::string("TOTAL due"));
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 6), std::string("TOTAL due"));
    s.run("PV REPLACE ONE", a, "B2", "A5", 0, 0);
    CHECK_EQ(s.text("PV Get cell formula", a, 1, 6), std::string("=A5"));
}
static void people(FakeHost& h) {
    const char* names[] = {"Ann", "Bob", "Cid", "Dee", "Eve"};
    const char* city[] = {"Oslo", "Oslo", "Rome", "Rome", "Rome"};
    for (int i = 0; i < 5; ++i) { h.records.push_back({Value::ofText(names[i]), Value::ofText(city[i]), Value::of((i + 1) * 10), Value::ofDate(20000 + i)}); h.selection.push_back(i); }
}
TEST(database) {
    Session s;
    int a = s.area;
    people(s.host);
    CHECK_EQ(s.run("PV REPORT ONE", a, 4, 3, 1, 1, 2, 4, 1, 1, 1, 2, "Total for #"), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 4, 3), std::string("Oslo"));
    CHECK_EQ(s.text("PV Get cell text value", a, 4, 4), std::string());
    CHECK_EQ(s.text("PV Get cell text value", a, 4, 5), std::string("Total for Oslo"));
    CHECK_NEAR(s.real("PV Get cell num value", a, 5, 5), 2, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 5, 9), 3, 0);
    CHECK_EQ(s.run("PV REPORT MANY", a, 1, 20, 1, 1, ints({2}), ints({0, 1}), ints({1, 1}), ints({3, 3}), 0, 0, ""), Err::ok);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 20), 30, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 21), 40, 0);
    CHECK_EQ(s.run("PV FIELD TO CELLS", a, 1, 10, 1, 1, 1, 1, 3), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 10, 5), std::string("50"));
    CHECK_EQ(s.run("PV FIELDS LIST TO CELLS", a, 0, ints({12, 12}), ints({1, 2}), ints({0, 0}), 1, ints({1, 1}), ints({1, 3})), Err::ok);
    CHECK_NEAR(s.real("PV Get cell num value", a, 16, 2), 50, 0);
    CHECK_EQ(s.run("PV SET CELL FIELD", a, 1, 30, 1, 9), Err::field);
    s.host.current = 1;
    CHECK_EQ(s.run("PV SET CELL FIELD", a, 1, 30, 1, 1), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 30), std::string("Bob"));
    CHECK_EQ(enterText(s.host, s.ptr(), {1, 30}, "007"), Err::ok);
    CHECK_EQ(s.host.records[1][0].text(), std::string("007"));
}
TEST(dynamic_columns) {
    Session s;
    int a = s.area;
    ArrayValue n = ints({3, 1, 2}), t = strings({"c", "a", "b"});
    s.host.arrays["aNum"] = n;
    s.host.arrays["aText"] = t;
    s.host.arrays["aLong"] = ints({1, 2, 3, 4});
    CHECK_EQ(s.run("PV ADD DYNAMIC ARRAYS", a, strings({"aNum", "aLong"})), Err::linkedCounts);
    CHECK_EQ(s.run("PV ADD DYNAMIC ARRAYS", a, strings({"nope"})), Err::arrayName);
    CHECK_EQ(s.run("PV ADD DYNAMIC ARRAYS", a, strings({"aNum", "aText"})), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 2, 1), std::string("c"));
    s.run("PV SET CELL FORMULA", a, 4, 1, "=Sum(A1:A3)");
    CHECK_NEAR(s.real("PV Get cell num value", a, 4, 1), 6, 0);
    s.run("PV SET CELL NUM VALUE", a, 1, 1, 30.0);
    CHECK_NEAR(s.host.arrays["aNum"].items[0].number, 30, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 4, 1), 33, 0);
    s.run("PV SET AREA PROPERTY", a, 20, 1);
    CHECK_EQ(s.run("PV SORT COLUMN", a, 1, 2), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 2, 1), std::string("a"));
    CHECK_EQ(s.run("PV INSERT ROWS", a, 1, 1), Err::linkedArea);
    s.host.arrays["aNum"].items.push_back(Value::of(9));
    s.host.arrays["aText"].items.push_back(Value::ofText("z"));
    s.run("PV REDRAW", a);
    CHECK_EQ(s.text("PV Get cell text value", a, 2, 4), std::string("z"));
    CHECK_EQ(s.run("PV CLEAR DYNAMIC COLUMNS", a, 1, 3), Err::noLinkedColumn);
    CHECK_EQ(s.run("PV CLEAR DYNAMIC COLUMNS", a, 1, 1), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 1, 1), std::string("a"));
    people(s.host);
    for (int i = 0; i < 1995; ++i) s.host.selection.push_back(i % 5);
    s.host.log.clear();
    CHECK_EQ(s.run("PV ADD DYNAMIC FIELDS", a, 1, ints({1, 0}), ints({1, 1}), strings({"", "Calc"})), Err::ok);
    CHECK_EQ(s.number("PV Get document property", a, 1), 2000);             // the sheet grew
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 1501), 15010, 0);
    CHECK((s.host.log == std::vector<std::string>{"Calc 1501+100", "read 1501+100"}) || (s.host.log == std::vector<std::string>{"read 1501+100", "Calc 1501+100"}));
    s.host.methods["Any"] = [](const std::vector<Arg>&) { return Value{}; };
}
TEST(controls) {
    Session s;
    int a = s.area;
    s.host.variables["vCheck"] = Value::of(0);
    s.host.variables["aList"] = Value::of(2);
    s.host.arrays["aList"] = strings({"one", "two", "three"});
    std::vector<int> at;
    s.host.methods["Press"] = [&](const std::vector<Arg>& v) { at.push_back(std::get<std::int32_t>(v[1].v)); CHECK(!std::get<Pointer>(v[3].v).variable.empty()); return Value{}; };
    CHECK_EQ(s.run("PV SET CELL CONTROL", a, 2, 2, 3, "vCheck", "Press", "Check me"), Err::ok);
    CHECK_EQ(s.run("PV SET CELL CONTROL", a, 3, 2, 4, "aList", "Press", ""), Err::ok);
    CHECK_EQ(s.text("PV Get cell text value", a, 3, 2), std::string("two"));
    CHECK_EQ(pressControl(s.host, s.ptr(), {2, 2}), Err::ok);
    CHECK_NEAR(s.host.variables["vCheck"].number, 1, 0);
    CHECK_EQ(s.number("PV Get cell boolean value", a, 2, 2), 1);
    pressControl(s.host, s.ptr(), {3, 2}, 3);
    CHECK_EQ(s.text("PV Get cell text value", a, 3, 2), std::string("three"));
    CHECK((at == std::vector<int>{2, 3}));
    s.run("PV GET CELL CONTROL", a, 2, 2);
    CHECK_EQ(s.out<std::string>(6), std::string("Check me"));
}
TEST(trust) {
    Session s;
    int a = s.area;
    s.host.methods["Secret"] = [](const std::vector<Arg>&) { return Value::of(42); };
    s.run("PV SET CELL FORMULA", a, 1, 1, "=Secret");
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 42, 0);
    s.host.variables["vCheck"] = Value::of(0);
    s.run("PV SET CELL CONTROL", a, 2, 2, 3, "vCheck", "Secret", "x");
    s.run("PV ON EVENT", a, 8, "Secret");
    CHECK_EQ(s.run("PV SAVE DOCUMENT", a, "/x.xlsx", 0, 0, 0), Err::ok);
    CHECK(s.host.ok);
    CHECK_EQ(s.run("PV SAVE DOCUMENT", a, "/x.xlsx", 0, 0, 0), Err::exists);
    CHECK(!s.host.ok);
    int b = s.number("PV New offscreen area");
    s.host.externals = 0;
    s.host.log.clear();
    CHECK_EQ(s.run("PV OPEN DOCUMENT", b, "/x.xlsx", 0), Err::ok);
    s.run("PV REDRAW", b);
    s.run("PV GOTO CELL", b, 5, 5);
    CHECK_EQ(s.text("PV Get cell text value", b, 1, 1), std::string("#BLOCKED!"));
    CHECK_EQ(pressControl(s.host, Registry::shared().get(b), {2, 2}), Err::untrusted);
    CHECK_EQ(s.host.externals, 0);
    CHECK(s.host.log.empty());
    CHECK_EQ(s.run("PV SAVE DOCUMENT", a, "/x.xlsx", 0, 1, 0), Err::io);     // open in the other area
    s.run("PV SET DOCUMENT PROPERTY", b, 3, 0);
    CHECK_NEAR(s.real("PV Get cell num value", b, 1, 1), 42, 0);
    CHECK_EQ(pressControl(s.host, Registry::shared().get(b), {2, 2}), Err::ok);
    s.run("PV Area to blob", a);
    Bytes blob = std::get<Bytes>(s.last.result.v);
    CHECK_EQ(s.run("PV BLOB TO AREA", b, blob), Err::ok);                    // the database's own BLOB keeps its trust
    CHECK_NEAR(s.real("PV Get cell num value", b, 1, 1), 42, 0);
    CHECK_EQ(s.text("PV Get on event method", b, 8), std::string("Secret"));
    CHECK_EQ(s.run("PV OPEN DOCUMENT", b, "/missing", 0), Err::notFound);
    CHECK_EQ(s.run("PV OPEN DOCUMENT", b, "", 0), Err::ok);                  // Cancel
    CHECK(!s.host.ok);
    // What a workbook held that the document does not is told to the user who opened it, not to code.
    ZipReader r;
    Bytes whole = s.host.files["/x.xlsx"];
    r.open(whole);
    ZipWriter w;
    for (const auto& n : r.names()) w.add(n, r.text(n));
    w.add("xl/charts/chart1.xml", "<c/>");
    s.host.files["/chart.xlsx"] = w.finish();
    CHECK_EQ(s.run("PV OPEN DOCUMENT", b, "/chart.xlsx", 0), Err::ok);
    CHECK_EQ(s.host.alerted, std::string());
    s.host.chosen = "/chart.xlsx";
    CHECK_EQ(s.run("PV OPEN DOCUMENT", b, "", 0), Err::ok);
    CHECK(s.host.alerted.find("\n- Charts were not read") != std::string::npos);
    s.host.chosen.clear();
    CHECK_EQ(s.run("PV EXPORT", a, "/x.csv", 0, 0), Err::outOfRange);
    CHECK_EQ(s.run("PV EXPORT", a, "/x.csv", 0, 102), Err::ok);
}
TEST(panes_print_and_styles) {
    Session s;
    int a = s.area;
    { auto p = s.ptr(); p->viewWidth = 600; p->viewHeight = 400; }
    CHECK_EQ(s.run("PV ADD VERT SPLITTER", a, 1, 240, 0), Err::ok);          // 40 of them are the row headers
    CHECK_EQ(s.number("PV Get area property", a, 10), 2);
    CHECK_EQ(s.number("PV Get vert pane property", a, 1, 3), 200);
    CHECK_EQ(s.number("PV Get vert pane property", a, 2, 3), 400);
    s.run("PV SET VERT PANE PROPERTY", a, 2, 4, 10);
    CHECK_EQ(s.number("PV Get vert pane property", a, 2, 4), 10);
    CHECK_EQ(s.number("PV Get vert pane property", a, 2, 6), 9 * 108);
    CHECK_EQ(s.run("PV ADD VERT SPLITTER", a, 5, 100, 0), Err::verticalSplitter);
    CHECK_EQ(s.run("PV REMOVE VERT SPLITTER", a, 1), Err::ok);
    CHECK_EQ(s.run("PV REMOVE VERT SPLITTER", a, 1), Err::lastPane);
    s.run("PV SET PRINT PROPERTY", a, 24, 6, "/out.pdf");
    CHECK_EQ(s.number("PV Get print property", a, 24, ""), 6);
    CHECK_EQ(s.out<std::string>(2), std::string("/out.pdf"));
    CHECK_EQ(s.run("PV SET PRINT PROPERTY", a, 15, 1), Err::readOnly);
    s.run("PV SET HEADER", a, 5, "#p / #P");
    s.run("PV Print settings to blob", a);
    Bytes b = std::get<Bytes>(s.last.result.v);
    int c = s.number("PV New offscreen area");
    CHECK_EQ(s.run("PV BLOB TO PRINT SETTINGS", c, b), Err::ok);
    CHECK_EQ(s.text("PV Get header", c, 5), std::string("#p / #P"));
    CHECK_EQ(s.run("PV BLOB TO PRINT SETTINGS", c, Bytes{1}), Err::badFormatOfDocument);
    int st = s.number("PV Add style", a, "Big");
    CHECK_EQ(s.number("PV Add style", a, "big"), st);
    s.run("PV SET STYLE PROPERTY", a, st, 20, 30);
    s.run("PV SET CELL PROPERTY", a, 1, 1, 4, st);
    CHECK_EQ(s.number("PV Get cell property", a, 1, 1, 20), 30);
    CHECK_EQ(s.run("PV SET STYLE PROPERTY", a, st, 4, st), Err::styleSheet);
    CHECK_EQ(s.run("PV REMOVE STYLE", a, -1), Err::styleSheet);
    CHECK_EQ(s.run("PV REMOVE STYLE", a, st), Err::ok);
    CHECK_EQ(s.number("PV Get cell property", a, 1, 1, 20), 12);
    CHECK_EQ(s.number("PV RGB to color", 255, 0, 1), 0xFF0001);
    CHECK_EQ(s.number("PV Index to color", 3), 0xDD0806);
    CHECK_EQ(s.number("PV Color to index", 0xDD0807), 3);
}
TEST(drop) {
    Session s;
    int a = s.area;
    for (int i = 1; i <= 5; ++i) s.run("PV SET CELL NUM VALUE", a, 1, i, double(i));
    s.run("PV SELECT RANGE", a, 1, 1, 1, 2, 0);
    CHECK_EQ(dropCells(s.host, s.ptr(), s.ptr(), {4, {3, 1}}, true), Err::ok);
    CHECK_NEAR(s.real("PV Get cell num value", a, 3, 2), 2, 0);
    s.run("PV SELECT RANGE", a, 1, 1, 1, 1, 0);
    CHECK_EQ(dropCells(s.host, s.ptr(), s.ptr(), {5, {1, 4}}, false), Err::ok);              // row 1 before row 4
    int want[] = {2, 3, 1, 4, 5};
    for (int i = 0; i < 5; ++i) CHECK_NEAR(s.real("PV Get cell num value", a, 1, i + 1), want[i], 0);
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 1, 0);
}
TEST(user_drag_and_resize) {
    Session s;
    s.run("PV SET CELL NUM VALUE", s.area, 1, 1, 7.0);
    auto a = s.ptr();
    CHECK_EQ(int(resizeLines(s.host, a, false, 1, 60)), 0);
    CHECK_EQ(a->document.columnWidth(1), 60);
    s.host.methods["Keep"] = [](const std::vector<Arg>&) { return Value::ofBool(true); };
    s.run("PV ON EVENT", s.area, event::columnResize, "Keep");
    resizeLines(s.host, a, false, 1, 90);
    CHECK_EQ(a->document.columnWidth(1), 60);                 // True takes the size back
    goTo(s.host, a, {1, 1});
    CHECK(mayDrag(*a) && mayDrop(*a, *a));
    CHECK_EQ(int(drop(s.host, a, a, {4, {3, 3}}, false, 0)), 0);
    CHECK_EQ(a->document.value({3, 3}).number, 7.0);
    CHECK(!a->document.contentAt({1, 1}));
    int drops = 0;
    s.host.methods["Drop"] = [&](const std::vector<Arg>& v) { ++drops; CHECK_EQ(std::get<std::int32_t>(v[3].v), 5); return Value{}; };
    s.run("PV ON EVENT", s.area, event::drop, "Drop");
    drop(s.host, a, a, {4, {5, 5}}, false, 0);
    CHECK_EQ(drops, 1);
    CHECK(!a->document.contentAt({5, 5}));                    // the method does the work
    CHECK_EQ(s.number("PV Get drop info", s.area, 14), 4);
    CHECK(a->current == Pos({3, 3}) && a->selection.ranges()[0] == Range({3, 3, 3, 3}));      // the selection goes with the cells
    CHECK_EQ(int(clearCells(s.host, a, partAll)), 0);
    CHECK(!a->document.contentAt({3, 3}));
}
// Undo writes back what a change wrote outside the sheet, and nothing else.
TEST(undo_of_linked_values) {
    Session s;
    int a = s.area;
    auto undo = [&] { return s.run("PV EXECUTE COMMAND", a, 1); };
    auto redo = [&] { return s.run("PV EXECUTE COMMAND", a, 2); };
    s.host.variables["v"] = Value::of(5);
    s.run("PV SET CELL VARIABLE", a, 2, 1, "v");
    CHECK_EQ(enterText(s.host, s.ptr(), {1, 1}, "1"), Err::ok);
    CHECK_EQ(enterText(s.host, s.ptr(), {2, 1}, "99"), Err::ok);
    CHECK_NEAR(s.host.variables["v"].number, 99, 0);
    undo();
    CHECK_NEAR(s.host.variables["v"].number, 5, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 1), 5, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 1, 0);                 // the entry before stays
    redo();
    CHECK_NEAR(s.host.variables["v"].number, 99, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 1), 99, 0);
    s.host.variables["v"] = Value::of(7);                                       // somebody else
    CHECK_EQ(undo(), Err::changedElsewhere);
    CHECK_NEAR(s.host.variables["v"].number, 7, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 1), 1, 0);
    s.host.variables["v"] = Value::of(99);
    CHECK_EQ(undo(), Err::ok);                                                  // the step was kept
    CHECK_NEAR(s.host.variables["v"].number, 5, 0);
    undo();
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 1), 0);

    s.host.methods["No"] = [&](const std::vector<Arg>&) { return Value::ofBool(true); };
    s.run("PV ON EVENT", a, 9, "No");
    CHECK_EQ(enterText(s.host, s.ptr(), {2, 1}, "42"), Err::cancelled);
    CHECK_NEAR(s.host.variables["v"].number, 5, 0);
    s.host.methods["No"] = [&](const std::vector<Arg>&) { s.run("PV SET CELL NUM VALUE", a, 3, 3, 1.0); return Value::ofBool(true); };
    CHECK_EQ(enterText(s.host, s.ptr(), {2, 1}, "42"), Err::cancelled);
    CHECK_NEAR(s.host.variables["v"].number, 5, 0);
    s.run("PV ON EVENT", a, 9, "");
}
TEST(undo_of_controls) {
    Session s;
    int a = s.area;
    s.host.variables["check"] = Value::of(0);
    s.host.variables["button"] = Value::of(0);
    s.run("PV SET CELL CONTROL", a, 1, 1, 3, "check", "", "Paid");
    s.run("PV SET CELL CONTROL", a, 1, 2, 1, "button", "", "Go");
    enterText(s.host, s.ptr(), {3, 1}, "1");
    pressControl(s.host, s.ptr(), {1, 1});
    CHECK_NEAR(s.host.variables["check"].number, 1, 0);
    pressControl(s.host, s.ptr(), {1, 2});                                      // a button makes no step
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK_NEAR(s.host.variables["check"].number, 0, 0);
    CHECK_NEAR(s.real("PV Get cell num value", a, 3, 1), 1, 0);
    CHECK_EQ(s.number("PV Get cell boolean value", a, 1, 1), 0);
}
TEST(undo_of_records_and_arrays) {
    Session s;
    int a = s.area;
    auto T = [](const char* t) { return Value::ofText(t); };
    s.host.records = {{T("Ann"), T("Paris"), Value::of(1), {}}, {T("Bob"), T("Rome"), Value::of(1), {}}, {T("Eve"), T("Oslo"), Value::of(3), {}}};
    s.host.selection = {0, 1, 2};
    CHECK_EQ(s.run("PV ADD DYNAMIC FIELDS", a, 1, ints({1, 1}), ints({1, 3}), strings({"", ""})), Err::ok);
    CHECK_EQ(enterText(s.host, s.ptr(), {2, 1}, "10"), Err::ok);
    CHECK_NEAR(s.host.records[0][2].number, 10, 0);
    s.host.selection = {2, 1, 0};                                               // the same record in another row
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 1), Err::ok);
    CHECK_NEAR(s.host.records[0][2].number, 1, 0);
    CHECK_NEAR(s.host.records[2][2].number, 3, 0);
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 2), Err::ok);
    CHECK_NEAR(s.host.records[0][2].number, 10, 0);
    s.host.selection = {2, 1};                                                  // not in the selection any more
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 1), Err::changedElsewhere);
    CHECK_NEAR(s.host.records[0][2].number, 10, 0);
    s.host.selection = {0, 1, 2};
    s.host.failWrites = 0;
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 1), Err::locked);
    s.host.failWrites = -1;
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 1), Err::ok);
    s.host.keyField = 0;                                                        // no primary key: the record is not found again
    CHECK_EQ(enterText(s.host, s.ptr(), {2, 1}, "20"), Err::ok);
    CHECK_EQ(s.run("PV EXECUTE COMMAND", a, 1), Err::changedElsewhere);
    CHECK_NEAR(s.host.records[0][2].number, 20, 0);
    s.host.keyField = 1;

    // Two records in one step: both or none.
    Session r;
    a = r.area;
    r.host.records = {{T("Ann"), T("Paris"), Value::of(1), {}}, {T("Bob"), T("Rome"), Value::of(1), {}}};
    r.host.selection = {0, 1};
    r.run("PV ADD DYNAMIC FIELDS", a, 1, ints({1, 1}), ints({1, 3}), strings({"", ""}));
    enterText(r.host, r.ptr(), {5, 5}, "x");
    r.run("PV SET CELL NUM VALUE", a, 2, 1, 8.0);
    r.run("PV SET CELL NUM VALUE", a, 2, 2, 8.0);
    r.run("PV SET CELL NUM VALUE", a, 2, 2, 9.0);
    r.host.records[1][2] = Value::of(0);
    CHECK_EQ(r.run("PV EXECUTE COMMAND", a, 1), Err::changedElsewhere);
    CHECK_NEAR(r.host.records[0][2].number, 8, 0);
    r.host.records[1][2] = Value::of(9);
    CHECK_EQ(r.run("PV EXECUTE COMMAND", a, 1), Err::ok);
    CHECK(r.host.records[0][2].number == 1 && r.host.records[1][2].number == 1);
    r.run("PV EXECUTE COMMAND", a, 2);
    r.host.failWrites = 1;                                                      // the second write fails: the first is put back
    CHECK_EQ(r.run("PV EXECUTE COMMAND", a, 1), Err::locked);
    r.host.failWrites = -1;

    Session q;
    a = q.area;
    q.host.arrays["n"] = {ArrayValue::Type::real, {Value::of(5), Value::of(5), Value::of(1)}};
    q.run("PV ADD DYNAMIC ARRAYS", a, strings({"n"}));
    CHECK_EQ(enterText(q.host, q.ptr(), {1, 1}, "6"), Err::ok);
    q.run("PV EXECUTE COMMAND", a, 1);
    CHECK_NEAR(q.host.arrays["n"].items[0].number, 5, 0);
    q.run("PV EXECUTE COMMAND", a, 2);
    CHECK_NEAR(q.host.arrays["n"].items[0].number, 6, 0);
    sortColumn(q.host, q.ptr(), 1, 2);
    CHECK_EQ(q.run("PV EXECUTE COMMAND", a, 1), Err::changedElsewhere);
}
TEST(undo_of_new_and_open) {
    Session s;
    int a = s.area;
    auto cell = [&] { return s.real("PV Get cell num value", a, 1, 1); };
    auto modified = [&] { return s.number("PV Get document property", a, 4); };
    enterText(s.host, s.ptr(), {1, 1}, "1");
    s.run("PV SAVE DOCUMENT", a, "one.xlsx", 0, 1, 0);
    enterText(s.host, s.ptr(), {1, 1}, "2");
    s.run("PV EXECUTE COMMAND", a, 100);
    CHECK(cell() == 0 && modified() == 0 && s.ptr()->path.empty());
    enterText(s.host, s.ptr(), {1, 1}, "3");
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK_EQ(cell(), 0.0);
    s.run("PV EXECUTE COMMAND", a, 1);                                          // New itself
    CHECK(cell() == 2 && modified() == 1 && s.ptr()->path == "one.xlsx");
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK(cell() == 1 && modified() == 0);
    for (int i = 0; i < 3; ++i) s.run("PV EXECUTE COMMAND", a, 2);
    CHECK(cell() == 3 && modified() == 1 && s.ptr()->path.empty());
    s.run("PV SAVE DOCUMENT", a, "two.xlsx", 0, 1, 0);                          // says nothing about the document before it
    for (int i = 0; i < 3; ++i) s.run("PV EXECUTE COMMAND", a, 1);
    CHECK(cell() == 1 && modified() == 0);

    s.host.chosen = "two.xlsx";
    enterText(s.host, s.ptr(), {1, 1}, "4");
    s.run("PV EXECUTE COMMAND", a, 101);
    CHECK(cell() == 3 && s.ptr()->path == "two.xlsx");
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK(cell() == 4 && s.ptr()->path == "one.xlsx");
    s.run("PV EXECUTE COMMAND", a, 2);
    CHECK_EQ(cell(), 3.0);
    s.run("PV OPEN DOCUMENT", a, "one.xlsx", 0);                                // by code: nothing to undo
    CHECK(!s.ptr()->document.canUndo() && cell() == 1);

    s.run("PV SET AREA PROPERTY", a, area::allowUndo, 0);                       // without undo it asks
    s.host.dialogs = true;
    enterText(s.host, s.ptr(), {1, 1}, "5");
    s.host.answer = true;
    s.host.asked = 0;
    s.run("PV EXECUTE COMMAND", a, 100);
    CHECK(s.host.asked == 1 && cell() == 0);
    s.run("PV OPEN DOCUMENT", a, "one.xlsx", 0);
    CHECK_EQ(cell(), 5.0);
}
TEST(modified_means_differs_from_the_file) {
    Session s;
    int a = s.area;
    auto modified = [&] { return s.number("PV Get document property", a, 4); };
    enterText(s.host, s.ptr(), {1, 1}, "1");
    enterText(s.host, s.ptr(), {1, 1}, "2");
    s.run("PV SAVE DOCUMENT", a, "m.xlsx", 0, 1, 0);
    CHECK_EQ(modified(), 0);
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK_EQ(modified(), 1);
    s.run("PV EXECUTE COMMAND", a, 1);
    CHECK_EQ(modified(), 1);
    s.run("PV EXECUTE COMMAND", a, 2);
    s.run("PV EXECUTE COMMAND", a, 2);
    CHECK_EQ(modified(), 0);
}
TEST(fill_tells_the_event_method) {
    Session s;
    int a = s.area, calls = 0;
    bool cancel = false;
    std::vector<std::int32_t> seen;
    s.host.methods["Event"] = [&](const std::vector<Arg>& v) { ++calls; seen.clear(); for (const Arg& x : v) seen.push_back(std::get<std::int32_t>(x.v)); return Value::ofBool(cancel); };
    s.run("PV SET CELL NUM VALUE", a, 1, 1, 5.0);
    s.run("PV ON EVENT", a, 9, "Event");
    { Selection x; x.set({1, 1, 1, 3}); std::lock_guard g(s.ptr()->mutex); s.ptr()->selection = x; }
    s.run("PV EXECUTE COMMAND", a, 134);
    CHECK_EQ(calls, 1);
    CHECK((seen == std::vector<std::int32_t>{a, 9, 0, 0, 0, 0}));
    CHECK_NEAR(s.real("PV Get cell num value", a, 1, 3), 5, 0);
    s.run("PV EXECUTE COMMAND", a, 1);
    cancel = true;
    s.run("PV EXECUTE COMMAND", a, 134);
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 3), 0);
    s.run("PV SET AREA PROPERTY", a, area::allowUndo, 0);                       // also without undo
    s.run("PV EXECUTE COMMAND", a, 134);
    CHECK_EQ(s.number("PV Get cell value type", a, 1, 3), 0);
    cancel = false;
    s.run("PV EXECUTE COMMAND", a, 134);
    CHECK(s.number("PV Get cell value type", a, 1, 3) == 1 && !s.ptr()->document.canUndo());
}
// A workbook of another application: what cannot be kept is told, and a formula never becomes an error.
TEST(workbook_from_elsewhere) {
    Session s;
    int a = s.area;
    std::ifstream in(VIEW_TEST_DATA "/other-application.xlsx", std::ios::binary);
    s.host.files["in.xlsx"] = Bytes(std::istreambuf_iterator<char>(in), {});
    CHECK_EQ(s.run("PV OPEN DOCUMENT", a, "in.xlsx", 0), Err::ok);
    CHECK_EQ(s.text("PV Get cell formula", a, 2, 4), std::string("=SUM(B2:B3)*Rate"));
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 4), 24, 0);
    json::Value r;
    CHECK(json::parse(s.text("PV Get document report", a), r));
    CHECK(r["sheets"].size() == 2 && r["sheets"].items()[0]["name"].string() == "Sales" && r["sheets"].items()[0]["edited"].boolean() && !r["sheets"].items()[1]["edited"].boolean());
    std::set<std::string> lost;
    for (const auto& l : r["lost"].items()) { CHECK(!l["text"].string().empty()); CHECK(lost.insert(l["kind"].string()).second); }
    CHECK((lost == std::set<std::string>{"charts", "comments", "conditional", "filter", "formulas", "frozen", "links", "outline", "protection", "rich", "sheets", "tab", "tables", "validation"}));
    CHECK_EQ(r["warnings"].size(), std::size_t(0));

    s.run("PV SAVE DOCUMENT", a, "out.xlsx", 0, 1, 0);
    json::parse(s.text("PV Get document report", a), r);
    CHECK(r["lost"].size() == 0 && r["sheets"].size() == 1);
    ZipReader z;
    z.open(s.host.files["out.xlsx"]);
    std::string sheet = z.text("xl/worksheets/sheet1.xml"), book = z.text("xl/workbook.xml");
    CHECK(sheet.find("<f>") == std::string::npos);                              // Rates and Rate are not in this file
    CHECK(sheet.find("<v>24</v>") != std::string::npos);
    CHECK(book.find("name=\"Sales\"") != std::string::npos);
    s.run("PV OPEN DOCUMENT", a, "out.xlsx", 0);
    CHECK_EQ(s.text("PV Get cell formula", a, 2, 4), std::string("=SUM(B2:B3)*Rate"));
    CHECK_EQ(s.text("PV Get cell formula", a, 3, 4), std::string("=Rates!A1"));
    CHECK_NEAR(s.real("PV Get cell num value", a, 2, 4), 24, 0);
    json::parse(s.text("PV Get document report", a), r);
    CHECK_EQ(r["lost"].size(), std::size_t(0));

    s.host.files["in.xlsm"] = s.host.files["in.xlsx"];
    s.run("PV OPEN DOCUMENT", a, "in.xlsm", 0);
    CHECK(s.ptr()->path.empty());                                               // Save asks for a name: an .xlsx called .xlsm does not open in Excel
    CHECK_EQ(s.run("PV Get document report", 999), Err::viewArea);
}
// Formulas that this version does not calculate are written when Excel finds all they need in the file.
TEST(kept_formulas) {
    auto written = [](const char* f) {
        Document d;
        d.edit().names.push_back({"Total", {1, 1, 1, 1}});
        auto g = parseFormula(f, Dialect::excel, 100, 100);
        g->supported = false;
        d.setFormula({2, 2}, std::make_shared<const Formula>(std::move(*g)));
        ZipReader z;
        Bytes b = writeXlsx(d);
        z.open(b);
        return z.text("xl/worksheets/sheet1.xml").find("<f>") != std::string::npos;
    };
    for (const char* f : {"XLOOKUP(A1,B:B,$C$1:$C$9)", "_xlfn.LET(_xlpm.x,1E3,_xlpm.x+1)", "FOO(\"Rates!A1\",TRUE)&\"[x]\"", "BAR(Total)", "FOO(#REF!)", "FOO(1:1)"}) CHECK(written(f));
    for (const char* f : {"Rates!A1", "'My sheet'!A1", "SUM(Sales[Qty])", "[1]Book!A1", "FOO(Rate)", "FOO(\xE7\xA8\x8E\xE7\x8E\x87)", "Tax*2"}) CHECK(!written(f));
}
