// Windows: presentation, appearance, clipboard, input method (IMM32) and printing (GDI).
// Presentation, printing and the window subclass come from 4D Chart, Copyright (c) 2026 Keisuke Miyako (MIT);
// see THIRD-PARTY-NOTICES/4D-Chart.txt. The clipboard comes from 4D Draw.
#include "Adapter.h"
#if defined(_WIN32)
#include "../codec/Codec.h"
#include "../render/Render.h"
#include <windows.h>
#include <commdlg.h>
#include <imm.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pv::plugin {

namespace {
std::wstring widen(const std::string& s) {
    int n = s.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(std::size_t(n), L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
std::string narrow(const std::wstring& w) {
    int n = w.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(std::size_t(n), '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
std::u16string_view view(const std::wstring& w) { return {reinterpret_cast<const char16_t*>(w.data()), w.size()}; }
// Premultiplied pixels over white paper: GDI ignores alpha, so transparent pixels would come out black.
void overWhite(Bytes& bgra) {
    for (std::size_t i = 0; i + 3 < bgra.size(); i += 4) {
        unsigned a = 255u - bgra[i + 3];
        for (std::size_t k = 0; k < 3; ++k) bgra[i + k] = std::uint8_t(std::min(255u, bgra[i + k] + a));
        bgra[i + 3] = 255;
    }
}
BITMAPINFO dib(int width, int height) {
    BITMAPINFO b{};
    b.bmiHeader.biSize = sizeof b.bmiHeader;
    b.bmiHeader.biWidth = width;
    b.bmiHeader.biHeight = -height;               // top down
    b.bmiHeader.biPlanes = 1;
    b.bmiHeader.biBitCount = 32;
    b.bmiHeader.biCompression = BI_RGB;
    return b;
}
}  // namespace

// ---- presentation ----------------------------------------------------------------------------------------------------

double backingScale(const DrawTarget& t) {
    HDC dc = static_cast<HDC>(t.context);
    if (!dc) return 1;
    POINT p[2] = {{0, 0}, {100, 100}};            // 4D scales with the DC's transform
    if (LPtoDP(dc, p, 2)) if (double s = (p[1].x - p[0].x) / 100.0; s >= 1 && s <= 4) return s;
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    return dpi > 0 ? dpi / 96.0 : 1;
}
void present(const DrawTarget& t, const void* pixels, int width, int height, std::size_t row) {
    HDC dc = static_cast<HDC>(t.context);
    if (!dc || width <= 0 || height <= 0) return;
    BITMAPINFO b = dib(int(row / 4), height);
    Bytes paper;
    if (t.printing) {
        paper.assign(static_cast<const std::uint8_t*>(pixels), static_cast<const std::uint8_t*>(pixels) + row * std::size_t(height));
        overWhite(paper);
        pixels = paper.data();
    }
    int saved = SaveDC(dc);
    if (t.printing) {                             // 4D's print DC is in device pixels, the area in points
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, 72, 72, nullptr);
        SetViewportExtEx(dc, GetDeviceCaps(dc, LOGPIXELSX), GetDeviceCaps(dc, LOGPIXELSY), nullptr);
    }
    SetStretchBltMode(dc, t.printing ? HALFTONE : COLORONCOLOR);
    if (t.printing) SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, int(t.area.x), int(t.area.y), int(t.area.width + 0.5), int(t.area.height + 0.5), 0, 0, width, height, pixels, &b, DIB_RGB_COLORS, SRCCOPY);
    RestoreDC(dc, saved);
}
bool presentPdf(const DrawTarget&, const Bytes&) { return false; }
bool darkMode() {
    DWORD v = 1, n = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS && v == 0;
}
bool highContrast() {
    HIGHCONTRASTW h{};
    h.cbSize = sizeof h;
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof h, &h, 0) && (h.dwFlags & HCF_HIGHCONTRASTON);
}
Locale systemFormats() {
    auto text = [](LCTYPE t) { wchar_t b[128]; int n = GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, t, b, 128); return n > 1 ? narrow({b, std::size_t(n - 1)}) : std::string(); };
    Locale l;
    l.decimal = text(LOCALE_SDECIMAL) == "," ? ',' : '.';
    l.thousands = text(LOCALE_STHOUSAND);
    if (std::string c = text(LOCALE_SCURRENCY); !c.empty()) l.currency = c;
    l.shortDate = text(LOCALE_SSHORTDATE);        // the letters d, M and y mean the same as on macOS
    if (std::string am = text(LOCALE_SAM); !am.empty()) l.am = am;
    if (std::string pm = text(LOCALE_SPM); !pm.empty()) l.pm = pm;
    return l;
}
bool rightButtonDown() { return GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_LBUTTON : VK_RBUTTON) & 0x8000; }
bool mouseButtonDown() { return GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000; }
void setCursor(const std::string& n) {
    LPWSTR id = n == "cross" ? IDC_CROSS : n == "ibeam" ? IDC_IBEAM : n == "move" ? IDC_SIZEALL : n == "rotate" ? IDC_HAND
              : n == "resize-ew" ? IDC_SIZEWE : n == "resize-ns" ? IDC_SIZENS : n == "resize-nwse" ? IDC_SIZENWSE : n == "resize-nesw" ? IDC_SIZENESW : IDC_ARROW;
    SetCursor(LoadCursorW(nullptr, id));
}
std::string nativePath(const std::string& path) { return path; }

