/*
 * canvas.h:  What the drawing functions share: a DC's target and clip for one
 *   operation (Canvas), pixels read and written in the target's own format,
 *   raster operations, brush fills and blits.
 */

#ifndef W32_DOMAIN_GDI32_CANVAS_H
#define W32_DOMAIN_GDI32_CANVAS_H

#include "domain/gdi32/gdi.h"

#include <algorithm>
#include <cstddef>

namespace w32 {

inline uint32_t ReadPixel(const RasterTarget &t, int x, int y)
{
   uint8_t *row = t.Row(y);
   switch (t.bpp)
   {
   case 32: return ((uint32_t *) row)[x];
   case 24:
   {
      const uint8_t *p = row + (ptrdiff_t) x * 3;
      return 0xFF000000u | (p[2] << 16) | (p[1] << 8) | p[0];
   }
   case 8:  return row[x];
   case 4:  return (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 0xF;
   case 1:  return (row[x >> 3] >> (7 - (x & 7))) & 1;
   default: break;
   }
   return 0;
}

inline void WritePixel(const RasterTarget &t, int x, int y, uint32_t v)
{
   uint8_t *row = t.Row(y);
   switch (t.bpp)
   {
   case 32: ((uint32_t *) row)[x] = v; break;
   case 24:
   {
      uint8_t *p = row + (ptrdiff_t) x * 3;
      p[0] = v & 0xFF;
      p[1] = (v >> 8) & 0xFF;
      p[2] = (v >> 16) & 0xFF;
      break;
   }
   case 8: row[x] = (uint8_t) v; break;
   case 4:
      row[x >> 1] = (uint8_t) ((x & 1) ? ((row[x >> 1] & 0xF0) | (v & 0xF))
                                       : ((row[x >> 1] & 0x0F) | ((v & 0xF) << 4)));
      break;
   case 1:
      if (v & 1)
         row[x >> 3] |= 0x80 >> (x & 7);
      else
         row[x >> 3] &= ~(0x80 >> (x & 7));
      break;
   default: break;
   }
}

// A pixel as RGB, whatever the target's format.
inline COLORREF PixelRgb(const RasterTarget &t, uint32_t v)
{
   if (t.bpp >= 24)
      return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
   if (t.colors && (int) v < t.num_colors)
      return RGB(t.colors[v].rgbRed, t.colors[v].rgbGreen, t.colors[v].rgbBlue);
   return v ? RGB(255, 255, 255) : 0;
}

// Combines a source pixel with the destination by a binary raster op (pen draws).
inline uint32_t Rop2(int rop, uint32_t src, uint32_t dst, uint32_t mask)
{
   switch (rop)
   {
   case R2_BLACK:      return 0 & mask;
   case R2_WHITE:      return mask;
   case R2_NOP:        return dst;
   case R2_NOT:        return ~dst & mask;
   case R2_XORPEN:     return (src ^ dst) & mask;
   case R2_NOTXORPEN:  return ~(src ^ dst) & mask;
   case R2_MERGEPEN:   return (src | dst) & mask;
   case R2_MASKPEN:    return (src & dst) & mask;
   case R2_NOTCOPYPEN: return ~src & mask;
   default:            return src;
   }
}

// A ternary raster operation (the ROP's index byte) on pattern, source and
// destination bits: bit (P << 2 | S << 1 | D) of the index is the result.
inline uint32_t Rop3(DWORD rop, uint32_t p, uint32_t s, uint32_t d)
{
   uint32_t index = (rop >> 16) & 0xFF, out = 0;
   for (int i = 0; i < 8; i++)
      if (index & (1u << i))
         out |= ((i & 4) ? p : ~p) & ((i & 2) ? s : ~s) & ((i & 1) ? d : ~d);
   return out;
}

inline uint32_t ColorMask(const RasterTarget &t)
{
   return t.bpp >= 24 ? 0x00FFFFFFu : t.bpp == 8 ? 0xFFu : t.bpp == 4 ? 0xFu : 1u;
}

// A target and the region to draw in, for one operation on a DC.
struct Canvas
{
   DC *dc = nullptr;
   RasterTarget t;
   Region clip;
   RECT drawn = {0, 0, 0, 0};       // union of what changed, target coordinates
   bool ok = false;

   explicit Canvas(HDC hdc)
   {
      dc = GetDCObject(hdc);
      if (dc == nullptr || dc->info_only || !GetTarget(dc, &t))
         return;
      clip = EffectiveClip(dc, t);
      ok = !clip.Empty();
   }

   ~Canvas()
   {
      if (ok && !IsRectEmpty(&drawn))
      {
         Region changed = clip;
         changed.Intersect(drawn);
         ShowTargetChanges(dc, changed);
      }
   }

   // Fills the span [x0, x1) of row y (target coordinates) through the clip.
   template <class F> void Span(int y, int x0, int x1, F pixel)
   {
      if (x0 >= x1)
         return;
      for (const RECT &r : clip.Rects())
      {
         if (y < r.top || y >= r.bottom)
            continue;
         int a = std::max(x0, (int) r.left), b = std::min(x1, (int) r.right);
         for (int x = a; x < b; x++)
            pixel(x, y);
         if (a < b)
         {
            RECT s = {a, y, b, y + 1};
            UnionRect(&drawn, &drawn, &s);
         }
      }
   }

   void Plot(int x, int y, uint32_t v, int rop)
   {
      Span(y, x, x + 1, [&](int px, int py) {
         WritePixel(
            t, px, py,
            rop == R2_COPYPEN ? v : Rop2(rop, v, ReadPixel(t, px, py), ColorMask(t)) | (t.bpp == 32 ? 0xFF000000u : 0));
      });
   }
};

// The brush's pixel at (x, y) (target coordinates), or false for a hollow brush.
bool BrushPixel(DC *dc, const RasterTarget &t, GdiBrush *b, int x, int y, uint32_t *v);
void FillRectWith(Canvas &c, const RECT &r, GdiBrush *b);
// Copies src (sx, sy, sw, sh) onto dst (dx, dy, dw, dh), target coordinates of both,
// scaling by nearest pixel, combining by rop.
void Blit(Canvas &dst, const RasterTarget &src, DC *src_dc, int dx, int dy, int dw, int dh, int sx, int sy, int sw,
          int sh, DWORD rop);

}  // namespace w32

#endif
