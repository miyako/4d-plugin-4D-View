#include "Formula.h"
#include "core/Text.h"
#include <map>

namespace pv {

// The first part is 4D View's list, in the order of the insertion menu. The second part is there for workbooks:
// a 4D View formula can use those too, in capitals.
const std::vector<Function>& functions() {
    static const std::vector<Function> list{
        {"Eval4D", nullptr, 1, 1, "database", "command"},
        {"Abs", "ABS", 1, 1, "math", "number"},
        {"Average", "AVERAGE", 1, -1, "math", "range"},
        {"Count", "COUNTA", 1, -1, "math", "range"},
        {"Exp", "EXP", 1, 1, "math", "number"},
        {"Log", "LN", 1, 1, "math", "number"},
        {"Max", "MAX", 1, -1, "math", "range"},
        {"Min", "MIN", 1, -1, "math", "range"},
        {"Random", "RAND", 0, 0, "math", ""},
        {"Rounding", "ROUND", 2, 2, "math", "number;decimals"},
        {"SquareRoot", "SQRT", 1, 1, "math", "number"},
        {"StdDeviation", "STDEV", 1, -1, "math", "range"},
        {"Sum", "SUM", 1, -1, "math", "range"},
        {"Variance", "VAR", 1, -1, "math", "range"},
        {"Find", nullptr, 3, 3, "strings", "value;search range;result range"},
        {"Length", "LEN", 1, 1, "strings", "text"},
        {"String", "TEXT", 1, 2, "strings", "value;format"},
        {"SubString", "MID", 2, 3, "strings", "text;start;length"},
        {"And", "AND", 1, -1, "logical", "condition;condition"},
        {"Empty", "ISBLANK", 1, 1, "logical", "cell"},
        {"False", "FALSE", 0, 0, "logical", ""},
        {"If", "IF", 2, 3, "logical", "condition;value if true;value if false"},
        {"Not", "NOT", 1, 1, "logical", "condition"},
        {"Or", "OR", 1, -1, "logical", "condition;condition"},
        {"True", "TRUE", 0, 0, "logical", ""},
        {"Type", nullptr, 1, 1, "logical", "value"},
        {"AddToDate", nullptr, 4, 4, "date", "date;days;months;years"},
        {"CurrentDate", "TODAY", 0, 0, "date", ""},
        {"CurrentTime", nullptr, 0, 0, "date", ""},
        {"ArcCos", "ACOS", 1, 1, "trigonometry", "number"},
        {"ArcSin", "ASIN", 1, 1, "trigonometry", "number"},
        {"ArcTan", "ATAN", 1, 1, "trigonometry", "number"},
        {"Cos", "COS", 1, 1, "trigonometry", "angle"},
        {"Pi", "PI", 0, 0, "trigonometry", ""},
        {"Sin", "SIN", 1, 1, "trigonometry", "angle"},
        {"Tan", "TAN", 1, 1, "trigonometry", "angle"},
        {"CVCompound", nullptr, 3, 3, "financial", "rate;periods;payment"},
        {"CVSimple", nullptr, 3, 3, "financial", "rate;periods;future value"},
        {"FVCompound", nullptr, 3, 3, "financial", "rate;periods;payment"},
        {"FVSimple", nullptr, 3, 3, "financial", "rate;periods;present value"},
        {"MonthlyValue", nullptr, 3, 3, "financial", "rate;periods;present value"},
        {"PeriodNumber1", nullptr, 3, 3, "financial", "rate;payment;present value"},
        {"PeriodNumber2", nullptr, 3, 3, "financial", "rate;future value;present value"},
        {"Rate1", nullptr, 3, 3, "financial", "periods;payment;present value"},
        {"Rate2", nullptr, 3, 3, "financial", "periods;future value;present value"},
        {"Area", nullptr, 0, 0, "cells", ""},
        {"Cell", "INDIRECT", 1, 1, "cells", "cell name"},
        {"Column", "COLUMN", 0, 1, "cells", "cell"},
        {"FindCell", nullptr, 2, 2, "cells", "value;range"},
        {"Range", nullptr, 2, 2, "cells", "first cell;last cell"},
        {"Row", "ROW", 0, 1, "cells", "cell"},
        // Only in workbooks.
        {nullptr, "AVERAGEIF", 2, 3, "", ""}, {nullptr, "ATAN2", 2, 2, "", ""}, {nullptr, "CEILING", 1, 2, "", ""}, {nullptr, "CHOOSE", 2, -1, "", ""},
        {nullptr, "CONCATENATE", 1, -1, "", ""}, {nullptr, "CONCAT", 1, -1, "", ""}, {nullptr, "COUNT", 1, -1, "", ""}, {nullptr, "COUNTBLANK", 1, 1, "", ""},
        {nullptr, "COUNTIF", 2, 2, "", ""}, {nullptr, "DATE", 3, 3, "", ""}, {nullptr, "DAY", 1, 1, "", ""}, {nullptr, "DEGREES", 1, 1, "", ""},
        {nullptr, "EDATE", 2, 2, "", ""}, {nullptr, "EOMONTH", 2, 2, "", ""}, {nullptr, "EXACT", 2, 2, "", ""}, {nullptr, "FIND", 2, 3, "", ""},
        {nullptr, "FLOOR", 1, 2, "", ""}, {nullptr, "FV", 3, 5, "", ""}, {nullptr, "HLOOKUP", 3, 4, "", ""}, {nullptr, "HOUR", 1, 1, "", ""},
        {nullptr, "IFERROR", 2, 2, "", ""}, {nullptr, "INDEX", 2, 3, "", ""}, {nullptr, "INT", 1, 1, "", ""}, {nullptr, "ISERROR", 1, 1, "", ""},
        {nullptr, "ISNUMBER", 1, 1, "", ""}, {nullptr, "ISTEXT", 1, 1, "", ""}, {nullptr, "LARGE", 2, 2, "", ""}, {nullptr, "LEFT", 1, 2, "", ""},
        {nullptr, "LOG", 1, 2, "", ""}, {nullptr, "LOG10", 1, 1, "", ""}, {nullptr, "LOWER", 1, 1, "", ""}, {nullptr, "MATCH", 2, 3, "", ""},
        {nullptr, "MEDIAN", 1, -1, "", ""}, {nullptr, "MINUTE", 1, 1, "", ""}, {nullptr, "MOD", 2, 2, "", ""}, {nullptr, "MONTH", 1, 1, "", ""},
        {nullptr, "NOW", 0, 0, "", ""}, {nullptr, "NPER", 3, 5, "", ""}, {nullptr, "PMT", 3, 5, "", ""}, {nullptr, "POWER", 2, 2, "", ""},
        {nullptr, "PRODUCT", 1, -1, "", ""}, {nullptr, "PV", 3, 5, "", ""}, {nullptr, "QUOTIENT", 2, 2, "", ""}, {nullptr, "RADIANS", 1, 1, "", ""},
        {nullptr, "RATE", 3, 6, "", ""}, {nullptr, "REPT", 2, 2, "", ""}, {nullptr, "RIGHT", 1, 2, "", ""}, {nullptr, "ROUNDDOWN", 2, 2, "", ""},
        {nullptr, "ROUNDUP", 2, 2, "", ""}, {nullptr, "SECOND", 1, 1, "", ""}, {nullptr, "SIGN", 1, 1, "", ""}, {nullptr, "SMALL", 2, 2, "", ""},
        {nullptr, "STDEV.S", 1, -1, "", ""}, {nullptr, "STDEVP", 1, -1, "", ""}, {nullptr, "STDEV.P", 1, -1, "", ""}, {nullptr, "SUBSTITUTE", 3, 4, "", ""},
        {nullptr, "SUMIF", 2, 3, "", ""}, {nullptr, "SUMPRODUCT", 1, -1, "", ""}, {nullptr, "TIME", 3, 3, "", ""}, {nullptr, "TRIM", 1, 1, "", ""},
        {nullptr, "TRUNC", 1, 2, "", ""}, {nullptr, "UPPER", 1, 1, "", ""}, {nullptr, "VALUE", 1, 1, "", ""}, {nullptr, "VAR.S", 1, -1, "", ""},
        {nullptr, "VARP", 1, -1, "", ""}, {nullptr, "VAR.P", 1, -1, "", ""}, {nullptr, "VLOOKUP", 3, 4, "", ""}, {nullptr, "WEEKDAY", 1, 2, "", ""},
        {nullptr, "XLOOKUP", 3, 6, "", ""}, {nullptr, "YEAR", 1, 1, "", ""},
    };
    return list;
}
int findFunction(const std::string& name, Dialect d) {
    static const auto maps = [] {
        std::pair<std::map<std::string, int>, std::map<std::string, int>> m;     // 4D View names in lower case; Excel's in capitals
        for (std::size_t i = 0; i < functions().size(); ++i) {
            if (functions()[i].view) m.first[lower(functions()[i].view)] = int(i);
            if (functions()[i].excel) m.second[functions()[i].excel] = int(i);
        }
        return m;
    }();
    if (d == Dialect::view) {
        if (auto i = maps.first.find(lower(name)); i != maps.first.end()) return i->second;
        if (auto i = maps.second.find(name); i != maps.second.end() && !functions()[std::size_t(i->second)].view) return i->second;
        return -1;
    }
    std::string up = name;
    for (char& c : up) if (c >= 'a' && c <= 'z') c = char(c - 32);
    for (const char* p : {"_XLFN.", "_XLWS."}) if (up.rfind(p, 0) == 0) up = up.substr(6);
    auto i = maps.second.find(up);
    return i == maps.second.end() ? -1 : i->second;
}

}  // namespace pv
