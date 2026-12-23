// One worksheet: cells, sizes, styles, names, pictures and print settings, with undo and recalculation.
// It knows neither 4D nor the screen. The caller holds the area's lock.
#pragma once
#include "Grid.h"
#include "formula/Formula.h"
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace pv {

struct Dimension {                                // of a row or a column
    std::int32_t size = -1;                       // -1: the default
    bool hidden = false, breakBefore = false;
    std::string header;                           // replaces the number or the letters
    bool operator==(const Dimension&) const = default;
};
struct StyleSheet { std::int32_t id = 0; std::string name; Style style; bool builtIn = false; bool operator==(const StyleSheet&) const = default; };
struct StyleRegion { Range range; Style style; };              // for whole columns, rows and other large ranges
struct BorderFrame { std::array<Edge, 6> e; };                 // left top right bottom innerHor innerVert
struct BorderRegion { Range range; BorderFrame frame; };
struct NamedRange { std::string name; Range range; bool operator==(const NamedRange&) const = default; };
struct FloatingPicture {
    PicturePtr picture;
    std::string expression;                       // a variable, a field or a formula that gives the picture
    std::int32_t table = 0, field = 0;
    Pos anchor{1, 1};
    double dx = 0, dy = 0, width = 0, height = 0; // pixels at 100%
    std::int32_t mapping = 5;
    bool background = false, locked = false, fixedSize = true;
};
struct PrintSetup {
    std::array<std::int32_t, 30> v{36, 36, 36, 36, 0, 0, 0, 0, 0, 0, 0, 0, 0, 612, 792, 18, 18, 18, 18, 0, 100, 1, 1, 3, 4, 0, 8, 0, 0, 0};
    std::string destination, documentName;
    Range area;                                   // left = 0: everything
    std::array<std::string, 6> headers;           // header left center right, footer left center right
    bool operator==(const PrintSetup&) const = default;
};
struct Information { std::string title, subject, author, company, comment; double created = 0, modified = 0; bool operator==(const Information&) const = default; };

// Columns that show 4D arrays or fields. They start at A1 and hold no cells.
struct DynamicColumn {
    enum class Kind { array, field, calculated } kind = Kind::array;
    std::string variable, method;                 // array name; method of a calculated column
    std::int32_t table = 0, field = 0, type = 0;  // type: 4D's, for a calculated column
    bool operator==(const DynamicColumn&) const = default;
};
struct Dynamic {
    std::vector<DynamicColumn> columns;
    std::int32_t master = 0, rows = 0;
    bool active() const { return !columns.empty(); }
    bool contains(Pos p) const { return p.col >= 1 && p.col <= std::int32_t(columns.size()) && p.row >= 1 && p.row <= rows; }
    Range range() const { return {1, 1, std::int32_t(columns.size()), std::max(1, rows)}; }
    bool operator==(const Dynamic&) const = default;
};

// A value that a change wrote outside the sheet. Undo writes the old one back when nobody else changed it.
struct OutsideWrite {
    enum class Kind { variable, item, field, record } kind = Kind::variable;   // item: of an array; field: of the current record; record: of the selection
    Pos at;                                       // the cell
    std::string name;                             // variable or array
    std::int32_t table = 0, field = 0, master = 0, row = 0;
    std::string key;                              // of the record: its primary key. Empty: it cannot be found again
    Value before, after;
    bool lost = false;                            // the array was sorted: the row says nothing any more
};

struct Sheet {                                    // everything that undo restores
    std::int32_t columns = kDefaultColumns, rows = kDefaultRows;
    std::string name = "Sheet1";                  // in a workbook
    std::int32_t defaultWidth = 108, defaultHeight = 19;
    Grid grid;
    Runs<Dimension> columnDims, rowDims;
    std::vector<StyleRegion> regions;
    std::vector<BorderRegion> borders;
    std::vector<StyleSheet> sheets;
    std::map<std::int32_t, std::string> fonts, formats;       // identifiers start at 1
    std::int32_t nextSheet = 1, nextFont = 1, nextFormat = 1;
    std::vector<NamedRange> names;
    std::vector<FloatingPicture> pictures;
    std::vector<Range> merged;
    PrintSetup print;
    Range exportArea;
    Information info;
    Dynamic dynamic;
};

enum Parts { partValues = 1, partFormulas = 2, partFormats = 4, partBorders = 8, partAll = 15 };

// Cells on their way: copy, cut, drag, PV Copy to blob.
struct Clip {
    Range range;                                  // where they came from
    std::vector<std::pair<Pos, Cell>> cells;      // positions relative to 1,1
    std::vector<std::pair<Pos, Style>> styles;    // resolved, of every cell of a small range, or of the stored cells
    std::vector<std::pair<Pos, Borders>> borders; // same positions; column 0 and row 0 are the outer edges
    std::vector<StyleSheet> sheets;
    std::map<std::int32_t, std::string> fonts, formats;
    std::map<std::int32_t, Dimension> columnDims, rowDims;    // when whole columns or rows were copied
};

struct Request {                                  // what 4D must supply before a formula or a dynamic cell can be shown
    enum class Kind { external, page } kind = Kind::external;
    Pos at;
    ExternalCall call;
    std::int32_t page = 0;
};

class Document final : private Source {
public:
    static constexpr std::int32_t kPage = 100;    // rows of a dynamic area that are read together

    Document();
    void reset(std::int32_t columns = kDefaultColumns, std::int32_t rows = kDefaultRows);
    const Sheet& sheet() const { return s_; }
    Sheet& edit() { modified = true; return s_; } // for parts that take no part in calculations
    void replaced();                              // after a loader filled edit(): builds the indexes again
    Range all() const { return {1, 1, s_.columns, s_.rows}; }
    bool valid(Pos p) const { return p.col >= 1 && p.row >= 1 && p.col <= s_.columns && p.row <= s_.rows; }
    bool valid(const Range& r) const { return valid(Pos{r.left, r.top}) && valid(Pos{r.right, r.bottom}) && r.left <= r.right && r.top <= r.bottom; }
    Err resize(std::int32_t columns, std::int32_t rows);     // outOfRange when cells would be lost

    bool modified = false;
    bool automatic = true;                        // calculation

    // Trust. The lists hold names in lower case; everything is allowed while external calls are not forbidden.
    bool forbidden = false;
    bool foreign = false;                         // came from a file: links and callbacks wait until the host allows external calls
    bool blocked() const { return foreign && forbidden; }
    bool allowsMethod(const std::string&) const;
    bool allowsVariable(const std::string&) const;
    std::vector<std::string> allowedVariables, allowedMethods, allowedCommands;

    // ---- cells
    const Cell* cell(Pos p) const { return s_.grid.find(p); }
    Value value(Pos);                             // calculated when possible; see requests()
    bool ready(Pos);                              // false: a request is waiting
    Err setValue(Pos, Value);                     // removes a formula, a link and a control's binding
    Err setFormula(Pos, FormulaPtr);
    Err setText(Pos, const std::string&, bool percentFormat = true);           // as typed: number, date, formula...
    Err setLink(Pos, Link);
    Err setControl(Pos, Control);
    Err setLinkedValue(Pos, Value);               // new content of a linked variable: keeps the link
    std::string formulaText(Pos, Dialect = Dialect::view);
    std::string editText(Pos);                    // what the editor starts with
    std::string display(Pos);                     // formatted
    std::string displayValue(const Value&, const Style&);
    bool contentAt(Pos) const;
    Range used(bool contentOnly = true) const;    // dynamic area included; left = 0 when empty
    std::vector<NamedRange>::const_iterator name(const std::string&) const;
    Err setName(Pos, const std::string&, bool replace);
    std::string nameAt(Pos) const;                // names of the cell, separated by ;

    // ---- calculation
    std::vector<Request> takeRequests();
    void answer(const Request&, Value);
    void answerPage(std::int32_t page, std::vector<std::vector<Value>> rowsOfColumns);
    void recalculate(bool external);              // everything volatile, and with external every 4D call
    void recalculateAll();
    void setDynamic(Dynamic);                     // forgets the values read so far
    void setDynamicValue(Pos, Value);
    void setClock(std::function<double()> now) { clock_ = std::move(now); }
    double time() { return now(); }               // seconds since 1970, local
    std::uint64_t version() const { return version_; }        // grows with every visible change

    // ---- appearance
    Style style(Pos) const;                       // all properties; the mask tells which ones were set by someone
    Style sheetStyle(std::int32_t id) const;      // resolved
    static Style defaults();
    std::int32_t cellProperty(Pos, std::int32_t property) const;
    std::int32_t rangeProperty(const Range&, std::int32_t property) const;      // the mixed value when they differ
    Err setProperty(const Range&, std::int32_t property, std::int32_t value);
    Err setSheetProperty(std::int32_t id, std::int32_t property, std::int32_t value);
    void clearStyle(const Range&);
    const StyleSheet* styleSheet(std::int32_t id) const;
    Borders bordersAt(Pos) const;                 // style 0 when there is none
    void setBorders(const Range&, const BorderFrame&);       // edges with style -1 stay as they are
    void clearBorders(const Range&);
    std::int32_t fontId(const std::string& name, bool add = true);
    std::string fontName(std::int32_t id) const;
    std::int32_t formatId(const std::string& format, bool add = true);
    std::string formatText(std::int32_t id) const;
    std::int32_t styleIndex(const Style&);        // in the pool shared by the undo steps
    std::int32_t borderIndex(const Borders&);
    const Style& pooledStyle(std::int32_t i) const { return styles_[std::size_t(i)]; }
    const Borders& pooledBorders(std::int32_t i) const { return borderPool_[std::size_t(i)]; }

    // ---- geometry, in pixels at 100%
    std::int32_t columnWidth(std::int32_t c) const;           // 0 when hidden
    std::int32_t rowHeight(std::int32_t r) const;
    double columnLeft(std::int32_t c) const;      // from the left of column 1; c may be columns + 1
    double rowTop(std::int32_t r) const;
    std::int32_t columnAt(double x) const;        // clamped
    std::int32_t rowAt(double y) const;
    void setSize(bool rows, std::int32_t first, std::int32_t last, std::int32_t size);      // -1: back to the default
    void changeDims(bool rows, std::int32_t first, std::int32_t last, const std::function<void(Dimension&)>&);
    Rect cellRect(const Range&) const;

    // ---- structure
    Err insert(bool rows, std::int32_t at, std::int32_t count);
    Err remove(bool rows, std::int32_t at, std::int32_t count);
    Err insertCells(const Range&, bool down);
    Err deleteCells(const Range&, bool up);
    Err clear(const Range&, int parts, bool keepLocked = false);
    Clip copy(const Range&);
    Err paste(const Clip&, Pos at, int parts, Range* pasted = nullptr);
    Err move(const Range& from, Pos to);          // formulas that read the cells follow them
    Err fill(const Range&, bool down);
    struct SortKey { std::int32_t index = 0; bool ascending = true; };
    Err sort(const Range&, bool byColumns, const std::vector<SortKey>&);        // byColumns: the keys are columns, rows move
    void freezeReferences();
    bool locked(Pos) const;

    // ---- undo
    void begin(const std::string& label);         // before a change by the user; also without allowUndo, for rollback
    void beginProgram();                          // before a change by a command: all of them make one step
    void abandon();                               // the change that begin announced did not happen
    std::vector<OutsideWrite> rollback();         // takes back what followed begin; the caller writes back what is returned
    bool keepsSteps() const { return !undo_.empty() && !undo_.back().replaced; }
    void wrote(OutsideWrite);                     // adds to the last step, if there is one
    const std::vector<OutsideWrite>& undoWrites() const;
    const std::vector<OutsideWrite>& redoWrites() const;
    void arraysMoved(const std::vector<std::string>&);        // sorted: their rows cannot be found again
    // New and Open: this document continues the list of the one it replaces, which old keeps with its area.
    void replaces(Document& old, const std::string& label, std::shared_ptr<void> keeper);
    std::shared_ptr<void> replacement(bool redo) const;       // what the next undo or redo brings back, if it is a document
    void takeSteps(Document& from, bool redo, std::shared_ptr<void> keeper);      // makes that undo or redo, after the documents changed places
    void saved();                                 // this state is the one in the file
    bool canUndo() const { return allowUndo && !undo_.empty(); }
    bool canRedo() const { return allowUndo && !redo_.empty(); }
    bool undo();
    bool redo();
    std::string undoLabel() const { return undo_.empty() ? "" : undo_.back().label; }
    std::string redoLabel() const { return redo_.empty() ? "" : redo_.back().label; }
    void clearUndo() { undo_.clear(); redo_.clear(); }
    std::size_t undoLevels = 100;
    bool allowUndo = true;

private:
    struct Step {
        Sheet sheet;
        std::string label;
        bool program = false, modified = false;
        std::vector<OutsideWrite> writes;
        std::shared_ptr<void> replaced;           // the document before New or Open, kept by the area
    };
    using Key = std::uint64_t;
    static Key key(Pos p) { return std::uint64_t(std::uint32_t(p.row)) << 32 | std::uint32_t(p.col); }
    static Pos pos(Key k) { return {std::int32_t(std::uint32_t(k)), std::int32_t(k >> 32)}; }

    // Source
    bool cell(Pos, Value&) override;
    bool each(const Range&, const std::function<void(Pos, const Value&)>&) override;
    std::optional<Range> named(const std::string&) override;
    bool external(const ExternalCall&, Value&) override;
    Range extent() override { return all(); }
    double now() override;
    double random() override;

    void changed(Pos);
    void structureChanged();                      // references moved: index again, calculate everything
    void index();
    void propagate();
    bool settle(Pos);
    void addDependencies(Pos, const Formula&);
    void dynamicCell(Pos, Value&, bool& ready);
    bool allowed(const ExternalCall&) const;
    void shiftOthers(const Shift&);
    Err guardStructure(const Range&) const;
    struct Positions { std::vector<std::int32_t> last; std::vector<double> end; std::vector<double> each; bool valid = false; };
    void measure(bool rows) const;

    Sheet s_;
    std::vector<Style> styles_;
    std::vector<Borders> borderPool_;
    std::map<Style, std::int32_t> styleMap_;
    std::map<Borders, std::int32_t> borderMap_;
    std::vector<Step> undo_, redo_;
    std::uint64_t version_ = 1;
    mutable Positions columnPositions_, rowPositions_;

    bool indexed_ = false;
    std::unordered_map<Key, std::vector<Key>> readers_;       // cell -> formulas that read it
    std::vector<std::pair<Range, Key>> rangeReaders_;
    std::unordered_set<Key> formulas_, volatile_, externals_, dirty_, fresh_, active_;
    std::vector<Pos> changed_;
    std::unordered_map<Key, std::map<std::string, Value>> answers_;
    std::vector<Request> requests_;
    std::set<std::string> requested_;
    std::map<std::int32_t, std::vector<std::vector<Value>>> pages_;
    Pos current_;                                 // the formula being evaluated
    std::optional<Pos> need_;
    bool waiting_ = false;
    std::function<double()> clock_;
    std::uint32_t seed_ = 0x9E3779B9u;
};

}  // namespace pv
