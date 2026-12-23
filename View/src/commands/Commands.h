// The PV language on the core, without the 4D SDK. The plugin, the editor and viewctl all call this.
#pragma once
#include "Area.h"
#include <span>

namespace pv {

enum class Kind : std::uint8_t { none, integer, text, real, date, time, picture, blob, array, pointer, object };    // object: only as a result, as JSON
enum class Dir : std::uint8_t { in, out, inout };

// A 4D array. items hold cell values, or text with the name for arrays of pointers.
struct ArrayValue {
    enum class Type : std::uint8_t { none, integer, real, text, date, time, boolean, picture, pointer, other } type = Type::none;
    std::vector<Value> items;
};
struct Pointer { std::string variable; std::int32_t table = 0, field = 0; };
struct Arg { std::variant<std::monostate, std::int32_t, double, std::string, Value, Bytes, ArrayValue, Pointer> v; };       // Value: date, time, picture

struct ParameterInfo { const char* name; Kind kind; Dir dir; bool optional; };
struct CommandInfo { int selector; const char* name; Kind returns; std::vector<ParameterInfo> parameters; };
const std::vector<CommandInfo>& commandTable();   // by selector, from 2
const CommandInfo* findCommand(std::string_view name);

struct FieldInfo { std::string table, field; enum class Type { text, number, date, time, boolean, picture, blob, object, other } type = Type::other; };
struct FieldRef { std::int32_t table = 0, field = 0; };

// Everything the commands need from their host. The defaults are those of a host without a database or a screen.
class Host {
public:
    virtual ~Host() = default;
    virtual std::int32_t process() { return 1; }
    virtual bool interactive() { return false; }  // may show dialogs
    virtual std::string language() { return "en"; }

    // Calls a project method. result receives what it returns. False: no such method.
    virtual bool callMethod(const std::string&, const std::vector<Arg>&, Value* result = nullptr) { (void)result; return false; }
    virtual Value external(const ExternalCall&) { return Value::ofError(FormulaError::external); }        // for a formula
    virtual Result<Value> readVariable(const std::string&) { return {{}, Err::unavailable}; }
    virtual Err writeVariable(const std::string&, const Value&) { return Err::unavailable; }
    virtual std::int32_t arraySize(const std::string&) { return -1; }                                      // -1: not an array
    virtual ArrayValue readArray(const std::string&, std::int32_t first, std::int32_t count) { (void)first; (void)count; return {}; }
    virtual Err writeArray(const std::string&, std::int32_t row, const Value&) { (void)row; return Err::unavailable; }     // row 0: the element 0

    virtual std::int32_t tableCount() { return 0; }
    virtual std::int32_t fieldCount(std::int32_t) { return 0; }
    virtual Result<FieldInfo> fieldInfo(FieldRef) { return {{}, Err::tableOrField}; }
    virtual Result<Value> readField(FieldRef) { return {{}, Err::noRecord}; }                              // of the current record
    virtual Err writeField(FieldRef, const Value&) { return Err::noRecord; }
    virtual std::int32_t selectionSize(std::int32_t) { return 0; }
    // Values of the master table's selection, related tables included. One vector for each field.
    virtual Result<std::vector<std::vector<Value>>> readSelection(std::int32_t master, const std::vector<FieldRef>&, std::int32_t first, std::int32_t count) { (void)master; (void)first; (void)count; return {{}, Err::noSelection}; }
    virtual Err writeSelection(std::int32_t master, std::int32_t row, FieldRef, const Value&) { (void)master; (void)row; return Err::noSelection; }
    virtual FieldRef primaryKey(std::int32_t table) { (void)table; return {}; }                             // field 0: none
    virtual Err sortSelection(std::int32_t master, FieldRef, bool ascending) { (void)master; (void)ascending; return Err::noSelection; }
    virtual Err sortArrays(const std::vector<std::string>&, std::size_t key, bool ascending) { (void)key; (void)ascending; return Err::unavailable; }
    virtual std::vector<Value> calculatedColumn(const std::string& method, AreaId, std::int32_t column, std::int32_t type, std::int32_t first, std::int32_t count) { (void)method; (void)column; (void)type; (void)first; (void)count; return {}; }