// ---- clipboard ---------------------------------------------------------------------------------------------------------

namespace {
struct Clipboard {
    bool open;
    Clipboard() : open(OpenClipboard(nullptr)) {}
    ~Clipboard() { if (open) CloseClipboard(); }
    static Bytes data(UINT format) {
        HANDLE h = GetClipboardData(format);
        const void* p = h ? GlobalLock(h) : nullptr;
        if (!p) return {};
        auto* b = static_cast<const std::uint8_t*>(p);
        Bytes out(b, b + GlobalSize(h));
        GlobalUnlock(h);
        return out;
    }
    static bool put(UINT format, const void* d, std::size_t n) {
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
        if (!h) return false;
        if (void* p = GlobalLock(h)) { std::memcpy(p, d, n); GlobalUnlock(h); }
        if (SetClipboardData(format, h)) return true;
        GlobalFree(h);
        return false;
    }
};
UINT cellsFormat() { return RegisterClipboardFormatW(L"4D View cells"); }
UINT htmlFormat() { return RegisterClipboardFormatW(L"HTML Format"); }
UINT pngFormat() { return RegisterClipboardFormatW(L"PNG"); }
UINT svgFormat() { return RegisterClipboardFormatW(L"image/svg+xml"); }
// A device-independent bitmap, drawn by GDI into 32-bit pixels.
Bytes pngOfDib(const Bytes& d) {
    if (d.size() < sizeof(BITMAPINFOHEADER)) return {};
    auto* h = reinterpret_cast<const BITMAPINFOHEADER*>(d.data());
    int w = h->biWidth, y = std::abs(h->biHeight);
    if (w <= 0 || y <= 0 || double(w) * y > 100e6) return {};
    std::size_t colors = h->biBitCount <= 8 ? (h->biClrUsed ? h->biClrUsed : std::size_t(1) << h->biBitCount) : 0;
    std::size_t at = h->biSize + colors * sizeof(RGBQUAD) + (h->biSize == sizeof(BITMAPINFOHEADER) && h->biCompression == BI_BITFIELDS ? 12 : 0);
    if (at >= d.size()) return {};
    BITMAPINFO b = dib(w, y);
    void* pixels = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP m = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &pixels, nullptr, 0);
    Bytes out;
    if (m) {
        HGDIOBJ old = SelectObject(dc, m);
        StretchDIBits(dc, 0, 0, w, y, 0, 0, w, y, d.data() + at, reinterpret_cast<const BITMAPINFO*>(h), DIB_RGB_COLORS, SRCCOPY);
        GdiFlush();
        auto* p = static_cast<std::uint8_t*>(pixels);
        for (std::size_t i = 3; i < std::size_t(w) * std::size_t(y) * 4; i += 4) p[i] = 255;
        if (auto png = render::encodePixels(pixels, w, y, std::size_t(w) * 4, 1)) out = png.value;
        SelectObject(dc, old);
        DeleteObject(m);
    }
    DeleteDC(dc);
    return out;
}
}  // namespace

