// One area: a document, what is selected in it, its panes and its settings. Knows neither 4D nor the screen.
#pragma once
#include "codec/Codec.h"
#include "core/Document.h"
#include <atomic>
#include <mutex>

namespace pv {

namespace area {                                  // theme PV Area properties
enum : std::int32_t {
    selectMode = 0, selectHighlight, selectNull, currentHighlight, resizableColumns, resizableRows, inputTrigger, selectTrigger, carriageReturn,
    arrowKeys, vertPanes, horPanes, dragTrigger, dragAllowed, dropMode, enterMode, recordTag, fieldTag, fieldWrapper, copyHidden, headersSort,
    columnHeadersHeight, rowHeadersWidth, columnHeaders, rowHeaders, menuBar, standardBar, numbersBar, styleBar, bordersBar, formulaBar,
    horGrid, vertGrid, dropAllowed, horScrollbar, vertScrollbar, zoom, savingDialog, reserved, allowUndo, showSelection, count,
};
}
namespace event {                                 // theme PV Event
enum : std::int32_t { gettingFocus = 0, losingFocus, clicked, rightClicked, doubleClicked, scrolled, keyboard, selectionChanged, activeCellChanged,
                      cellValueChanged, drag, drop, columnResize, rowResize, columnSort, contextualClick, zoomChanged = 100 };
}
namespace trigger { enum : std::int32_t { inputKey = 1, inputEnter = 2, inputGain = 4, selectArrow = 1, selectTab = 2, selectReturn = 4, click = 8, doubleClick = 16 }; }

class Selection {                                 // ranges that never overlap
public:
    const std::vector<Range>& ranges() const { return r_; }
    bool empty() const { return r_.empty(); }
    bool contains(Pos) const;
    bool contains(const Range&) const;            // the ranges together cover it
    void clear() { r_.clear(); }
    void set(const Range& r) { r_ = {r}; }
    void add(const Range&);
    void remove(const Range&);
    Range bounds() const;
    bool operator==(const Selection&) const = default;
private:
    std::vector<Range> r_;
};

struct Pane {
    std::int32_t size = 0;                        // pixels on the screen; the last one takes the rest
    double scroll = 0;                            // pixels at 100% from cell A1, at the edge of a column or a row
    bool lockScroll = false, lockSplitter = false, cursor = true;
};
struct Entry { Pos at; std::u16string text; std::int32_t anchor = 0, caret = 0; bool bar = false; };          // a cell being edited; bar: in the formula bar

// What a document brings along or changes in its area. Undo of New and Open puts it back.
struct AreaView {
    std::array<std::int32_t, area::count> properties{};
    std::array<Edge, 6> edges;                    // PV SET BORDER STYLE
    Pos current{1, 1}, previous{1, 1};
    Selection selection;
    std::vector<Pane> columns{1}, rows{1};        // vertical and horizontal panes
    std::int32_t activeColumnPane = 0, activeRowPane = 0;
    std::set<std::int32_t> disabled;              // commands
    std::vector<std::string> dragSignatures, dropSignatures;
    std::string path;                             // the file behind Save
    std::int32_t format = 0;
    bool templated = false;                       // while saving or reading: opens as an untitled copy
    bool pageBreaks = false, references = false, pictures = true;
    std::vector<std::string> warnings;            // of the last file read; empty after saving
    std::vector<std::string> sheets;              // names in that workbook, in its order
    std::int32_t sortedColumn = 0, sortOrder = 0; // the mark in the header
};
struct Area : AreaView {
    enum class Kind { offscreen, form, window } kind = Kind::offscreen;
    Area();
    std::mutex mutex;
    AreaId id = 0;
    Document document;
    std::string name;                             // the form object's
    double viewWidth = 0, viewHeight = 0;         // of the cells without headers, screen pixels; 0 offscreen
    std::map<std::int32_t, std::string> eventMethods, commandMethods;
    bool allDisabled = false;
    std::array<std::int32_t, 15> dropInfo{};
    std::string dragSource, dropTarget;           // names of the objects
    std::vector<std::string> sourceSignatures;
    std::string title;
    std::optional<Entry> entry;
    std::int32_t dialog = 0;                      // command number of a dialog that the editor must open
    Err lastError = Err::ok;
    std::string lastErrorText;
    bool enterable = true;
    std::set<std::int32_t> inEvent;               // events whose method is running
    std::uint64_t changes = 0;                    // grows when something other than the document changes
    struct Find { std::string text, replacement; bool values = true, whole = false; } find;
    std::vector<std::pair<std::int32_t, std::int32_t>> repeatProperties;          // Edit > Repeat
    std::int32_t repeatCommand = 0;
    Range moveSource;                             // Edit > Move: selected first, then the destination
    Pos moveTarget;
    std::int32_t borderKind = 1, borderColor = 0;                                 // of the border toolbar

    std::int32_t get(std::int32_t p) const { return properties[std::size_t(p)]; }
    double factor() const { return get(area::zoom) / 100.0; }
    std::vector<Range> targets() const;           // the selection, or the current cell
    void setCurrent(Pos, bool select = true);     // keeps the previous one
    void reveal(Pos);                             // scrolls when the cell is not visible
    void scrollTo(bool rows, std::size_t pane, double to);                        // at the edge of a cell
    double paneSize(bool rows, std::size_t) const;                               // screen pixels
    void fitDocument();                           // after the number of rows or columns changed
    void replaceDocument(Document, const char* undoLabel);    // with a label: undo brings the old document back
    bool undo(bool redo);                         // the document, or the one before New or Open
    json::Value toJson() const;                   // saved with the document
    void fromJson(const json::Value&, bool trusted = true);     // not trusted: no methods
};

class Registry {
public:
    static Registry& shared();
    std::shared_ptr<Area> create(Area::Kind);
    std::shared_ptr<Area> get(AreaId);            // 0: the settings of areas to come
    bool destroy(AreaId);
    std::vector<AreaId> ids();
    void clear();
private:
    std::shared_ptr<Area> defaults();             // locked
    std::mutex mutex_;
    std::map<AreaId, std::shared_ptr<Area>> areas_;
    std::shared_ptr<Area> default_;
    AreaId next_ = 1;
};

}  // namespace pv
