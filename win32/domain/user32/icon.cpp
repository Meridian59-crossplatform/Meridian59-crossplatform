/*
 * icon.cpp:  Icons drawn (DrawIconEx), taken apart into and made from bitmaps
 *   (GetIconInfo, CreateIconIndirect), and copied (CopyIcon, CopyImage, which
 *   copies bitmaps too).
 */

#include "domain/user32/cursor.h"

#include "domain/gdi32/gdi.h"
#include "domain/gdi32/pixels.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

using namespace w32;

BOOL WINAPI DrawIconEx(HDC hdc, INT x, INT y, HICON icon, INT cx, INT cy, UINT step, HBRUSH background, UINT flags)
{
   (void) step;
   const CursorImage *c = GetCursorImage(icon);
   if (c == nullptr || GetDCObject(hdc) == nullptr)
      return FALSE;
   if (cx == 0)
      cx = (flags & DI_DEFAULTSIZE) ? kIconSize : c->width;
   if (cy == 0)
      cy = (flags & DI_DEFAULTSIZE) ? kIconSize : c->height;
   if (background)
   {
      RECT r = {x, y, x + cx, y + cy};
      FillRect(hdc, &r, background);
   }
   if (c->pixels.empty() || c->width <= 0 || c->height <= 0)
      return TRUE;   // a standard shape: nothing to draw
   bool mask_only = (flags & DI_NORMAL) == DI_MASK, image_only = (flags & DI_NORMAL) == DI_IMAGE;
   return ForEachPixel(hdc, RECT{x, y, x + cx, y + cy}, [&](const RasterTarget &t, int px, int py, int lx, int ly) {
      uint32_t p = c->pixels[(size_t) (ly * c->height / cy) * c->width + lx * c->width / cx];
      int a = (int) (p >> 24);
      if (mask_only)
      {
         if (a < 128)
            Write(t, px, py, PixelValue(t, RGB(0, 0, 0)));
         return;
      }
      if (image_only)
         a = 255;
      Blend(t, px, py, (p >> 16) & 0xFF, (p >> 8) & 0xFF, p & 0xFF, a);
   });
}

BOOL WINAPI DrawIcon(HDC hdc, INT x, INT y, HICON icon)
{
   return DrawIconEx(hdc, x, y, icon, 0, 0, 0, nullptr, DI_NORMAL | DI_DEFAULTSIZE);
}

BOOL WINAPI GetIconInfo(HICON icon, ICONINFO *info)
{
   const CursorImage *c = GetCursorImage(icon);
   if (c == nullptr || info == nullptr)
      return FALSE;
   int w = c->width ? c->width : kIconSize, h = c->height ? c->height : kIconSize;
   info->fIcon = c->hot_x == 0 && c->hot_y == 0;
   info->xHotspot = c->hot_x;
   info->yHotspot = c->hot_y;
   // The image (32 bpp with alpha) and the AND mask (1 where transparent).
   BITMAPINFO bi = {};
   bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
   bi.bmiHeader.biWidth = w;
   bi.bmiHeader.biHeight = -h;
   bi.bmiHeader.biPlanes = 1;
   bi.bmiHeader.biBitCount = 32;
   void *bits = nullptr;
   info->hbmColor = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
   info->hbmMask = CreateBitmap(w, h, 1, 1, nullptr);
   GdiBitmap *mask = GetGdiObjectAs<GdiBitmap>(info->hbmMask, OBJ_BITMAP);
   for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
      {
         uint32_t p = (int) c->pixels.size() == c->width * c->height && x < c->width && y < c->height
                         ? c->pixels[(size_t) y * c->width + x]
                         : 0;
         ((uint32_t *) bits)[(size_t) y * w + x] = p;
         if (mask && (p >> 24) < 128)
            mask->Row(y)[x >> 3] |= (uint8_t) (0x80 >> (x & 7));
      }
   return TRUE;
}

