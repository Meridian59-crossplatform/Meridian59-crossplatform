/*
 * bitmap.cpp:  Bitmaps: compatible ones and DIB sections made, their color
 *   tables, and DIB bits transferred out of and into bitmaps (GetDIBits,
 *   SetDIBits) and onto a DC (StretchDIBits, SetDIBitsToDevice).
 */

#include "domain/gdi32/gdi.h"

#include "domain/gdi32/canvas.h"
#include "domain/gdi32/pixels.h"
#include "domain/gdi32/rle.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <cstddef>

namespace w32 {

namespace {

GdiBitmap *NewBitmap(int width, int height, int bpp, bool bottom_up)
{
   auto *b = new GdiBitmap;
   b->width = width;
   b->height = height;
   b->bpp = bpp;
   b->stride = ((width * bpp + 31) / 32) * 4;
   b->bottom_up = bottom_up;
   b->bits = new uint8_t[(size_t) b->stride * std::max(height, 1)]();
   return b;
}

void SetColorTable(GdiBitmap *b, const BITMAPINFO *bi, UINT usage, HDC hdc)
{
   if (b->bpp > 8)
      return;
   int n = bi->bmiHeader.biClrUsed ? bi->bmiHeader.biClrUsed : (1 << b->bpp);
   n = std::min(n, 1 << b->bpp);
   // The table has biClrUsed entries, as GetDIBColorTable reports them.
   b->colors.resize(n);
   if (usage == DIB_PAL_COLORS)
   {
      // Indices into the DC's palette.
      const WORD *indices = (const WORD *) bi->bmiColors;
      DC *dc = GetDCObject(hdc);
      GdiPalette *pal = dc ? GetGdiObjectAs<GdiPalette>(dc->palette, OBJ_PAL) : nullptr;
      for (int i = 0; i < n; i++)
         if (pal && indices[i] < pal->entries.size())
         {
            const PALETTEENTRY &e = pal->entries[indices[i]];
            b->colors[i] = {e.peBlue, e.peGreen, e.peRed, 0};
         }
      return;
   }
   for (int i = 0; i < n; i++)
      b->colors[i] = bi->bmiColors[i];
}

// --- Pixels of any target format, as RGB -------------------------------------------

COLORREF ReadRgb(const RasterTarget &t, int x, int y)
{
   const uint8_t *row = t.Row(y);
   uint32_t index;
   switch (t.bpp)
   {
   case 32:
   case 24:
   {
      const uint8_t *p = row + (ptrdiff_t) x * (t.bpp / 8);
      return RGB(p[2], p[1], p[0]);
   }
   case 16:
   {
      WORD v = ((const WORD *) row)[x];
      return RGB(((v >> 10) & 0x1F) * 255 / 31, ((v >> 5) & 0x1F) * 255 / 31, (v & 0x1F) * 255 / 31);
   }
   case 8:  index = row[x]; break;
   case 4:  index = (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 0xF; break;
   case 1:  index = (row[x >> 3] >> (7 - (x & 7))) & 1; break;
   default: return 0;
   }
   if (t.colors && (int) index < t.num_colors)
      return RGB(t.colors[index].rgbRed, t.colors[index].rgbGreen, t.colors[index].rgbBlue);
   return index ? RGB(255, 255, 255) : 0;
}

BYTE ReadAlpha(const RasterTarget &t, int x, int y)
{
   return t.bpp == 32 ? t.Row(y)[x * 4 + 3] : 0xFF;
}

// alpha: the 32-bit pixel's fourth byte.
void WriteRgb(const RasterTarget &t, int x, int y, COLORREF c, BYTE alpha = 0xFF)
{
   uint8_t *row = t.Row(y);
   switch (t.bpp)
   {
   case 32:
   case 24:
   {
      uint8_t *p = row + (ptrdiff_t) x * (t.bpp / 8);
      p[0] = GetBValue(c);
      p[1] = GetGValue(c);
      p[2] = GetRValue(c);
      if (t.bpp == 32)
         p[3] = alpha;
      return;
   }
   case 16:
      ((WORD *) row)[x] = (WORD) (((GetRValue(c) >> 3) << 10) | ((GetGValue(c) >> 3) << 5) | (GetBValue(c) >> 3));
      return;
   default: break;
   }
   uint32_t v = Nearest(t, c);
   switch (t.bpp)
   {
   case 8: row[x] = (uint8_t) v; break;
   case 4: row[x >> 1] = (uint8_t) ((x & 1) ? ((row[x >> 1] & 0xF0) | v) : ((row[x >> 1] & 0x0F) | (v << 4))); break;
   case 1:
      if (v)
         row[x >> 3] |= 0x80 >> (x & 7);
      else
         row[x >> 3] &= ~(0x80 >> (x & 7));
      break;
   default: break;
   }
}

RasterTarget BitmapTarget(GdiBitmap *b)
{
   return {b->bits,
           b->width,
           b->height,
           b->stride,
           b->bpp,
           b->bottom_up,
           b->colors.empty() ? nullptr : b->colors.data(),
           (int) b->colors.size()};
}

std::vector<RGBQUAD> DibColors(const BITMAPINFO *bi)
{
   std::vector<RGBQUAD> colors;
   int bpp = bi->bmiHeader.biBitCount;
   if (bpp <= 8)
   {
      int n = bi->bmiHeader.biClrUsed ? (int) bi->bmiHeader.biClrUsed : 1 << bpp;
      const RGBQUAD *table = (const RGBQUAD *) ((const BYTE *) bi + bi->bmiHeader.biSize);
      colors.assign(table, table + n);
   }
   return colors;
}

}  // namespace

}  // namespace w32

using namespace w32;

/************************************************************************/
// Bitmaps

HBITMAP WINAPI CreateDIBSection(HDC hdc, const BITMAPINFO *bi, UINT usage, void **bits, HANDLE section, DWORD offset)
{
   if (bi == nullptr || bi->bmiHeader.biWidth <= 0 || bi->bmiHeader.biHeight == 0 || section != nullptr)
      return nullptr;
   int bpp = bi->bmiHeader.biBitCount;
   if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)
      return nullptr;
   bool bottom_up = bi->bmiHeader.biHeight > 0;
   GdiBitmap *b = NewBitmap(bi->bmiHeader.biWidth, abs(bi->bmiHeader.biHeight), bpp, bottom_up);
   SetColorTable(b, bi, usage, hdc);
   if (bits)
      *bits = b->bits;
   (void) offset;
   return (HBITMAP) AddGdiObject(b);
}

