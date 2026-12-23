#include "core/Document.h"
#include "core/Format.h"
#include "test.h"

using namespace pv;

static Value run(Document& d, const std::string& f, Dialect dialect = Dialect::view) {
    ParseError e;
    auto p = parseFormula(f, dialect, 2048, 65535, &e);
    if (!p) { std::printf("  %s: %s at %zu\n", f.c_str(), e.message.c_str(), e.at); return Value::ofError(FormulaError::unsupported); }
    d.setFormula({100, 100}, std::make_shared<const Formula>(*p));
    return d.value({100, 100});
}
static double num(const std::string& f, Dialect dialect = Dialect::view) { Document d; Value v = run(d, f, dialect); if (v.isError()) std::printf("  %s = %s\n", f.c_str(), errorText(v.error)); return v.number; }
static std::string text(const std::string& f, Dialect dialect = Dialect::view) { Document d; Value v = run(d, f, dialect); return v.isError() ? errorText(v.error) : v.text(); }

TEST(manual_examples) {
    CHECK_NEAR(num("CVCompound(1%;5;1000)"), 4853.4312393251, 1e-8);
    CHECK_NEAR(num("CVSimple(1%;5;5000)"), 4757.328438033744, 1e-8);
    CHECK_NEAR(num("FVCompound(1%;35;1000)"), 41660.275603126, 1e-7);
    CHECK_NEAR(num("FVSimple(12%;35;35000)"), 1847986.69, 0.01);
    CHECK_NEAR(num("PeriodNumber1(10.5%/12;166.42;6500)"), 48, 0.01);
    CHECK_NEAR(num("PeriodNumber2(10.5%/12;5000;3000)"), 58.6, 0.1);
    CHECK_NEAR(num("Rate1(5;1000;3000)"), 0.1986, 0.001);
    CHECK_NEAR(num("Rate2(5;6000;2800)"), 0.1647, 0.001);
    CHECK_NEAR(num("MonthlyValue(10.5%/12;48;6500)"), 166.42, 0.01);
}
TEST(precedence) {
    CHECK_EQ(num("2*3^2"), 36.0);                 // 4D View: one level for * and ^
    CHECK_EQ(num("2*3^2", Dialect::excel), 18.0);
    CHECK_EQ(num("2+3*4"), 14.0);
    CHECK_EQ(num("10-3-2"), 5.0);
    CHECK_EQ(num("-2^2"), 4.0);
    CHECK_EQ(num("7\\4"), 3.0);
    CHECK_EQ(num("7÷2"), 3.0);
    CHECK_EQ(num("50%*200"), 100.0);
    CHECK_EQ(num("(1=1)&(2>1)"), 1.0);
    CHECK_EQ(num("¬(1=2)"), 1.0);
    CHECK_EQ(num("1#2"), 1.0);
    CHECK_EQ(num("If(1≤2;10;20)"), 10.0);
    CHECK_EQ(num("2^3^2", Dialect::excel), 64.0);
}
TEST(texts_and_dates) {
    CHECK_EQ(text("\"a\"+'b'"), "ab");
    CHECK_EQ(text("\"abcabc\"-\"b\""), "acabc");
    CHECK_EQ(num("\"abc\"\\\"c\""), 3.0);
    CHECK_EQ(text("\"n \"&5", Dialect::excel), "n 5");
    CHECK_EQ(text("SubString(\"Température\";5;3)"), "éra");
    CHECK_EQ(num("Length(\"Température\")"), 11.0);
    CHECK_EQ(text("String(1234.5;\"###,##0.00\")"), "1,234.50");
    CHECK_EQ(num("!02/21/2002!-!02/01/2002!"), 20.0);
    Document d;
    Value v = run(d, "!02/21/2002!+?12:30:00?");
    CHECK(v.kind == Value::Kind::dateTime);
    v = run(d, "AddToDate(!01/31/2002!;0;1;0)");
    CHECK_EQ(v.number, double(daysFrom(2002, 2, 28)));
    v = run(d, "?12:30:00?+?00:45:00?");
    CHECK(v.kind == Value::Kind::time && v.number == 47700);
    CHECK_EQ(text("Type(!02/21/2002!)"), "D");
    CHECK_EQ(text("1/0"), "#DIV/0!");
    CHECK_EQ(text("SquareRoot(-1)"), "#NUM!");
    CHECK_EQ(num("Rounding(1.005;2)"), 1.01);
    CHECK_EQ(num("Rounding(-2.5;0)"), -3.0);
}
TEST(cells_and_ranges) {
    Document d;
    for (int i = 1; i <= 5; ++i) { d.setValue({1, i}, Value::of(i)); d.setValue({2, i}, Value::ofText("n" + std::to_string(i))); d.setValue({3, i}, Value::of(i * 10)); }
    CHECK_EQ(run(d, "Sum(A1:A5)").number, 15.0);
    CHECK_EQ(run(d, "Sum(A1:A5;C1;2)").number, 27.0);
    CHECK_EQ(run(d, "Average(A1:B5)").number, 3.0);
    CHECK_EQ(run(d, "Count(A1:C6)").number, 15.0);
    CHECK_NEAR(run(d, "StdDeviation(A1:A5)").number, 1.5811388, 1e-6);
    CHECK_EQ(run(d, "Find(3.5;A1:A5;C1:C5)").number, 40.0);
    CHECK_EQ(run(d, "FindCell(\"n4\";A1:C5)").text(), "B4");
    CHECK_EQ(run(d, "Cell(\"A\"+String(3))").number, 3.0);
    CHECK_EQ(run(d, "Sum(Range(\"A1\";\"A\"+String(2)))").number, 3.0);
    CHECK_EQ(run(d, "VLOOKUP(4,A1:C5,3,FALSE)", Dialect::excel).number, 40.0);
    CHECK_EQ(run(d, "SUMIF(A1:A5,\">2\",C1:C5)", Dialect::excel).number, 120.0);
    CHECK_EQ(run(d, "SUMPRODUCT(A1:A5,C1:C5)", Dialect::excel).number, 550.0);
    d.setName({3, 1}, "Base", true);
    CHECK_EQ(run(d, "Base*2").number, 20.0);
    CHECK(d.setName({3, 2}, "A12", true) == Err::cellName);
    CHECK(d.setName({3, 2}, "Base", true) == Err::nameUsed);
}
TEST(translation) {
    auto to = [](const std::string& f) { auto p = parseFormula(f, Dialect::view, 2048, 65535); return p ? printFormula(*p, Dialect::excel) : "?"; };
    CHECK_EQ(to("Sum(A1:B$5)/2"), "SUM(A1:B$5)/2");
    CHECK_EQ(to("2*3^2"), "(2*3)^2");
    CHECK_EQ(to("CVCompound(1%;5;1000)"), "PV(1%,5,-1000)");
    CHECK_EQ(to("Rate1(A1;B1;C1)"), "RATE(A1,-B1,C1)");
    CHECK_EQ(to("Find(A1;B1:B5;C1:C5)"), "_xlfn.XLOOKUP(A1,B1:B5,C1:C5,,1)");
    CHECK_EQ(to("7\\4"), "MOD(7,4)");
    auto back = parseFormula("2*3^2&\"x\"", Dialect::excel, 2048, 65535);
    CHECK_EQ(printFormula(*back, Dialect::view), "2*(3^2)+\"x\"");
    // The Excel text gives the same result as the original.
    for (const char* f : {"CVCompound(1%;5;1000)", "CVSimple(1%;5;5000)", "FVCompound(1%;35;1000)", "FVSimple(12%;35;35000)", "MonthlyValue(10.5%/12;48;6500)", "PeriodNumber1(10.5%/12;166.42;6500)", "PeriodNumber2(10.5%/12;5000;3000)", "Rate1(5;1000;3000)", "Rate2(5;6000;2800)", "10-3-2", "10-(3-2)", "2*3^2", "-2^2", "7÷2"})
        CHECK_NEAR(num(f), num(to(f), Dialect::excel), 1e-6 * std::fabs(num(f)));
    auto unknown = parseFormula("LAMBDA(x,x+1)(2)", Dialect::excel, 2048, 65535);
    CHECK(unknown && !unknown->supported && printFormula(*unknown, Dialect::excel) == "LAMBDA(x,x+1)(2)");
}
TEST(malformed_formulas) {
    for (const char* f : {"", "1+", "(1", "Sum(", "Sum()", "\"abc", "!99/99/99!", "1 2", "A1:", ";", ")", "1..2", "[Table", "If(1)", "$", "?99?"}) { bool bad = !parseFormula(f, Dialect::view, 2048, 65535); if (!bad) std::printf("  accepted: %s\n", f); CHECK(bad); }
    CHECK(!parseFormula(std::string(5000, '('), Dialect::view, 2048, 65535));
    CHECK(!parseFormula(std::string(5000, '-') + "1", Dialect::view, 2048, 65535));
}
