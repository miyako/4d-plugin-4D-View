// Shared by the editor's files: input (Editor.cpp), drawing (Paint.cpp), menus and bars (Bars.cpp), dialogs (Dialogs.cpp).
#pragma once
#include "Editor.h"
#include "core/Strings.h"
#include "render/Render.h"
#include <chrono>
#include <functional>

struct ImGuiContext;
class SkCanvas;

namespace pv::ui {

struct Catalog { struct Table { std::int32_t number; std::string name; std::vector<std::pair<std::int32_t, FieldInfo>> fields; }; std::vector<Table> tables; bool loaded = false; };

struct ImVec2Pair { float x = 0, y = 0; };

struct EditorImpl {
    explicit EditorImpl(std::shared_ptr<Area>);
    ~EditorImpl();

    std::shared_ptr<Area> area;                   // locked while a public function runs
    ImGuiContext* imgui = nullptr;
    double width = 0, height = 0, scale = 1;
    bool dark = false, contrast = false, focused = false;
    std::string language = "en";
    int frames = 3;
    std::uint64_t shownVersion = 0, shownChanges = 0;
    std::string message;                          // at the bottom for a few seconds
    std::chrono::steady_clock::time_point messageUntil;

    // Work for run(): with the host, and with no lock held. An error is shown.
    using Work = std::function<Err(Host&)>;
    std::deque<Work> work;
    void later(Work w) { work.push_back(std::move(w)); }
    void send(std::int32_t c);
    void step(const char* label, std::function<Err(Area&)> fn);
    void say(Err, const std::string& text = {});
    bool scrolled = false, zoomed = false;        // by the user, since the last event
    std::int32_t tableCount = 0;
    Catalog catalog;
    void loadCatalog();
    std::string t(const char* key) const { return tr(language, key); }
    std::string t(const std::string& key) const { return tr(language, key.c_str()); }

    // ---- geometry, area-local points
    struct Button { std::int32_t command = 0; Rect box; int kind = 0; };          // kind 0 button, 1 list, 2 gap
    std::vector<Button> buttons;
    Rect menuBar, bars, formula, nameBox, formulaText, columnHead, rowHead, cells, barV, barH;
    double formulaHeight = 24;
    std::vector<double> columnAt, rowAt;          // left and top of each pane
    void layout();
    bool small() const;                           // shown as a button that opens a window
    double k() const { return area->factor(); }
    Rect pane(std::size_t i, std::size_t j) const;
    Range visible(std::size_t i, std::size_t j) const;
    Rect toView(std::size_t i, std::size_t j, const Rect& document) const;
    std::size_t paneIndex(bool rows, double at) const;
    Rect thumb(bool rows, std::size_t pane, double* scale = nullptr) const;
    Rect splitHandle(bool rows) const;
    struct Hit { enum Where { none, cell, columnHeader, rowHeader, corner, columnEdge, rowEdge, splitColumns, splitRows, newColumns, newRows, scrollV, scrollH, button, formula, name, formulaEdge, picture } where = none; std::size_t i = 0, j = 0; Pos at; double dx = 0, dy = 0; int index = -1; };
    Hit locate(Point) const;
    Pos cellAt(std::size_t i, std::size_t j, Point) const;

    // ---- interaction
    enum class Drag { none, chrome, select, cells, columnSize, rowSize, splitColumns, splitRows, scroll, text, picture, reference, formulaEdge, control } drag = Drag::none;
    Hit pressed;
    Point start, last;
    std::uint32_t modifiers = 0;
    bool moved = false, waitingSelect = false;
    double grab = 0;                              // scroll thumb, size
    double sizing = 0;                            // where the line under the pointer is
    Pos anchor;
    Selection base;                               // before a selection with Ctrl
    std::optional<Selection> preview;
    std::optional<DropPlan> plan;
    Range planShape;                              // of what is dropped
    int picture = -1, pictureHandle = 0;          // selected floating picture; handle 1 to 8 sizes it
    Rect pictureFrom, pictureTo;
    std::string cursorName = "arrow", tip;
    double wheelX = 0, wheelY = 0, magnified = 1;
    std::chrono::steady_clock::time_point lastScroll;

