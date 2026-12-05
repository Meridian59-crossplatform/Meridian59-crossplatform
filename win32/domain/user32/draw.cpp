/*
 * draw.cpp:  Rectangles on a DC: filled with a brush or system color (FillRect),
 *   framed, inverted, and the focus rectangle.
 */

#include "domain/gdi32/canvas.h"
#include "domain/gdi32/gdi.h"

#include <cstdint>

using namespace w32;

INT WINAPI FillRect(HDC hdc, const RECT *rect, HBRUSH brush)
{
   Canvas c(hdc);
   if (!c.ok || rect == nullptr)
      return 0;
   // A brush handle, or COLOR_* + 1 (a system color).
   GdiBrush sys;
   GdiBrush *b = GetGdiObjectAs<GdiBrush>(brush, OBJ_BRUSH);
   if (b == nullptr && (UINT_PTR) brush > 0 && (UINT_PTR) brush <= COLOR_MENUBAR + 1)
   {
      sys.color = GetSysColor((INT) (UINT_PTR) brush - 1);
      b = &sys;
   }
   RECT r = *rect;
   OffsetRect(&r, c.dc->origin.x, c.dc->origin.y);
   FillRectWith(c, r, b);
   return 1;
}

INT WINAPI FrameRect(HDC hdc, const RECT *rect, HBRUSH brush)
{
   if (rect == nullptr || IsRectEmpty(rect))
      return 0;
   RECT r = *rect;
   RECT sides[4] = {{r.left, r.top, r.right, r.top + 1},
                    {r.left, r.bottom - 1, r.right, r.bottom},
                    {r.left, r.top, r.left + 1, r.bottom},
                    {r.right - 1, r.top, r.right, r.bottom}};
   for (RECT &s : sides)
      FillRect(hdc, &s, brush);
   return 1;
}

BOOL WINAPI InvertRect(HDC hdc, const RECT *rect)
{
   Canvas c(hdc);
   if (!c.ok || rect == nullptr)
      return FALSE;
   RECT r = *rect;
   OffsetRect(&r, c.dc->origin.x, c.dc->origin.y);
   uint32_t mask = ColorMask(c.t);
   for (int y = r.top; y < r.bottom; y++)
      c.Span(y, r.left, r.right, [&](int x, int py) {
         WritePixel(c.t, x, py, (~ReadPixel(c.t, x, py) & mask) | (c.t.bpp == 32 ? 0xFF000000u : 0));
      });
   return TRUE;
}

BOOL WINAPI DrawFocusRect(HDC hdc, const RECT *rect)
{
   // Dotted XOR rectangle, every other pixel.
   Canvas c(hdc);
   if (!c.ok || rect == nullptr)
      return FALSE;
   RECT r = *rect;
   OffsetRect(&r, c.dc->origin.x, c.dc->origin.y);
   uint32_t mask = ColorMask(c.t);
   auto flip = [&](int x, int y) {
      c.Span(y, x, x + 1, [&](int px, int py) {
         WritePixel(c.t, px, py, (~ReadPixel(c.t, px, py) & mask) | (c.t.bpp == 32 ? 0xFF000000u : 0));
      });
   };
   for (int x = r.left; x < r.right; x += 2)
      flip(x, r.top), flip(x, r.bottom - 1);
   for (int y = r.top + 2; y < r.bottom - 1; y += 2)
      flip(r.left, y), flip(r.right - 1, y);
   return TRUE;
}