// The clipboard's HTML starts with a header that gives byte offsets.
std::string wrapHtml(const std::string& page) {
    const std::string before = "<html><body>\r\n<!--StartFragment-->", after = "<!--EndFragment-->\r\n</body></html>";
    char h[200];
    const char* form = "Version:0.9\r\nStartHTML:%010u\r\nEndHTML:%010u\r\nStartFragment:%010u\r\nEndFragment:%010u\r\n";
    unsigned n = unsigned(std::snprintf(h, sizeof h, form, 0u, 0u, 0u, 0u)), from = n + unsigned(before.size()), to = from + unsigned(page.size());
    std::snprintf(h, sizeof h, form, n, to + unsigned(after.size()), from, to);
    return h + before + page + after;
}
std::string unwrapHtml(const Bytes& b) {
    std::string s(b.begin(), b.end());
    s.resize(std::min(s.size(), s.find('\0')));
    auto offset = [&](const char* name) { std::size_t i = s.find(name); return i == std::string::npos ? 0ul : std::strtoul(s.c_str() + i + std::strlen(name), nullptr, 10); };
    std::size_t from = offset("StartFragment:"), to = offset("EndFragment:");
    return from && from < to && to <= s.size() ? s.substr(from, to - from) : std::string();
}

Host::Clipboard readClipboard() {
    Clipboard c;
    Host::Clipboard out;
    if (!c.open) return out;
    if (out.cells = c.data(cellsFormat()); out.cells.size() > 8) {                // GlobalSize may be larger than what was put there: the length is in front
        std::uint64_t n = 0;
        std::memcpy(&n, out.cells.data(), 8);
        out.cells.erase(out.cells.begin(), out.cells.begin() + 8);
        if (n <= out.cells.size()) out.cells.resize(std::size_t(n)); else out.cells.clear();
    } else out.cells.clear();
    Bytes t = c.data(CF_UNICODETEXT);
    std::wstring w(t.size() / 2, L'\0');
    std::memcpy(w.data(), t.data(), w.size() * 2);
    out.text = narrow(w.substr(0, w.find(L'\0')));
    out.html = unwrapHtml(c.data(htmlFormat()));
    if (!out.cells.empty()) return out;
    Bytes svg = c.data(svgFormat()), png = c.data(pngFormat());
    while (!svg.empty() && !svg.back()) svg.pop_back();                          // text formats end with a zero
    if (!png.empty()) out.picture = makePicture(png);
    if (!out.picture && !svg.empty()) out.picture = makePicture(svg);
    if (!out.picture) if (Bytes d = pngOfDib(c.data(CF_DIB)); !d.empty()) out.picture = makePicture(d);
    return out;
}
void writeClipboard(const Host::Clipboard& k) {
    Clipboard c;
    if (!c.open || !EmptyClipboard()) return;
    if (!k.cells.empty()) {
        std::uint64_t n = k.cells.size();
        Bytes b(8);
        std::memcpy(b.data(), &n, 8);
        b.insert(b.end(), k.cells.begin(), k.cells.end());
        c.put(cellsFormat(), b.data(), b.size());
    }
    if (!k.text.empty()) {
        std::wstring w;
        wchar_t last = 0;
        for (wchar_t x : widen(k.text)) { if (x == L'\r' || (x == L'\n' && last != L'\r')) w += L"\r\n"; else if (x != L'\n') w += x; last = x; }
        c.put(CF_UNICODETEXT, w.c_str(), (w.size() + 1) * 2);
    }
    if (!k.html.empty()) { std::string h = wrapHtml(k.html); c.put(htmlFormat(), h.c_str(), h.size() + 1); }
    if (!k.picture) return;
    if (k.picture->mime == "image/svg+xml") c.put(svgFormat(), k.picture->bytes.data(), k.picture->bytes.size());
    Bytes png = k.picture->mime == "image/png" ? k.picture->bytes : render::rasterize(*k.picture, 2);
    if (!png.empty()) c.put(pngFormat(), png.data(), png.size());
    render::Pixels p = render::pixels(png);                                       // for programs that know only bitmaps
    if (!p.width) return;
    overWhite(p.bgra);
    BITMAPINFO b = dib(p.width, p.height);
    b.bmiHeader.biHeight = p.height;                                              // bottom up, as every program expects
    std::size_t row = std::size_t(p.width) * 4;
    Bytes d(sizeof b.bmiHeader + p.bgra.size());
    std::memcpy(d.data(), &b.bmiHeader, sizeof b.bmiHeader);
    for (int y = 0; y < p.height; ++y) std::memcpy(d.data() + sizeof b.bmiHeader + std::size_t(p.height - 1 - y) * row, p.bgra.data() + std::size_t(y) * row, row);
    c.put(CF_DIB, d.data(), d.size());
}

// ---- printing ------------------------------------------------------------------------------------------------------------

