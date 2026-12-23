// What a cell holds: a value, a formula, a style, borders and links.
#pragma once
#include "Types.h"
#include <array>
#include <map>
#include <variant>

namespace pv {

struct Picture { Bytes bytes; std::string mime; double width = 0, height = 0; };        // natural size in points
using PicturePtr = std::shared_ptr<const Picture>;

// Errors a formula can return. Shown in the cell.
enum class FormulaError : std::uint8_t { none, value, divide, reference, name, cycle, number, blocked, record, notFound, parameters, external, unsupported };

struct Value {
    enum class Kind : std::uint8_t { none, number, time, date, dateTime, boolean, text, picture, error };
    Kind kind = Kind::none;
    FormulaError error = FormulaError::none;
    double number = 0;                            // date: days since 1970 (kNullDate); time: seconds; dateTime: seconds since 1970
    std::variant<std::monostate, std::shared_ptr<const std::string>, PicturePtr> data;

    static Value of(double n) { Value v; v.kind = Kind::number; v.number = n; return v; }
    static Value ofText(std::string s) { Value v; v.kind = Kind::text; v.data = std::make_shared<const std::string>(std::move(s)); return v; }
    static Value ofBool(bool b) { Value v; v.kind = Kind::boolean; v.number = b; return v; }
    static Value ofDate(double days) { Value v; v.kind = Kind::date; v.number = days; return v; }
    static Value ofTime(double seconds) { Value v; v.kind = Kind::time; v.number = seconds; return v; }
    static Value ofDateTime(double seconds) { Value v; v.kind = Kind::dateTime; v.number = seconds; return v; }
    static Value ofPicture(PicturePtr p) { Value v; v.kind = Kind::picture; v.data = std::move(p); return v; }
    static Value ofError(FormulaError e) { Value v; v.kind = Kind::error; v.error = e; return v; }
    bool empty() const { return kind == Kind::none; }
    bool isError() const { return kind == Kind::error; }
    const std::string& text() const { static const std::string none; auto* p = std::get_if<std::shared_ptr<const std::string>>(&data); return p && *p ? **p : none; }
    PicturePtr picture() const { auto* p = std::get_if<PicturePtr>(&data); return p ? *p : nullptr; }
    std::int32_t typeCode() const;                // theme PV Cell value type
    bool operator==(const Value&) const;
};

// Style properties 0 to 33 of the theme PV Style properties. A property that is not set comes from the
// style sheet the cell is based on, then from the style sheet Cells.
namespace prop {
enum : std::int32_t {
    locked = 0, hidden = 1, spellcheck = 2, usePictureHeight = 3, basedOn = 4, formatAlpha = 6, formatNum = 7, formatBool = 8, formatDateTime = 9,
    formatPicture = 10, backEven = 11, backOdd = 12, textEven = 13, textOdd = 14, zeroEven = 15, zeroOdd = 16, minusEven = 17, minusOdd = 18,
    font = 19, size = 20, face = 21, bold = 22, italic = 23, underline = 24, outline = 25, shadow = 26, condensed = 27, extended = 28,
    horizontal = 29, vertical = 30, rotation = 31, forcedText = 32, wrap = 33, count = 34, cellWidth = 100, cellHeight = 101,
};
}
struct Style {
    std::uint64_t mask = 0;
    std::array<std::int32_t, prop::count> v{};
    bool has(std::int32_t p) const { return mask >> p & 1; }
    void set(std::int32_t p, std::int32_t value) { mask |= 1ull << p; v[std::size_t(p)] = value; }
    void clear(std::int32_t p) { mask &= ~(1ull << p); v[std::size_t(p)] = 0; }
    std::int32_t get(std::int32_t p) const { return v[std::size_t(p)]; }
    void over(const Style& base) { for (int p = 0; p < prop::count; ++p) if (!has(p) && base.has(p)) set(p, base.get(p)); }
    auto operator<=>(const Style&) const = default;
};
struct Edge { std::int32_t style = -1, color = 0;                // -1: not set here
              auto operator<=>(const Edge&) const = default; };
// Each edge is stored once: on the cell to its left or above it. Column 0 and row 0 hold the outer ones.
struct Borders { Edge right, bottom; auto operator<=>(const Borders&) const = default; };

struct Control { std::int32_t type = 0; std::string variable, method, title; bool operator==(const Control&) const = default; };
struct Link { enum class Kind { none, variable, field } kind = Kind::none; std::string variable; std::int32_t table = 0, field = 0; bool operator==(const Link&) const = default; };
struct Extra { Control control; Link link; bool operator==(const Extra&) const = default; };

struct Formula;                                   // formula/Formula.h
struct Cell {
    Value value;                                  // the result, when there is a formula or a link
    std::shared_ptr<const Formula> formula;
    std::shared_ptr<const Extra> extra;
    std::int32_t style = -1, border = -1;         // in the document's pools; -1: the row's or the column's
    bool blank() const { return value.empty() && !formula && !extra && style < 0 && border < 0; }
    bool content() const { return !value.empty() || formula || extra; }
};

}  // namespace pv
