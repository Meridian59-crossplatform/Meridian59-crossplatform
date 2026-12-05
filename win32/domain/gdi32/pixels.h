/*
 * pixels.h:  Single pixels of a raster target read, written and blended, for the
 *   functions that work pixel by pixel on any format (GetDIBits, alpha blending,
 *   icons).
 */

#ifndef W32_DOMAIN_GDI32_PIXELS_H
#define W32_DOMAIN_GDI32_PIXELS_H

#include "domain/gdi32/gdi.h"

namespace w32 {

// The pixel at (x, y) as the target holds it: BGRA, or an index into its color
// table.
uint32_t Read(const RasterTarget &t, int x, int y);
void Write(const RasterTarget &t, int x, int y, uint32_t v);
// A pixel's RGB.
COLORREF Rgb(const RasterTarget &t, uint32_t v);
// Blends straight-alpha color (r, g, b, a) over target pixel (x, y).
void Blend(const RasterTarget &t, int x, int y, int r, int g, int b, int a);
// The index of the color nearest c in t's color table (1 bpp without a table:
// white is 1).
uint32_t Nearest(const RasterTarget &t, COLORREF c);

// Calls f(x, y) for each target pixel of the logical rect r that may be drawn,
// then shows the change.
template <class F> bool ForEachPixel(HDC hdc, const RECT &r, F f)
{
   DC *dc = GetDCObject(hdc);
   RasterTarget t;
   if (dc == nullptr || dc->info_only || !GetTarget(dc, &t))
      return false;
   RECT tr = r;
   OffsetRect(&tr, dc->origin.x, dc->origin.y);
   Region clip = EffectiveClip(dc, t);
   clip.Intersect(tr);
   for (const RECT &c : clip.Rects())
      for (int y = c.top; y < c.bottom; y++)
         for (int x = c.left; x < c.right; x++)
            f(t, x, y, x - tr.left, y - tr.top);
   ShowTargetChanges(dc, clip);
   return true;
}

}  // namespace w32

#endif