namespace {
// The paper, copies, sides and colour: drivers merge it with their own settings.
DEVMODEW paperMode(const PrintJob& job, const std::wstring& printer) {
    DEVMODEW d{};
    d.dmSize = sizeof d;
    d.dmSpecVersion = DM_SPECVERSION;
    wcsncpy_s(d.dmDeviceName, printer.c_str(), _TRUNCATE);
    d.dmFields = DM_ORIENTATION | DM_COPIES | DM_COLOR;
    d.dmCopies = short(std::clamp(job.copies, 1, 9999));
    d.dmColor = job.color ? DMCOLOR_COLOR : DMCOLOR_MONOCHROME;
    if (job.duplex) { d.dmFields |= DM_DUPLEX; d.dmDuplex = job.duplex == 2 ? DMDUP_HORIZONTAL : DMDUP_VERTICAL; }
    d.dmOrientation = job.pageWidth > job.pageHeight ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT;
    double shorter = std::min(job.pageWidth, job.pageHeight), longer = std::max(job.pageWidth, job.pageHeight);
    static const struct { short code; double w, h; } known[] = {{DMPAPER_LETTER, 612, 792}, {DMPAPER_LEGAL, 612, 1008}, {DMPAPER_A4, 595.28, 841.89}, {DMPAPER_A3, 841.89, 1190.55}, {DMPAPER_A5, 419.53, 595.28}};
    for (const auto& k : known) if (std::fabs(k.w - shorter) < 2 && std::fabs(k.h - longer) < 2) { d.dmFields |= DM_PAPERSIZE; d.dmPaperSize = k.code; return d; }
    d.dmFields |= DM_PAPERSIZE | DM_PAPERWIDTH | DM_PAPERLENGTH;
    d.dmPaperSize = DMPAPER_USER;
    d.dmPaperWidth = short(shorter / 72 * 254 + 0.5);
    d.dmPaperLength = short(longer / 72 * 254 + 0.5);
    return d;
}
// winspool.drv is loaded at run time, so that the plugin imports only the usual system libraries.
std::wstring defaultPrinter() {
    HMODULE m = LoadLibraryW(L"winspool.drv");
    auto get = m ? reinterpret_cast<BOOL(WINAPI*)(LPWSTR, LPDWORD)>(GetProcAddress(m, "GetDefaultPrinterW")) : nullptr;
    DWORD n = 0;
    if (get) get(nullptr, &n);
    std::wstring s(n, L'\0');
    bool ok = n && get(s.data(), &n);
    if (m) FreeLibrary(m);
    return ok ? s.substr(0, s.find(L'\0')) : std::wstring();
}
HGLOBAL global(const void* d, std::size_t n) {
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (void* p = h ? GlobalLock(h) : nullptr) { std::memcpy(p, d, n); GlobalUnlock(h); }
    return h;
}
HGLOBAL deviceNames(const std::wstring& device) {
    std::wstring s(sizeof(DEVNAMES) / 2, L'\0');
    auto start = WORD(s.size());
    s += L'\0';                                   // driver
    s += device + L'\0';
    s += L'\0';                                   // output
    DEVNAMES n{start, WORD(start + 1), WORD(start + 2 + device.size()), 0};
    std::memcpy(s.data(), &n, sizeof n);
    return global(s.data(), s.size() * 2);
}
}  // namespace

