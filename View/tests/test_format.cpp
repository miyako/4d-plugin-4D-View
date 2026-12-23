#include "core/Document.h"
#include "core/Format.h"
#include "test.h"
#include <fstream>

using namespace pv;

TEST(number_formats_as_4d) {                      // recorded from 4D 21.3
    std::ifstream in(VIEW_TEST_DATA "/number-formats-4d21.txt");
    const double v[] = {0, 1, -1, 0.5, 1234.567, -1234.567, 21245, 12345678};
    int lines = 0;
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> p{""};
        for (char c : line) if (c == '|') p.emplace_back(); else p.back() += c;
        if (p.size() != 9) continue;
        ++lines;
        for (std::size_t i = 0; i < 8; ++i) CHECK_EQ(formatNumber(v[i], p[0]), p[i + 1]);
    }
    CHECK_EQ(lines, 24);
}
TEST(small_and_negative_numbers_as_4d) {          // recorded too; without eight lines where 4D loses the minus sign or the number
    std::ifstream in(VIEW_TEST_DATA "/number-formats-4d21-small.tsv");
    int lines = 0;
    for (std::string line; std::getline(in, line); ++lines) {
        std::size_t a = line.find('\t'), b = line.find('\t', a + 1);
        CHECK_EQ(formatNumber(std::stod(line.substr(a + 1)), line.substr(0, a)), line.substr(b + 1));
    }
    CHECK_EQ(lines, 454);
    CHECK_EQ(formatNumber(-0.25, "###,###.##"), "-.25");
}
TEST(excel_formats) {
    CHECK_EQ(formatNumber(0.256, "[x]0.0%"), "25.6%");
    CHECK_EQ(formatNumber(-1234.5, "[x]#,##0.00;[Red](#,##0.00)"), "(1,234.50)");
    CHECK_EQ(formatNumber(1234.5, "[x]\"EUR \"#,##0.00"), "EUR 1,234.50");
    CHECK_EQ(formatNumber(12345.678, "[x]0.00E+00"), "1.23E+04");
    CHECK_EQ(formatNumber(1.005, "[x]0.00"), "1.01");
    CHECK_EQ(formatNumber(5, "[x]General"), "5");
    CHECK_EQ(excelFormat("###,##0.00"), "###,##0.00");
}
TEST(typed_text) {
    CHECK(recognise("12.5").kind == Typed::number);
    CHECK(recognise("1,234").value == 1234);
    CHECK(recognise("1,23").kind == Typed::none);
    CHECK(recognise("15%").value == 0.15);
    CHECK_EQ(recognise("02/21/2002").value, double(daysFrom(2002, 2, 21)));
    CHECK_EQ(recognise("2002-02-21").value, double(daysFrom(2002, 2, 21)));
    CHECK(recognise("02/30/2002").kind == Typed::none);
    CHECK_EQ(recognise("12:30").value, 45000.0);
    CHECK_EQ(recognise("1:05 pm").value, 47100.0);
    CHECK(recognise("true").kind == Typed::boolean);
    CHECK(recognise("inf").kind == Typed::none);
    CHECK(recognise("Total").kind == Typed::none);
}
TEST(dates) {
    CHECK_EQ(formatDateTime(double(daysFrom(2002, 2, 21)), 45000, true, true, 12), "Thursday 21 February 2002 at 12:30 PM");
    CHECK_EQ(formatDateTime(kNullDate, 0, true, false, 0), "00/00/00");
    for (int d : {-800000, -1, 0, 1, 59, 60, 11000, 20000}) { Civil c = civilFrom(d); CHECK_EQ(daysFrom(c.year, c.month, c.day), std::int64_t(d)); }
    CHECK_EQ(columnName(703), "AAA");
    CHECK_EQ(columnNumber("XFD"), 16384);
}