HICON WINAPI CreateIconIndirect(ICONINFO *info)
{
   if (info == nullptr || (info->hbmColor == nullptr && info->hbmMask == nullptr))
      return nullptr;
   GdiBitmap *color = GetGdiObjectAs<GdiBitmap>(info->hbmColor, OBJ_BITMAP);
   GdiBitmap *mask = GetGdiObjectAs<GdiBitmap>(info->hbmMask, OBJ_BITMAP);
   GdiBitmap *size = color ? color : mask;
   if (size == nullptr)
      return nullptr;
   auto *c = new CursorImage;
   c->width = size->width;
   // A monochrome icon without color: the mask's top half is AND, its bottom XOR.
   c->height = color ? size->height : size->height / 2;
   c->hot_x = info->fIcon ? c->width / 2 : (int) info->xHotspot;
   c->hot_y = info->fIcon ? c->height / 2 : (int) info->yHotspot;
   c->pixels.resize((size_t) c->width * c->height);
   RasterTarget ct = {}, mt = {};
   if (color)
      ct = {color->bits,
            color->width,
            color->height,
            color->stride,
            color->bpp,
            color->bottom_up,
            color->colors.empty() ? nullptr : color->colors.data(),
            (int) color->colors.size()};
   if (mask)
      mt = {mask->bits,
            mask->width,
            mask->height,
            mask->stride,
            mask->bpp,
            mask->bottom_up,
            mask->colors.empty() ? nullptr : mask->colors.data(),
            (int) mask->colors.size()};
   // 32-bit color with any alpha: per-pixel (premultiplied) alpha; else the mask's.
   bool alpha = false;
   if (color && color->bpp == 32)
      for (int y = 0; y < c->height && !alpha; y++)
         for (int x = 0; x < c->width && !alpha; x++)
            alpha = (Read(ct, x, y) >> 24) != 0;
   for (int y = 0; y < c->height; y++)
      for (int x = 0; x < c->width; x++)
      {
         bool transparent = mask && y < mask->height && x < mask->width && Read(mt, x, y) != 0;
         uint32_t argb;
         if (color)
         {
            uint32_t v = Read(ct, x, y);
            COLORREF rgb = Rgb(ct, v);
            int a = alpha ? (int) (v >> 24) : (transparent ? 0 : 255);
            int r = GetRValue(rgb), g = GetGValue(rgb), b = GetBValue(rgb);
            if (alpha && a)
               r = std::min(255, r * 255 / a), g = std::min(255, g * 255 / a), b = std::min(255, b * 255 / a);
            argb = ((uint32_t) a << 24) | (r << 16) | (g << 8) | b;
         }
         else
            argb = transparent ? 0 : (Read(mt, x, y + c->height) ? 0xFFFFFFFFu : 0xFF000000u);
         c->pixels[(size_t) y * c->width + x] = argb;
      }
   return (HICON) AddCursorImage(c);
}

HICON WINAPI CopyIcon(HICON icon)
{
   return GetCursorImage(icon) ? icon : nullptr;
}

HANDLE WINAPI CopyImage(HANDLE image, UINT type, INT cx, INT cy, UINT flags)
{
   if (type == IMAGE_ICON || type == IMAGE_CURSOR)
   {
      // Icons and cursors are shared images (DestroyIcon leaves them): the copy is
      // the same image.
      if (flags & LR_COPYDELETEORG)
         return image;
      return GetCursorImage(image) ? image : nullptr;
   }
   if (type != IMAGE_BITMAP)
      return nullptr;
   GdiBitmap *b = GetGdiObjectAs<GdiBitmap>(image, OBJ_BITMAP);
   if (b == nullptr)
      return nullptr;
   int w = cx ? cx : b->width, h = cy ? cy : b->height;
   HBITMAP copy;
   if (w == b->width && h == b->height)
   {
      copy = CreateBitmap(w, h, 1, b->bpp, nullptr);
      if (GdiBitmap *c = GetGdiObjectAs<GdiBitmap>(copy, OBJ_BITMAP))
      {
         c->colors = b->colors;
         for (int y = 0; y < h; y++)
            memcpy(c->Row(y), b->Row(y), std::min(c->stride, b->stride));
      }
   }
   else
   {
      // Scaled: through two memory DCs.
      HDC src = CreateCompatibleDC(nullptr), dst = CreateCompatibleDC(nullptr);
      copy = CreateBitmap(w, h, 1, b->bpp == 1 ? 1 : 32, nullptr);
      HGDIOBJ old_src = SelectObject(src, image), old_dst = SelectObject(dst, copy);
      StretchBlt(dst, 0, 0, w, h, src, 0, 0, b->width, b->height, SRCCOPY);
      SelectObject(src, old_src);
      SelectObject(dst, old_dst);
      DeleteDC(src);
      DeleteDC(dst);
   }
   if (flags & LR_COPYDELETEORG)
      DeleteObject(image);
   return copy;
}