Err print(const PrintJob& job) {
    std::wstring printer = job.printer.empty() ? defaultPrinter() : widen(job.printer), output = widen(job.outputPath), title = widen(job.title);
    DEVMODEW mode = paperMode(job, printer);
    HDC dc = nullptr;
    if (job.dialog && output.empty()) {           // a file destination already says where the output goes
        PRINTDLGW d{};
        d.lStructSize = sizeof d;
        d.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS | PD_USEDEVMODECOPIESANDCOLLATE;
        d.hwndOwner = GetActiveWindow();
        if (!printer.empty()) d.hDevNames = deviceNames(printer);
        d.hDevMode = global(&mode, sizeof mode);
        bool ok = PrintDlgW(&d);
        if (d.hDevMode) GlobalFree(d.hDevMode);
        if (d.hDevNames) GlobalFree(d.hDevNames);
        if (!ok) return CommDlgExtendedError() ? Err::unavailable : Err::cancelled;
        dc = d.hDC;
    } else if (!printer.empty()) dc = CreateDCW(L"WINSPOOL", printer.c_str(), nullptr, &mode);
    if (!dc) return Err::unavailable;
    DOCINFOW info{};
    info.cbSize = sizeof info;
    info.lpszDocName = title.c_str();
    info.lpszOutput = output.empty() ? nullptr : output.c_str();
    Err e = Err::unavailable;
    if (StartDocW(dc, &info) > 0) {
        double x = GetDeviceCaps(dc, LOGPIXELSX) / 72.0, y = GetDeviceCaps(dc, LOGPIXELSY) / 72.0;       // printer pixels per point
        // The sheet is the whole paper. On smaller paper, chosen in the dialog, it is reduced.
        double fit = std::min({1.0, (GetDeviceCaps(dc, PHYSICALWIDTH) + 2) / (job.pageWidth * x), (GetDeviceCaps(dc, PHYSICALHEIGHT) + 2) / (job.pageHeight * y)});
        e = Err::ok;
        for (int page = 0; page < job.pages && e == Err::ok; ++page) {
            Bytes b;
            int w = 0, h = 0;
            if (StartPage(dc) <= 0) { e = Err::unavailable; break; }
            double scale = std::min(x * fit, 600 / 72.0);                         // 600 dpi is enough
            if ((e = job.raster(page, scale, b, w, h)) != Err::ok) break;
            overWhite(b);
            BITMAPINFO bi = dib(w, h);
            int dw = int(w / scale * x * fit + 0.5), dh = int(h / scale * y * fit + 0.5);
            int left = -GetDeviceCaps(dc, PHYSICALOFFSETX), top = -GetDeviceCaps(dc, PHYSICALOFFSETY);      // 0,0 is the corner of the printable area
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, left, top, dw, dh, 0, 0, w, h, b.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
            if (EndPage(dc) <= 0) e = Err::unavailable;
        }
        if (e == Err::ok) EndDoc(dc); else AbortDoc(dc);
    } else if (GetLastError() == ERROR_CANCELLED) e = Err::cancelled;
    DeleteDC(dc);
    return e;
}

// ---- input method ----------------------------------------------------------------------------------------------------------
// The focused 4D window is subclassed while text is typed: the editor draws the composition, and the candidate
// window follows the caret. Other keys keep arriving through 4D's area events.

namespace {
struct Hook { TextInputClient* client = nullptr; HWND window = nullptr; WNDPROC previous = nullptr; Rect area; } hook;
struct Script { bool on = false; std::wstring composition, result; } script;     // PV_IME_TEST

double scaleOf(HWND w) { UINT d = GetDpiForWindow(w); return d ? d / 96.0 : 1; }
std::wstring composed(HIMC c, DWORD kind) {
    if (script.on) return kind == GCS_RESULTSTR ? script.result : script.composition;
    LONG n = c ? ImmGetCompositionStringW(c, kind, nullptr, 0) : 0;
    std::wstring s(std::size_t(std::max<LONG>(0, n)) / 2, L'\0');
    if (!s.empty()) ImmGetCompositionStringW(c, kind, s.data(), DWORD(n));
    return s;
}
void place(HWND w) {
    auto r = hook.client ? hook.client->caret() : std::nullopt;
    HIMC c = r ? ImmGetContext(w) : nullptr;
    if (!c) return;
    double k = scaleOf(w);
    POINT at{LONG((hook.area.x + r->x) * k), LONG((hook.area.y + r->y) * k)};
    COMPOSITIONFORM f{};
    f.dwStyle = CFS_POINT;
    f.ptCurrentPos = at;
    ImmSetCompositionWindow(c, &f);
    CANDIDATEFORM d{};
    d.dwStyle = CFS_EXCLUDE;
    d.ptCurrentPos = at;
    d.rcArea = {at.x, at.y, at.x + LONG(std::max(1.0, r->width) * k), at.y + LONG(r->height * k)};
    ImmSetCandidateWindow(c, &d);
    ImmReleaseContext(w, c);
}
void invalidate(HWND w) {
    double k = scaleOf(w);
    RECT r{LONG(hook.area.x * k), LONG(hook.area.y * k), LONG(hook.area.right() * k), LONG(hook.area.bottom() * k)};
    InvalidateRect(w, &r, FALSE);
}
LRESULT CALLBACK inputProc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (TextInputClient* client = hook.client; client && w == hook.window) switch (m) {
        case WM_IME_SETCONTEXT: b &= ~LPARAM(ISC_SHOWUICOMPOSITIONWINDOW); break;
        case WM_IME_STARTCOMPOSITION: place(w); return 0;
        case WM_IME_COMPOSITION: {
            HIMC c = script.on ? nullptr : ImmGetContext(w);
            if (b & GCS_RESULTSTR) { std::wstring s = composed(c, GCS_RESULTSTR); client->insertText(view(s)); }
            if (b & GCS_COMPSTR) {
                std::wstring s = composed(c, GCS_COMPSTR);
                LONG caret = (b & GCS_CURSORPOS) && c ? ImmGetCompositionStringW(c, GCS_CURSORPOS, nullptr, 0) : LONG(s.size());
                client->setMarkedText(view(s), std::int32_t(std::clamp<LONG>(caret, 0, LONG(s.size()))));
            }
            if (c) ImmReleaseContext(w, c);
            place(w);
            invalidate(w);
            return 0;
        }
        case WM_IME_ENDCOMPOSITION: client->unmarkText(); invalidate(w); return 0;
        default: break;
    }
    WNDPROC previous = w == hook.window ? hook.previous : nullptr;
    return previous ? CallWindowProcW(previous, w, m, a, b) : DefWindowProcW(w, m, a, b);
}