HBITMAP WINAPI CreateCompatibleBitmap(HDC hdc, INT width, INT height)
{
   DC *dc = GetDCObject(hdc);
   // A memory DC's compatible bitmap has its selected bitmap's format (1 bpp for a
   // new DC, as Windows'); window and screen DCs give 32 bpp.
   int bpp = 32;
   GdiBitmap *sel = dc && dc->memory ? GetGdiObjectAs<GdiBitmap>(dc->bitmap, OBJ_BITMAP) : nullptr;
   if (sel)
      bpp = sel->bpp;
   GdiBitmap *b = NewBitmap(std::max(width, 1), std::max(height, 1), bpp, false);
   if (sel)
      b->colors = sel->colors;
   return (HBITMAP) AddGdiObject(b);
}

HBITMAP WINAPI CreateBitmap(INT width, INT height, UINT planes, UINT bpp, const void *bits)
{
   if (planes != 1 || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32))
      return nullptr;
   GdiBitmap *b = NewBitmap(std::max(width, 1), std::max(height, 1), bpp, false);
   if (bpp == 1)
      b->colors = {{0, 0, 0, 0}, {255, 255, 255, 0}};
   if (bits)
   {
      // CreateBitmap rows are WORD-aligned.
      int src_stride = ((width * bpp + 15) / 16) * 2;
      for (int y = 0; y < height; y++)
         memcpy(b->bits + (size_t) y * b->stride, (const uint8_t *) bits + (size_t) y * src_stride,
                std::min(src_stride, b->stride));
   }
   return (HBITMAP) AddGdiObject(b);
}

UINT WINAPI SetDIBColorTable(HDC hdc, UINT start, UINT count, const RGBQUAD *colors)
{
   DC *dc = GetDCObject(hdc);
   GdiBitmap *b = dc ? GetGdiObjectAs<GdiBitmap>(dc->bitmap, OBJ_BITMAP) : nullptr;
   if (b == nullptr || b->bpp > 8 || colors == nullptr)
      return 0;
   UINT n = 0;
   for (UINT i = start; i < start + count && i < b->colors.size(); i++, n++)
      b->colors[i] = colors[n];
   return n;
}

