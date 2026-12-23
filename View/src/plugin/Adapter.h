// 4D SDK boundary: lifecycle, marshalling, presentation. No spreadsheet semantics.
// From 4D Draw and 4D Chart, Copyright (c) 2026 Keisuke Miyako (MIT).
#pragma once
#include "../core/Format.h"
#include "../commands/Commands.h"
#include "../ui/Editor.h"
#include <string_view>

struct PluginBlock;                            // use 4DPluginAPI.h in the implementation

namespace pv::plugin {

void dispatch(std::int32_t selector, PluginBlock* params);   // selectors 2 and up
void areaEvent(PluginBlock* params);                         // selector 1
void start();
void useSystemFormats();                     // before the first command: separators and dates as the user has set them
Locale systemFormats();                      // HostMac, HostWin                                                   // on the main thread
void stop();
bool tracing();                                                 // PV_TRACE in the environment: events on stderr

struct DrawTarget {
    void* context = nullptr;                      // CGContextRef or HDC, valid in this event only
    Rect area;                                    // points in the port
    double portHeight = 0;
    bool printing = false;
};
double backingScale(const DrawTarget&);
void present(const DrawTarget&, const void* bgra, int width, int height, std::size_t rowBytes);
bool presentPdf(const DrawTarget&, const Bytes& pdf);           // vector printing; false: not on this platform
bool darkMode();
bool highContrast();
void setCursor(const std::string& name);                        // a name from Editor::cursor()
bool mouseButtonDown();
bool rightButtonDown();

class TextInputClient {                           // called by the platform input method
public:
    virtual ~TextInputClient() = default;
    virtual void insertText(std::u16string_view) = 0;
    virtual void setMarkedText(std::u16string_view, std::int32_t caret) = 0;
    virtual void unmarkText() = 0;
    virtual void key(ui::Key, std::uint32_t modifiers) = 0;
    virtual std::optional<Rect> caret() = 0;
    virtual bool editing() = 0;
    virtual void focusLost() = 0;
};
class TextInput {                                 // NSTextInputClient view, or IMM32 subclass
public:
    static std::unique_ptr<TextInput> create();
    virtual ~TextInput() = default;
    virtual bool begin(TextInputClient&, const Rect& areaInWindow) = 0;   // also moves an input that is active
    virtual void end() = 0;                       // restores the host window procedure or responder
    virtual bool active() const = 0;
    virtual bool ownsFocus() const = 0;
};

struct PrintJob {
    Bytes pdf;                                    // macOS: vector pages of the whole sheet
    std::function<Err(int page, double scale, Bytes& bgra, int& width, int& height)> raster;  // Windows
    int pages = 1, copies = 1;
    int duplex = 0;                               // 1 bound at the left, 2 at the top
    bool color = true;
    double pageWidth = 0, pageHeight = 0;         // the sheet, points
    std::string printer, outputPath, title = "4D View";
    bool dialog = false;
};
Err print(const PrintJob&);
bool runOnMainThread(const std::function<void()>&);   // never call while holding an area lock

Host::Clipboard readClipboard();                  // cells first; then text, HTML and a picture as they are there
void writeClipboard(const Host::Clipboard&);
std::string nativePath(const std::string& path);                 // a 4D system path as a file-system path

}  // namespace pv::plugin
