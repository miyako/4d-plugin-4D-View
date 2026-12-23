// Value types shared by every layer. Standard library only.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pv {

using AreaId = std::int32_t;
using Bytes = std::vector<std::uint8_t>;

inline constexpr std::int32_t kMaxRows = 1048576, kMaxColumns = 16384;       // those of XLSX
inline constexpr std::int32_t kDefaultRows = 65535, kDefaultColumns = 2048;

// 1 to 86 are 4D View 2004's codes (contracts/errors.json); 1000 and up are new.
enum class Err : std::int32_t {
    ok = 0, unknown = 1, invalidCommand = 2, obsoleteCommand = 3, obsoleteParameter = 4, outOfRange = 5, arrayName = 6, arrayType = 7,
    numericArray = 8, textArray = 9, arrayCount = 10, arrayCounts = 11, variableType = 12, emptyPicture = 13, externalArea = 14, viewArea = 15,
    memory = 18, io = 19, notView = 20, notCalc = 21, notSylk = 22, badFormatOfDocument = 23, tooRecent = 24, damaged = 25, exists = 26,
    notFound = 27, property = 28, readOnly = 29, selectMode = 30, selectAction = 31, carriageReturn = 32, arrowKeys = 33, enterKey = 34, sort = 35,
    borderEdge = 36, borderStyle = 37, styleTarget = 38, direction = 39, alignment = 40, rotation = 41, headerType = 43, dateFormat = 44,
    pictureFormat = 45, color = 46, styleValue = 47, dragDrop = 48, styleSheet = 49, format = 50, font = 52, picture = 53, selectedRange = 54,
    verticalSplitter = 55, horizontalSplitter = 56, lastPane = 57, paneWidth = 58, paneHeight = 59, column = 60, row = 61, cellLinked = 62,
    range = 63, insertCount = 64, deleteCount = 65, formula = 66, columnWidth = 67, rowHeight = 68, cellName = 69, nameUsed = 70,
    noLinkedColumn = 71, linkedCounts = 72, linkedMaster = 73, calculatedType = 74, tableOrField = 75, table = 76, field = 77, fieldType = 78,
    noSelection = 79, noRecord = 80, nothingToPrint = 81, styleExists = 85, linkedArea = 86,
    malformedCsv = 1001, unsupportedWorkbook = 1002, legacyDocument = 1003, untrusted = 1004, cancelled = 1005, writeOnlyFormat = 1006,
    tooManyCells = 1007, unavailable = 1008, locked = 1009, noMethod = 1010, encrypted = 1011, changedElsewhere = 1015,
};

template <class T> struct Result {          // T is default-constructed on error
    T value{};
    Err error = Err::ok;
    explicit operator bool() const { return error == Err::ok; }
};

struct Point { double x = 0, y = 0; bool operator==(const Point&) const = default; };
struct Rect {
    double x = 0, y = 0, width = 0, height = 0;
    double right() const { return x + width; }
    double bottom() const { return y + height; }
    bool contains(Point p) const { return p.x >= x && p.x < right() && p.y >= y && p.y < bottom(); }
    bool operator==(const Rect&) const = default;
};

struct Pos {                                // 1-based column and row
    std::int32_t col = 0, row = 0;
    bool operator==(const Pos&) const = default;
    bool operator<(const Pos& o) const { return row != o.row ? row < o.row : col < o.col; }
};
struct Range {                              // inclusive
    std::int32_t left = 0, top = 0, right = 0, bottom = 0;
    bool contains(Pos p) const { return p.col >= left && p.col <= right && p.row >= top && p.row <= bottom; }
    bool contains(const Range& r) const { return r.left >= left && r.right <= right && r.top >= top && r.bottom <= bottom; }
    bool meets(const Range& r) const { return r.left <= right && r.right >= left && r.top <= bottom && r.bottom >= top; }
    bool single() const { return left == right && top == bottom; }
    std::int64_t count() const { return std::int64_t(right - left + 1) * (bottom - top + 1); }
    bool operator==(const Range&) const = default;
};

std::string columnName(std::int32_t column);                     // 1 is A, 27 is AA
std::int32_t columnNumber(const std::string&);                   // 0: not a column name
std::string cellName(Pos);

}  // namespace pv