UINT WINAPI GetDIBColorTable(HDC hdc, UINT start, UINT count, RGBQUAD *colors)
{
   DC *dc = GetDCObject(hdc);
   GdiBitmap *b = dc ? GetGdiObjectAs<GdiBitmap>(dc->bitmap, OBJ_BITMAP) : nullptr;
   if (b == nullptr || b->bpp > 8 || colors == nullptr)
      return 0;
   UINT n = 0;
   for (UINT i = start; i < start + count && i < b->colors.size(); i++, n++)
      colors[n] = b->colors[i];
   return n;
}

/************************************************************************/
// DIB transfers

INT WINAPI GetDIBits(HDC hdc, HBITMAP hbitmap, UINT start, UINT lines, LPVOID bits, BITMAPINFO *bi, UINT usage)
{
   GdiBitmap *b = GetGdiObjectAs<GdiBitmap>(hbitmap, OBJ_BITMAP);
   if (b == nullptr || bi == nullptr)
      return 0;
   BITMAPINFOHEADER &h = bi->bmiHeader;
   if (bits == nullptr && h.biBitCount == 0)
   {
      // The bitmap's format.
      h.biWidth = b->width;
      h.biHeight = b->bottom_up ? b->height : -b->height;
      h.biPlanes = 1;
      h.biBitCount = (WORD) b->bpp;
      h.biCompression = BI_RGB;
      h.biSizeImage = (DWORD) (b->stride * b->height);
      return 1;
   }
   if (bits == nullptr)
      return (INT) lines;
   // Converts to the requested 24- or 32-bit layout (or copies same-format rows).
   int bpp = h.biBitCount;
   bool bottom_up = h.biHeight > 0;
   int stride = ((b->width * bpp + 31) / 32) * 4;
   RasterTarget src = {b->bits,
                       b->width,
                       b->height,
                       b->stride,
                       b->bpp,
                       b->bottom_up,
                       b->colors.empty() ? nullptr : b->colors.data(),
                       (int) b->colors.size()};
   if (bpp != 24 && bpp != 32 && bpp != b->bpp)
      return 0;
   if (bpp <= 8 && b->bpp == bpp && usage == DIB_RGB_COLORS)
      for (size_t i = 0; i < b->colors.size(); i++)
         bi->bmiColors[i] = b->colors[i];
   UINT done = 0;
   for (UINT n = 0; n < lines; n++)
   {
      // Scan line start + n, counted from the bottom for bottom-up requests.
      int line = (int) (start + n);
      if (line >= b->height)
         break;
      int y = bottom_up ? b->height - 1 - line : line;
      uint8_t *out = (uint8_t *) bits + (size_t) n * stride;
      if (bpp == b->bpp)
         memcpy(out, src.Row(y), std::min(stride, b->stride));
      else
         for (int x = 0; x < b->width; x++)
         {
            uint32_t v = Read(src, x, y);
            COLORREF c = Rgb(src, v);
            uint8_t a = b->bpp == 32 ? (uint8_t) (v >> 24) : 0;
            uint8_t *p = out + (ptrdiff_t) x * (bpp / 8);
            p[0] = GetBValue(c), p[1] = GetGValue(c), p[2] = GetRValue(c);
            if (bpp == 32)
               p[3] = a;
         }
      done++;
   }
   (void) hdc;
   return (INT) done;
}

