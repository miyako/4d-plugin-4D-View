// Shared by the Skia files of render/ and ui/.
#pragma once
#include "Render.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkImage.h"

namespace pv::render {

struct CellPaint {
    double scale = 1;                             // device pixels per point
    bool dark = false, contrast = false;
    bool horizontal = false, vertical = false;    // grid
    bool references = false, pictures = true, values = true;
    bool screen = false;                          // borders never thinner than a device pixel
    Pos skip;                                     // the cell being edited
    Pos pressed;                                  // a control under the button
};
// Cells of the range; the canvas is in the document's pixels, cell A1 at 0,0. Clips to the range.
void paintCells(SkCanvas&, Area&, const Range&, const CellPaint&);
// Titles of rows or columns: 0,0 is the corner before the first one. selected gives 0, 1 or 2 (all of it).
void paintHeaders(SkCanvas&, Area&, bool rows, std::int32_t first, std::int32_t last, double thickness, const CellPaint&, const std::function<int(std::int32_t)>& selected = {});
void paintBorder(SkCanvas&, const Edge&, double x0, double y0, double x1, double y1, const CellPaint&);
bool paintPicture(SkCanvas&, const PicturePtr&, const Rect& box, std::int32_t mapping);
void paintText(SkCanvas&, const std::u16string&, const Look&, const Rect& box, Align, bool wrap);
sk_sp<SkFontMgr> fontManager();
sk_sp<SkImage> image(const PicturePtr&);          // cached; null for SVG and bad data
inline SkColor opaque(std::uint32_t rgb) { return 0xFF000000 | rgb; }
inline SkRect skRect(const Rect& r) { return SkRect::MakeXYWH(SkScalar(r.x), SkScalar(r.y), SkScalar(r.width), SkScalar(r.height)); }
Bytes withResolution(const Bytes& png, double pixelsPerPoint);

}  // namespace pv::render