    virtual Result<Bytes> readFile(const std::string&) { return {{}, Err::notFound}; }
    virtual Err writeFile(const std::string&, const Bytes&) { return Err::io; }                            // atomic
    virtual bool fileExists(const std::string&) { return false; }
    virtual Result<std::string> chooseFile(bool save, const std::string& suggestion, std::int32_t& format) { (void)save; (void)suggestion; (void)format; return {{}, Err::unavailable}; }
    virtual void setSystem(bool ok, const std::string* document) { (void)ok; (void)document; }             // OK and Document
    virtual void alert(const std::string&) {}
    virtual bool confirm(const std::string& message, const std::string& ok, const std::string& cancel) { (void)message; (void)ok; (void)cancel; return false; }
    virtual void beep() {}

    struct Clipboard { Bytes cells; std::string text, html; PicturePtr picture; };
    virtual Clipboard readClipboard() { return clip_; }
    virtual void writeClipboard(const Clipboard& c) { clip_ = c; }
    virtual Err print(const std::shared_ptr<Area>&, const Bytes& pdf, const PrintSetup&, int pages, bool formulas) { (void)pdf; (void)pages; (void)formulas; return Err::unavailable; }
    virtual Err pageSetup(PrintSetup&) { return Err::unavailable; }
    virtual Err saveTemplate(const std::shared_ptr<Area>&, const Bytes&) { return Err::unavailable; }      // of a form's area
    virtual void redraw(const Area&) {}
    virtual Err fullScreen(const std::shared_ptr<Area>&) { return Err::unavailable; }
    virtual std::string windowTitle(const Area& a) { return a.title; }
    virtual void setWindowTitle(const Area&, const std::string&) {}
private:
    Clipboard clip_;
};

// Drawing. The render layer installs it; without it, pictures and printing are unavailable.
struct PageSpec {                                 // one sheet of paper
    std::vector<std::pair<Range, Point>> blocks;  // cells and where they go, points
    int number = 1, total = 1;
    double scale = 1;
};
class Renderer {
public:
    virtual ~Renderer() = default;
    virtual double textWidth(const std::string&, const Style&, const Document&) = 0;                       // one line, pixels at 100%
    virtual double textHeight(const std::string&, const Style&, const Document&, double width) = 0;        // width 0: no word wrap
    virtual Result<Bytes> picture(Area&, const Range&, std::int32_t format, double scale) = 0;             // pv pdf, png, jpeg, svg
    virtual Result<Bytes> print(Area&, bool formulas, int* pages) = 0;                                     // PDF, by the print settings
    virtual int pageCount(Area&) = 0;
    virtual std::vector<std::string> families() = 0;
};
void setRenderer(Renderer*);
Renderer* renderer();

struct CallResult { Err error = Err::ok; Arg result; std::vector<std::pair<int, Arg>> outputs; };
// The single entry point. args are 0-based, outputs carry the 0-based index. Records the error; never throws.
CallResult call(Host&, int selector, std::span<const Arg> args);
std::string errorMessage(Err);

// ---- used by the editor and the plugin. No lock may be held. -----------------------------------------------------------

using AreaPtr = std::shared_ptr<Area>;
// Gets what formulas and dynamic columns wait for from 4D. False: something is still missing.
bool settle(Host&, const AreaPtr&);
void refreshLinks(Host&, const AreaPtr&);         // variables, fields, arrays, records: read again
struct EventInfo { std::int32_t code = 0, modifiers = 0, column = 0, row = 0, key = 0; };
bool fire(Host&, const AreaPtr&, const EventInfo&);           // true: the method cancelled it
void reportError(Host&, const AreaPtr&, Err, const std::string& text = {});

// What the user does. Events are fired and undo steps made. Each returns an error to show.
Err userCommand(Host&, const AreaPtr&, std::int32_t command, std::int32_t modifiers);         // a menu or a button; ON COMMAND first
Err runCommand(Host&, const AreaPtr&, std::int32_t command, bool user = false);
Err goTo(Host&, const AreaPtr&, Pos, std::int32_t modifiers = 0, bool select = true);         // validates an entry first
Err changeSelection(Host&, const AreaPtr&, const Selection&, std::int32_t modifiers = 0);
Err validateEntry(Host&, const AreaPtr&);
void cancelEntry(const AreaPtr&);
bool beginEntry(Host&, const AreaPtr&, const std::u16string* replacing, bool bar);            // false: not allowed here
Err enterText(Host&, const AreaPtr&, Pos, const std::string&);
Err pressControl(Host&, const AreaPtr&, Pos, std::int32_t item = -1, const std::string* text = nullptr);      // button, check box, list item, combo text
Err applyProperties(Host&, const AreaPtr&, const std::vector<std::pair<std::int32_t, std::int32_t>>&);     // to the selection
Err applyBorders(Host&, const AreaPtr&, const BorderFrame&);
Err pasteSpecial(Host&, const AreaPtr&, int parts);
Err copyCells(Host&, const AreaPtr&, bool cut, int parts = partAll);
Err sortColumn(Host&, const AreaPtr&, std::int32_t column, std::int32_t order);
// A change by the user as one undo step. fn runs with the area locked.
Err editStep(Host&, const AreaPtr&, const char* label, const std::function<Err(Area&)>& fn);
Err clearCells(Host&, const AreaPtr&, int parts);
Err resizeLines(Host&, const AreaPtr&, bool rows, std::int32_t index, std::int32_t size);      // with index in it, the whole lines selected
struct DropPlan { std::int32_t action = 0; Pos at; double dx = 0, dy = 0; };                   // dx, dy: in the cell
bool mayDrag(const Area&);                        // the selection has a shape that pv drag allowed lists
bool mayDrop(Area& from, Area& to);               // both locked, or the same area
// Event drag. True: the method cancelled it.
bool startDrag(Host&, const AreaPtr&, Pos, double dx, double dy, std::int32_t modifiers);
// Event drop. A method on this event does the work itself; without one the cells are moved or copied.
Err drop(Host&, const AreaPtr& from, const AreaPtr& to, const DropPlan&, bool copy, std::int32_t modifiers);
Err dropCells(Host&, const AreaPtr& from, const AreaPtr& to, const DropPlan&, bool copy);
Pos findCell(Host&, const AreaPtr&, const Area::Find&, Pos from, bool after);                  // 0,0: none
Err replaceCell(Host&, const AreaPtr&, const Area::Find&, Pos);
bool takeBack(Host&, const AreaPtr&);              // the last step, in the sheet and outside it. False: a method has made another one
Err undoStep(Host&, const AreaPtr&, bool redo);
Err openFile(Host&, const AreaPtr&, const std::string& path, bool asTemplate, bool undoable = false);
Err saveFile(Host&, const AreaPtr&, const std::string& path, bool replace, std::int32_t format, const Range* part = nullptr);
std::vector<Range> clipped(const Area&, const std::vector<Range>&);                            // to the cells in use
Err loadBytes(Host&, const AreaPtr&, const Bytes&, const std::string& name, bool trusted, bool undoable = false);
Result<Bytes> exportBytes(Host&, const AreaPtr&, std::int32_t format, const Range* part);
Err printArea(Host&, const AreaPtr&, bool formulas);
Err autoSize(Host&, const AreaPtr&, bool rows, std::int32_t first, std::int32_t last);
Err addDynamicFields(Host&, const AreaPtr&, Dynamic, bool append);
Err importFields(Host&, const AreaPtr&, Pos, bool down, bool text, std::int32_t master, const std::vector<FieldRef>&);
struct Report { Pos at; std::int32_t master = 0; FieldRef breakField; std::vector<std::int32_t> operators; std::vector<FieldRef> fields; bool insert = false; std::int32_t detail = 1; std::string title; };
Err makeReport(Host&, const AreaPtr&, const Report&);

struct CommandState { bool known = false, enabled = false, checked = false; };
CommandState commandState(Host&, Area&, std::int32_t command);                 // the area must be locked
std::string commandName(const std::string& language, std::int32_t command);
const std::vector<std::int32_t>& allCommands();
bool isDialogCommand(std::int32_t);

std::int32_t indexToColor(std::int32_t index);    // 0 to 255, as the constants White to Black
std::int32_t colorToIndex(std::int32_t color);

}  // namespace pv
