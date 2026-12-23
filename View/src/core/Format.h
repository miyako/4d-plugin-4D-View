// Locale, civil dates and the display formats of 4D.
#pragma once
#include "Types.h"
#include <cstdint>
#include <string>
#include <vector>

namespace pv {

struct Locale {
    char decimal = '.';
    std::string thousands = ",", currency = "$";
    std::string shortDate = "MM/dd/yy", order = "mdy", dateSeparator = "/";
    std::vector<std::string> months, days;                       // full names; days start on Sunday
    std::string am = "AM", pm = "PM";
    std::string language = "en";
};
const Locale& locale();
void setLocale(Locale);                                          // empty names are filled in from the language

struct Civil { int year = 0, month = 0, day = 0; };
std::int64_t daysFrom(int year, int month, int day);             // days since 1970-01-01
std::int64_t wholeDays(double days);              // any number, also one that is no date
Civil civilFrom(std::int64_t days);
bool validDate(int year, int month, int day);
inline constexpr double kNullDate = -1e9;                        // 4D's !00-00-00!

// 4D number formats, checked against 4D 21. "[x]" in front selects the rules of Excel.
std::string formatNumber(double, const std::string& format);     // "" is the general format
std::string generalNumber(double);                               // locale's decimal separator, up to 13 digits after it
// Codes 1 to 21 of the theme PV Style format date time. A date alone or a time alone ignores the other part.
std::string formatDateTime(double days, double seconds, bool hasDate, bool hasTime, int code);

struct Typed { enum Kind { none, number, date, time, dateTime, boolean } kind = none; double value = 0; bool percent = false; };
Typed recognise(const std::string& text);                        // what a user typed; none: it is text
bool parseLocalNumber(const std::string&, double&);              // accepts the locale's separators
std::string excelFormat(const std::string& format);              // a 4D number format in Excel's notation
const std::vector<std::string>& defaultNumberFormats();          // identifiers start at 1

}  // namespace pv