    bool handle(const Input&);
    void mouseDown(const Input&);
    void press(const Input&, const Hit&);
    void pressCell(const Input&, const Hit&);
    void mouseMove(const Input&);
    void mouseUp(const Input&);
    void hover(Point);
    void wheel(const Input&);
    void zoomTo(double percent, Point);
    void smartZoom(Point);
    void autoScroll();
    void scrollBy(bool rows, std::size_t pane, double pixels);
    bool key(const Input&);
    void act(const Input&);                       // a key after the method on the keyboard event let it pass
    void typed(const Input&);
    bool shortcut(const Input&);
    void move(Pos, bool extend, std::uint32_t modifiers, int triggerBit);
    Pos next(Pos, int dx, int dy) const;
    Pos within(Pos, int dx, int dy) const;        // Tab and Return inside the selection
    Range between(Pos, Pos) const;
    Range whole(bool rows, std::int32_t from, std::int32_t to) const;
    bool allows(bool rows) const;                 // the selection mode takes whole rows or columns
    int triggerOf(int clicks, std::uint32_t mods) const;
    std::int32_t eventModifiers(std::uint32_t mods) const { return (mods & shift ? 512 : 0) | (mods & option ? 2048 : 0) | (mods & (command | control) ? 4096 : 0); }
    std::optional<DropPlan> dropAt(Area& from, const Hit&, Point) const;
    void cancelDrag();

    // ---- typing into a cell
    std::u16string marked;
    std::int32_t markedCaret = 0;
    std::pair<std::int32_t, std::int32_t> reference{-1, -1};                      // text of a cell name being pointed at
    std::chrono::steady_clock::time_point caretSince;
    double barScroll = 0;
    Rect entryBox() const;                        // on the sheet
    render::Look entryLook() const;
    std::u16string entryText(std::int32_t* caret = nullptr) const;                // with the composition
    void insert(std::u16string_view);
    void erase(bool forward, bool word);
    void setCaret(std::int32_t, bool extend);
    bool entryKey(const Input&);
    bool canPoint() const;                        // a click on a cell adds its name to the formula
    void point(const Range&);
    std::int32_t entryIndex(Point, bool bar) const;
    std::optional<Rect> caretRect() const;
    void finish(int dx, int dy, bool enter);      // validates, then moves
    bool takesText() const;

    // ---- drawing
    bool render(void* bgra, int w, int h, std::size_t row);
    void paintSheet(SkCanvas&);
    void paintChrome(SkCanvas&);
    void paintSmall(SkCanvas&);
    std::map<std::int32_t, CommandState> states;
    std::string statesKey;
    CommandState state(std::int32_t command);
    std::uint64_t breaksVersion = 0;
    std::vector<Range> breaks;

    // ---- menus, lists and dialogs, between ImGui::NewFrame and Render
    bool menuOpen = false;
    int openMenu = 0;
    std::int32_t list = 0;                        // open list: a toolbar command, or one of these
    enum { functionList = -1, cellMenu = -2, barMenu = -3, controlList = -4, headerMenu = -5 };
    bool listNew = false;
    Point listAt;
    Pos controlAt;
    std::vector<std::string> controlItems;
    std::string controlText, number;
    void openList(std::int32_t, Point);
    void drawMenus();
    void drawList();
    void functionMenu();
    bool item(std::int32_t command, const char* keys = nullptr);
    bool pick(const std::string& label, bool on, int id);                         // a line of a list; ImGui itself hides what follows ##
    bool palette(const char* id, std::int32_t& color, bool none);

    std::int32_t dialog = 0;                      // a command number, or pictureDialog
    enum { pictureDialog = -6 };
    bool dialogNew = false;
    int dialogFrames = 0;
    std::map<std::string, std::string> text;
    std::map<std::string, std::int32_t> choice;   // kMixed where the cells differ
    std::set<std::string> touched;
    static constexpr std::int32_t kMixed = INT32_MIN;
    struct Row { std::string label; std::vector<std::int32_t> v; std::string s; };
    std::vector<Row> rows;                        // of the dialog's list
    int row = -1;
    std::vector<std::string> names_;              // to delete
    std::vector<StyleSheet> sheets;               // being edited
    std::int32_t sheetNow = -1, nextSheet = 1;
    render::Layout pages;
    unsigned long long pageTexture = 0;
    int pageShown = -1, pageAsked = 0;
    double pageScale = 0, pageZoom = 0;           // zoom 0: the whole page
    ImVec2Pair pageSize;
    void openDialog(std::int32_t);
    void drawDialog();
    void dialogBody();
    bool applyDialog();                           // false: a value is not acceptable
    void closeDialog();
    void previewBody();
    void styleRows();
    void loadStyle(const std::function<std::int32_t(std::int32_t)>& get);
    std::vector<std::pair<std::int32_t, std::int32_t>> changedStyle();
    void loadSheet();
    void keepSheet();
    void label(const char* key);
    bool textRow(const char* key, double width = 220, bool lines = false);
    bool comboRow(const char* key, const std::vector<std::string>& items, int first = 0);
    bool checkRow(const char* key);
    void colorRow(const char* key, bool automatic);
    void formatRow(const char* key);
    bool tableRow(const char* key);
    bool fieldRow(const char* key, const char* tableKey, bool none = false);
    std::optional<std::int32_t> numberOf(const char* key, double least, double most);
    std::string fieldName(FieldRef) const;
    bool typedText(const char* id, std::string&, double width, int flags = 0);
};

}  // namespace pv::ui