// PV_IME_TEST: key messages through 4D's loop, then the messages of a composition and its commit.
void CALLBACK testTick(HWND, UINT, UINT_PTR id, DWORD) {
    static int stage = 0;
    static const ULONGLONG start = GetTickCount64();
    ULONGLONG t = GetTickCount64() - start;
    HWND w = hook.window;
    auto compose = [&](const wchar_t* composition, const wchar_t* result, LPARAM flags) { script = {true, composition, result}; SendMessageW(w, WM_IME_COMPOSITION, 0, flags); script = {}; };
    if (!hook.client || !IsWindow(w)) { KillTimer(nullptr, id); return; }
    if (stage == 0 && t > 200) { for (wchar_t k : {L'A', L'B'}) { PostMessageW(w, WM_KEYDOWN, k, 1); PostMessageW(w, WM_KEYUP, k, LPARAM(0xC0000001)); } stage = 1; }
    else if (stage == 1 && t > 600) { SendMessageW(w, WM_IME_STARTCOMPOSITION, 0, 0); compose(L"\u306B\u307B\u3093", L"", GCS_COMPSTR | GCS_CURSORPOS); stage = 2; }
    else if (stage == 2 && t > 1200) {
        if (auto r = hook.client->caret(); r && tracing()) std::fprintf(stderr, "PV ime caret %.0f,%.0f %.0fx%.0f\n", r->x, r->y, r->width, r->height);
        compose(L"", L"\u65E5\u672C", GCS_RESULTSTR);
        SendMessageW(w, WM_IME_ENDCOMPOSITION, 0, 0);
        KillTimer(nullptr, id);
    }
}

class WinTextInput final : public TextInput {
public:
    ~WinTextInput() override { end(); }
    bool begin(TextInputClient& client, const Rect& area) override {
        if (hook.client == &client) { hook.area = area; return true; }
        if (hook.client) return false;            // another area is still typing
        HWND w = GetFocus();
        if (!w) return false;
        client_ = &client;
        if (w == hook.window && hook.previous) {  // still in the chain from an earlier session
            hook.client = &client;
            hook.area = area;
            return true;
        }
        hook = {&client, w, nullptr, area};
        hook.previous = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(inputProc)));
        if (!hook.previous) { hook = {}; client_ = nullptr; return false; }
        if (tracing()) std::fprintf(stderr, "PV text input begins %p\n", static_cast<void*>(w));
        static bool tested = false;
        if (std::getenv("PV_IME_TEST") && !std::exchange(tested, true)) SetTimer(nullptr, 0, 50, testTick);
        return true;
    }
    void end() override {
        if (!active()) return;
        client_ = nullptr;
        hook.client = nullptr;
        if (!IsWindow(hook.window)) { hook = {}; return; }
        if (HIMC c = ImmGetContext(hook.window)) { ImmNotifyIME(c, NI_COMPOSITIONSTR, CPS_CANCEL, 0); ImmReleaseContext(hook.window, c); }
        // When someone subclassed after us, stay in the chain and pass everything through.
        if (GetWindowLongPtrW(hook.window, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(inputProc)) {
            SetWindowLongPtrW(hook.window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(hook.previous));
            hook = {};
        }
        if (tracing()) std::fprintf(stderr, "PV text input ends\n");
    }
    bool active() const override { return client_ && hook.client == client_; }
    bool ownsFocus() const override { return false; }
private:
    TextInputClient* client_ = nullptr;
};
}  // namespace

std::unique_ptr<TextInput> TextInput::create() { return std::make_unique<WinTextInput>(); }

}  // namespace pv::plugin
#endif
