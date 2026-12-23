// Drawing without Skia types: text measurement, cells, pictures and pages. From 4D Draw, Copyright (c) 2026 Keisuke Miyako (MIT).
#pragma once
#include "commands/Commands.h"

namespace pv::render {

enum Face { bold = 1, italic = 2, underline = 4, outline = 8, shadow = 16, condensed = 32, extended = 64 };      // as prop::face
enum class Align : std::uint8_t { left, center, right };
struct Look { std::string font = "Arial"; double size = 12; std::int32_t face = 0; std::uint32_t color = 0; bool operator==(const Look&) const = default; };
struct Size { double width = 0, height = 0; };

// Text in one style. width 0: lines break only where the text says so. Offsets are UTF-16.
Size measure(const std::u16string&, const Look&, double width = 0);
std::int32_t hitText(const std::u16string&, const Look&, double width, Point, Align = Align::left);
Rect caretRect(const std::u16string&, const Look&, double width, std::int32_t at, Align = Align::left);
std::vector<Rect> selectionRects(const std::u16string&, const Look&, double width, std::int32_t from, std::int32_t to, Align = Align::left);
std::int32_t clusterStart(const std::u16string&, std::int32_t);        // i itself on a boundary
std::int32_t clusterEnd(const std::u16string&, std::int32_t);
std::vector<std::string> families();
bool installed(const std::string&);

inline constexpr std::uint32_t kDarkPage = 0x1E1E1E;
std::uint32_t adaptColor(std::uint32_t rgb);       // for the dark theme: lightness inverted
double contrastOf(std::uint32_t a, std::uint32_t b);   // 1 to 21, as WCAG
// A text color for the dark theme, on a fill (-1: the page). As readable as in the light theme, up to 4.5.
std::uint32_t adaptText(std::uint32_t rgb, std::int32_t fill);
Look lookOf(const Document&, const Style&);
Align alignOf(const Style&, const Value&);

struct Pixels { int width = 0, height = 0; Bytes bgra; };
Pixels pixels(const Bytes& picture);               // empty when it cannot be decoded
Result<Bytes> encodePixels(const void* bgra, int width, int height, std::size_t rowBytes, double scale);
Bytes rasterize(const Picture&, double scale);     // PNG

struct Page { std::vector<std::pair<Range, Rect>> blocks; Range body; };        // cells and where they go on the paper, points
struct Layout { double width = 612, height = 792, scale = 1; Rect frame; std::vector<Page> pages; };
Layout paginate(Area&);                            // by the print settings
Result<Bytes> pageImage(Area&, const Layout&, std::size_t page, double scale, int* width = nullptr, int* height = nullptr);       // BGRA, for the preview
Result<Bytes> sheetImage(Area&, bool formulas, int number, double scale, int* width, int* height);     // the same for the sheets that Renderer::print makes, from 0

void install();                                    // the renderer and the rasterizer; ICU data on Windows. Idempotent
bool setIcuData(const void*);

}  // namespace pv::render
