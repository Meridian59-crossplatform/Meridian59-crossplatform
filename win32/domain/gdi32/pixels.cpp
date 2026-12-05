/*
 * pixels.cpp:  Single pixels of a raster target read, written and blended,
 *   whatever its format.
 */

#include "domain/gdi32/pixels.h"

#include <cstddef>

namespace w32 {

uint32_t Read(const RasterTarget &t, int x, int y)
{
   const uint8_t *row = t.Row(y);
   switch (t.bpp)
   {
   case 32: return ((const uint32_t *) row)[x];
   case 24:
   {
      const uint8_t *p = row + (ptrdiff_t) x * 3;
      return 0xFF000000u | (p[2] << 16) | (p[1] << 8) | p[0];
   }
   case 8:  return row[x];
   case 1:  return (row[x >> 3] >> (7 - (x & 7))) & 1;
   default: break;
   }
   return 0;
}

void Write(const RasterTarget &t, int x, int y, uint32_t v)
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
   case 1:
      if (v & 1)
         row[x >> 3] |= (uint8_t) (0x80 >> (x & 7));
      else
         row[x >> 3] &= (uint8_t) ~(0x80 >> (x & 7));
      break;
   default: break;
   }
}

// A pixel's RGB.
COLORREF Rgb(const RasterTarget &t, uint32_t v)
{
   if (t.bpp >= 24)
      return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
   if (t.colors && (int) v < t.num_colors)
      return RGB(t.colors[v].rgbRed, t.colors[v].rgbGreen, t.colors[v].rgbBlue);
   return t.bpp == 1 ? (v ? RGB(255, 255, 255) : 0) : 0;
}

// Blends straight-alpha color (r, g, b, a) over target pixel (x, y).
void Blend(const RasterTarget &t, int x, int y, int r, int g, int b, int a)
{
   if (a <= 0)
      return;
   if (a >= 255 || t.bpp <= 8)
   {
      if (t.bpp <= 8 && a < 128)
         return;
      Write(t, x, y, PixelValue(t, RGB(r, g, b)));
      return;
   }
   COLORREF d = Rgb(t, Read(t, x, y));
   int nr = (r * a + GetRValue(d) * (255 - a)) / 255, ng = (g * a + GetGValue(d) * (255 - a)) / 255,
       nb = (b * a + GetBValue(d) * (255 - a)) / 255;
   Write(t, x, y, PixelValue(t, RGB(nr, ng, nb)));
}

uint32_t Nearest(const RasterTarget &t, COLORREF c)
{
   int best = 0, best_d = 1 << 30;
   for (int i = 0; i < t.num_colors; i++)
   {
      int dr = t.colors[i].rgbRed - GetRValue(c), dg = t.colors[i].rgbGreen - GetGValue(c),
          db = t.colors[i].rgbBlue - GetBValue(c);
      int d = dr * dr + dg * dg + db * db;
      if (d < best_d)
         best_d = d, best = i;
   }
   if (t.num_colors == 0 && t.bpp == 1)
      return (GetRValue(c) + GetGValue(c) + GetBValue(c)) / 3 >= 128 ? 1 : 0;
   return (uint32_t) best;
}

}  // namespace w32