INT WINAPI SetDIBits(HDC hdc, HBITMAP hbm, UINT start, UINT lines, const void *bits, const BITMAPINFO *bi, UINT usage)
{
   (void) hdc;
   GdiBitmap *b = GetGdiObjectAs<GdiBitmap>(hbm, OBJ_BITMAP);
   if (b == nullptr || bits == nullptr || bi == nullptr)
      return 0;
   const BITMAPINFOHEADER &h = bi->bmiHeader;
   if (h.biCompression == BI_RLE8 || h.biCompression == BI_RLE4)
   {
      std::vector<BYTE> info, pixels;
      if (!DecodeRleDib(bi, bits, &info, &pixels))
         return 0;
      return SetDIBits(hdc, hbm, start, lines, pixels.data(), (const BITMAPINFO *) info.data(), usage);
   }
   if (h.biCompression != BI_RGB && h.biCompression != BI_BITFIELDS)
      return 0;
   int bpp = h.biBitCount;
   if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32)
      return 0;
   std::vector<RGBQUAD> colors = usage == DIB_RGB_COLORS ? DibColors(bi) : std::vector<RGBQUAD>();
   if (usage != DIB_RGB_COLORS && bpp <= 8)
      colors.assign(1 << bpp, RGBQUAD{0, 0, 0, 0});
   int height = std::abs(h.biHeight);
   bool bottom_up = h.biHeight > 0;
   int stride = ((h.biWidth * bpp + 31) / 32) * 4;
   // The DIB's scan lines start .. start + lines (from the bottom when bottom-up).
   RasterTarget src = {(uint8_t *) bits,
                       (int) h.biWidth,
                       (int) lines,
                       stride,
                       bpp,
                       bottom_up,
                       colors.empty() ? nullptr : colors.data(),
                       (int) colors.size()};
   RasterTarget dst = BitmapTarget(b);
   bool raw = bpp == b->bpp && (bpp > 8 || b->colors.size() == colors.size()) &&
              (bpp > 8 || memcmp(b->colors.data(), colors.data(), colors.size() * sizeof(RGBQUAD)) == 0);
   int w = std::min<int>(h.biWidth, b->width);
   UINT done = 0;
   for (UINT i = 0; i < lines; i++)
   {
      UINT line = start + i;
      if ((int) line >= height)
         break;
      int y = bottom_up ? height - 1 - (int) line : (int) line;   // image row, top 0
      if (y < 0 || y >= b->height)
         continue;
      int sy = bottom_up ? (int) lines - 1 - (int) i : (int) i;   // row within src (top 0)
      if (raw)
         memcpy(dst.Row(y), src.Row(sy), (size_t) ((w * bpp + 7) / 8));
      else
         for (int x = 0; x < w; x++)
            WriteRgb(dst, x, y, ReadRgb(src, x, sy), ReadAlpha(src, x, sy));
      done++;
   }
   return (INT) done;
}

INT WINAPI StretchDIBits(HDC hdc, INT dx, INT dy, INT dw, INT dh, INT sx, INT sy, INT sw, INT sh, const void *bits,
                         const BITMAPINFO *bi, UINT usage, DWORD rop)
{
   if (bits == nullptr || bi == nullptr)
      return 0;
   if (bi->bmiHeader.biCompression == BI_RLE8 || bi->bmiHeader.biCompression == BI_RLE4)
   {
      std::vector<BYTE> info, pixels;
      if (!DecodeRleDib(bi, bits, &info, &pixels))
         return 0;
      return StretchDIBits(hdc, dx, dy, dw, dh, sx, sy, sw, sh, pixels.data(), (const BITMAPINFO *) info.data(), usage,
                           rop);
   }
   Canvas c(hdc);
   if (!c.ok)
      return 0;
   int bpp = bi->bmiHeader.biBitCount;
   int width = bi->bmiHeader.biWidth, height = abs(bi->bmiHeader.biHeight);
   std::vector<RGBQUAD> colors;
   if (bpp <= 8)
   {
      int n = bi->bmiHeader.biClrUsed ? bi->bmiHeader.biClrUsed : (1 << bpp);
      if (usage == DIB_PAL_COLORS)
      {
         GdiPalette *pal = GetGdiObjectAs<GdiPalette>(c.dc->palette, OBJ_PAL);
         for (int i = 0; i < n; i++)
         {
            WORD index = ((const WORD *) bi->bmiColors)[i];
            PALETTEENTRY e = (pal && index < pal->entries.size()) ? pal->entries[index] : PALETTEENTRY{};
            colors.push_back({e.peBlue, e.peGreen, e.peRed, 0});
         }
      }
      else
         colors.assign(bi->bmiColors, bi->bmiColors + n);
   }
   RasterTarget src = {(uint8_t *) bits,
                       width,
                       height,
                       ((width * bpp + 31) / 32) * 4,
                       bpp,
                       bi->bmiHeader.biHeight > 0,
                       colors.empty() ? nullptr : colors.data(),
                       (int) colors.size()};
   Blit(c, src, nullptr, dx + c.dc->origin.x, dy + c.dc->origin.y, dw, dh, sx, sy, sw, sh, rop);
   return dh;
}

INT WINAPI SetDIBitsToDevice(HDC hdc, INT dx, INT dy, DWORD width, DWORD height, INT sx, INT sy, UINT start, UINT lines,
                             const void *bits, const BITMAPINFO *bi, UINT usage)
{
   // Bottom-up DIBs number source rows from the bottom.
   INT dib_height = abs(bi->bmiHeader.biHeight);
   INT top = bi->bmiHeader.biHeight > 0 ? dib_height - sy - (INT) height : sy;
   (void) start;
   (void) lines;
   return StretchDIBits(hdc, dx, dy, width, height, sx, top, width, height, bits, bi, usage, SRCCOPY);
}
