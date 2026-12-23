// Interactive presentation of one area. What the user does goes through the commands layer; the editor
// owns no document state.
#pragma once
#include "commands/Commands.h"
#include <deque>

namespace pv::ui {

enum Modifier : std::uint32_t { command = 1, shift = 2, option = 4, control = 8 };      // command: Ctrl on Windows
enum class Key { none, backspace, del, left, right, up, down, home, end, pageUp, pageDown, enter, keypadEnter, escape, tab, function, edit };     // edit: F2

struct Input {
    enum class Type { mouseDown, mouseUp, mouseMove, wheel, magnify, smartZoom, text, key, marked, focusIn, focusOut } type;
    Point at{};                                   // area-local points
    double dx = 0, dy = 0;                        // wheel: points; magnify: dy is the factor
    int clicks = 1;
    bool right = false;
    std::uint32_t modifiers = 0;
    Key key = Key::none;
    std::u16string text{};                        // committed text, or the marked composition
    std::int32_t caretInMarked = 0;
};

struct EditorImpl;
class Editor {
public:
    explicit Editor(std::shared_ptr<Area>);
    ~Editor();
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    void setViewport(double width, double height, double scale);
    void setTheme(bool dark, bool contrast);
    void setLanguage(const std::string&);
    bool handle(const Input&);                    // false: the host must pass the event on. Then call run
    void run(Host&);                              // does what the input or a dialog asked for: after handle and after render; no lock may be held
    bool render(void* bgra, int width, int height, std::size_t rowBytes);
    bool wantsFrame() const;

    bool takesText() const;                       // keys go through the input method
    bool typing() const;                          // text goes to a cell or to a dialog's field
    bool usesKeyboard() const;                    // a dialog or a menu is open
    std::optional<Rect> caret() const;            // for the candidate window of the input method
    std::string cursor() const;                   // arrow, cross, ibeam, move, resize-ew, resize-ns
    std::string tooltip() const;
    Rect cellsRect() const;                       // where the cells are, area-local
    std::optional<Rect> cellRect(Pos) const;      // in the active pane; nothing when it is scrolled away

    bool dragging() const;                        // cells are on their way; the host may find another area under the pointer
    std::optional<DropPlan> dropAt(const std::shared_ptr<Area>& from, Point);     // from null: a 4D object. Shows where it would go
    void endDrop();
    bool dragCopies() const;
private:
    std::unique_ptr<EditorImpl> impl_;
};

}  // namespace pv::ui
