/*
 * raster.cpp:  Drawing on raster targets: fills, lines, shapes, blits and alpha
 *   blending.  8-bit targets get palette indices (the nearest color in their
 *   table), 32-bit ones BGRA; only the pixels drawn are touched.
 */

#include "domain/gdi32/gdi.h"

#include "domain/gdi32/canvas.h"
#include "domain/gdi32/pixels.h"
#include "domain/host/host.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>

namespace w32 {

namespace {

GdiPen *Pen(DC *dc)
{
   return GetGdiObjectAs<GdiPen>(dc->pen, OBJ_PEN);
}

GdiBrush *Brush(DC *dc)
{
   return GetGdiObjectAs<GdiBrush>(dc->brush, OBJ_BRUSH);
}

// A line from a to b (target coordinates), the end point excluded as Windows does.
void DrawLine(Canvas &c, POINT a, POINT b)
{
   GdiPen *pen = Pen(c.dc);
   if (pen == nullptr || pen->style == PS_NULL)
      return;
   uint32_t v = PixelValue(c.t, ResolveColor(c.dc, pen->color));
   int w = std::max(1, pen->width);
   int dx = abs(b.x - a.x), dy = -abs(b.y - a.y);
   int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
   int err = dx + dy;
   int x = a.x, y = a.y, n = 0;
   static const int dot[] = {1, 1, 1, 1, 0, 0, 0, 0};   // PS_DOT, as Windows' 4-on 4-off
   while (x != b.x || y != b.y)
   {
      bool on = pen->style == PS_SOLID || pen->style == PS_INSIDEFRAME || (pen->style == PS_DOT && dot[n & 7]) ||
                (pen->style == PS_DASH && (n % 24) < 18) || (pen->style == PS_DASHDOT && (n % 24) < 12);
      if (on)
      {
         if (w == 1)
            c.Plot(x, y, v, c.dc->rop2);
         else
            for (int oy = -(w / 2); oy < w - w / 2; oy++)
               for (int ox = -(w / 2); ox < w - w / 2; ox++)
                  c.Plot(x + ox, y + oy, v, c.dc->rop2);
      }
      n++;
      int e2 = 2 * err;
      if (e2 >= dy)
         err += dy, x += sx;
      if (e2 <= dx)
         err += dx, y += sy;
   }
}

// Converts a DC's logical point to target coordinates.
POINT ToTarget(DC *dc, int x, int y)
{
   return {x + dc->origin.x, y + dc->origin.y};
}

// Fills a polygon (target coordinates) with the DC's brush, by scanlines.
void FillPolygon(Canvas &c, const std::vector<POINT> &pts, bool winding)
{
   GdiBrush *b = Brush(c.dc);
   if (b == nullptr || b->style == BS_NULL || pts.size() < 3)
      return;
   int top = pts[0].y, bottom = pts[0].y;
   for (const POINT &p : pts)
      top = std::min(top, (int) p.y), bottom = std::max(bottom, (int) p.y);
   std::vector<std::pair<int, int>> xs;   // crossing x, direction
   for (int y = top; y < bottom; y++)
   {
      xs.clear();
      double sy = y + 0.5;
      for (size_t i = 0; i < pts.size(); i++)
      {
         POINT p = pts[i], q = pts[(i + 1) % pts.size()];
         if ((p.y <= sy && q.y > sy) || (q.y <= sy && p.y > sy))
         {
            double x = p.x + (sy - p.y) * (q.x - p.x) / (double) (q.y - p.y);
            xs.push_back({(int) std::lround(x), q.y > p.y ? 1 : -1});
         }
      }
      std::sort(xs.begin(), xs.end());
      int wind = 0;
      for (size_t i = 0; i + 1 < xs.size(); i++)
      {
         wind += xs[i].second;
         bool inside = winding ? wind != 0 : (i % 2) == 0;
         if (inside)
         {
            RECT r = {xs[i].first, y, xs[i + 1].first, y + 1};
            FillRectWith(c, r, b);
         }
      }
   }
}

std::map<HDC, INT> &FillModes()
{
   static std::map<HDC, INT> modes;
   return modes;
}

}  // namespace

bool BrushPixel(DC *dc, const RasterTarget &t, GdiBrush *b, int x, int y, uint32_t *v)
{
   if (b == nullptr || b->style == BS_NULL)
      return false;
   if (b->style == BS_PATTERN)
   {
      GdiBitmap *p = GetGdiObjectAs<GdiBitmap>(b->pattern, OBJ_BITMAP);
      if (p == nullptr || p->width == 0 || p->height == 0)
         return false;
      RasterTarget pt = {p->bits,
                         p->width,
                         p->height,
                         p->stride,
                         p->bpp,
                         p->bottom_up,
                         p->colors.empty() ? nullptr : p->colors.data(),
                         (int) p->colors.size()};
      int px = ((x - dc->origin.x) % p->width + p->width) % p->width;
      int py = ((y - dc->origin.y) % p->height + p->height) % p->height;
      COLORREF c = (p->bpp == 1) ? (ReadPixel(pt, px, py) ? dc->bk_color : dc->text_color)
                                 : PixelRgb(pt, ReadPixel(pt, px, py));
      *v = PixelValue(t, ResolveColor(dc, c));
      return true;
   }
   if (b->style == BS_HATCHED)
   {
      int lx = x - dc->origin.x, ly = y - dc->origin.y;
      bool on = false;
      switch (b->hatch)
      {
      case HS_HORIZONTAL: on = (ly & 7) == 0; break;
      case HS_VERTICAL:   on = (lx & 7) == 0; break;
      case HS_FDIAGONAL:  on = ((lx - ly) & 7) == 0; break;
      case HS_BDIAGONAL:  on = ((lx + ly) & 7) == 0; break;
      case HS_CROSS:      on = (lx & 7) == 0 || (ly & 7) == 0; break;
      case HS_DIAGCROSS:  on = ((lx - ly) & 7) == 0 || ((lx + ly) & 7) == 0; break;
      default:            break;
      }
      if (!on && dc->bk_mode == TRANSPARENT)
         return false;
      *v = PixelValue(t, ResolveColor(dc, on ? b->color : dc->bk_color));
      return true;
   }
   COLORREF color = b->sys_color >= 0 ? GetSysColor(b->sys_color) : b->color;
   *v = PixelValue(t, ResolveColor(dc, color));
   return true;
}

void FillRectWith(Canvas &c, const RECT &r, GdiBrush *b)
{
   if (b == nullptr || b->style == BS_NULL)
      return;
   bool solid = b->style == BS_SOLID;
   uint32_t v = 0;
   if (solid && !BrushPixel(c.dc, c.t, b, 0, 0, &v))
      return;
   for (int y = r.top; y < r.bottom; y++)
      c.Span(y, r.left, r.right, [&](int x, int py) {
         uint32_t p = v;
         if (solid || BrushPixel(c.dc, c.t, b, x, py, &p))
            WritePixel(c.t, x, py, p);
      });
}

void ShowTargetChanges(DC *dc, const RECT &r)
{
   if (dc->hwnd)
      PresentWindowChanges(dc->hwnd, r);
}

void ShowTargetChanges(DC *dc, const Region &changed)
{
   for (const RECT &r : changed.Rects())
      ShowTargetChanges(dc, r);
}

}  // namespace w32

using namespace w32;

/************************************************************************/
// Fills and shapes

BOOL WINAPI PatBlt(HDC hdc, INT x, INT y, INT width, INT height, DWORD rop)
{
   Canvas c(hdc);
   if (!c.ok)
      return FALSE;
   RECT r = {x, y, x + width, y + height};
   if (width < 0)
      std::swap(r.left, r.right);
   if (height < 0)
      std::swap(r.top, r.bottom);
   OffsetRect(&r, c.dc->origin.x, c.dc->origin.y);
   uint32_t mask = ColorMask(c.t);
   uint32_t alpha = c.t.bpp == 32 ? 0xFF000000u : 0;
   for (int py = r.top; py < r.bottom; py++)
      c.Span(py, r.left, r.right, [&](int px, int yy) {
         uint32_t dst = ReadPixel(c.t, px, yy);
         uint32_t pat = 0;
         bool has_pattern = BrushPixel(c.dc, c.t, Brush(c.dc), px, yy, &pat);
         uint32_t out;
         switch (rop)
         {
         case BLACKNESS: out = PixelValue(c.t, 0); break;
         case WHITENESS: out = PixelValue(c.t, RGB(255, 255, 255)); break;
         case DSTINVERT: out = (~dst & mask) | alpha; break;
         case PATINVERT: out = has_pattern ? ((pat ^ dst) & mask) | alpha : dst; break;
         case PATCOPY:   out = has_pattern ? pat : dst; break;
         default:
            if (!has_pattern)   // a hollow brush draws nothing
               return;
            out = (Rop3(rop, pat, 0, dst) & mask) | alpha;
            break;
         }
         WritePixel(c.t, px, yy, out);
      });
   return TRUE;
}

BOOL WINAPI Rectangle(HDC hdc, INT left, INT top, INT right, INT bottom)
{
   Canvas c(hdc);
   if (!c.ok)
      return FALSE;
   POINT a = ToTarget(c.dc, left, top), b = ToTarget(c.dc, right, bottom);
   GdiPen *pen = Pen(c.dc);
   bool outline = pen && pen->style != PS_NULL;
   RECT inner = {a.x + (outline ? 1 : 0), a.y + (outline ? 1 : 0), b.x - (outline ? 1 : 0), b.y - (outline ? 1 : 0)};
   FillRectWith(c, inner, Brush(c.dc));
   if (outline)
   {
      DrawLine(c, {a.x, a.y}, {b.x - 1, a.y});
      DrawLine(c, {b.x - 1, a.y}, {b.x - 1, b.y - 1});
      DrawLine(c, {b.x - 1, b.y - 1}, {a.x, b.y - 1});
      DrawLine(c, {a.x, b.y - 1}, {a.x, a.y});
   }
   return TRUE;
}

BOOL WINAPI Ellipse(HDC hdc, INT left, INT top, INT right, INT bottom)
{
   Canvas c(hdc);
   if (!c.ok)
      return FALSE;
   POINT a = ToTarget(c.dc, left, top), b = ToTarget(c.dc, right, bottom);
   double cx = (a.x + b.x - 1) / 2.0, cy = (a.y + b.y - 1) / 2.0;
   double rx = (b.x - a.x - 1) / 2.0, ry = (b.y - a.y - 1) / 2.0;
   if (rx < 0 || ry < 0)
      return TRUE;
   GdiPen *pen = Pen(c.dc);
   bool outline = pen && pen->style != PS_NULL;
   uint32_t pv = outline ? PixelValue(c.t, ResolveColor(c.dc, pen->color)) : 0;
   GdiBrush *br = Brush(c.dc);
   for (int y = a.y; y < b.y; y++)
   {
      double dy = (y - cy) / (ry > 0 ? ry : 1);
      if (fabs(dy) > 1.0)
         continue;
      double half = rx * sqrt(std::max(0.0, 1.0 - dy * dy));
      int x0 = (int) std::lround(cx - half), x1 = (int) std::lround(cx + half);
      RECT span = {x0 + (outline ? 1 : 0), y, x1 + 1 - (outline ? 1 : 0), y + 1};
      FillRectWith(c, span, br);
      if (outline)
      {
         c.Plot(x0, y, pv, c.dc->rop2);
         c.Plot(x1, y, pv, c.dc->rop2);
      }
   }
   if (outline)
      // Close the top and bottom where the outline runs nearly horizontal.
      for (int x = a.x; x < b.x; x++)
      {
         double dx = (x - cx) / (rx > 0 ? rx : 1);
         if (fabs(dx) > 1.0)
            continue;
         double half = ry * sqrt(std::max(0.0, 1.0 - dx * dx));
         c.Plot(x, (int) std::lround(cy - half), pv, c.dc->rop2);
         c.Plot(x, (int) std::lround(cy + half), pv, c.dc->rop2);
      }
   return TRUE;
}

// The ellipse's sector from the start radial counterclockwise to the end one.
BOOL WINAPI Pie(HDC hdc, INT left, INT top, INT right, INT bottom, INT xstart, INT ystart, INT xend, INT yend)
{
   if (GetDCObject(hdc) == nullptr)
      return FALSE;
   double cx = (left + right) / 2.0, cy = (top + bottom) / 2.0;
   double rx = (right - left) / 2.0, ry = (bottom - top) / 2.0;
   if (rx <= 0 || ry <= 0)
      return TRUE;
   // Angles in the y-up sense GDI's counterclockwise uses.
   double a0 = atan2(-(ystart - cy), xstart - cx), a1 = atan2(-(yend - cy), xend - cx);
   if (a1 <= a0)
      a1 += 2 * M_PI;
   std::vector<POINT> pts;
   pts.push_back({(LONG) lround(cx), (LONG) lround(cy)});
   int steps = std::max(8, (int) ((a1 - a0) * std::max(rx, ry)));
   for (int i = 0; i <= steps; i++)
   {
      double a = a0 + (a1 - a0) * i / steps;
      pts.push_back({(LONG) lround(cx + rx * cos(a)), (LONG) lround(cy - ry * sin(a))});
   }
   return Polygon(hdc, pts.data(), (INT) pts.size());
}

BOOL WINAPI Polygon(HDC hdc, const POINT *points, INT count)
{
   Canvas c(hdc);
   if (!c.ok || points == nullptr || count < 2)
      return FALSE;
   std::vector<POINT> pts;
   pts.reserve(count);
   for (INT i = 0; i < count; i++)
      pts.push_back(ToTarget(c.dc, points[i].x, points[i].y));
   FillPolygon(c, pts, false);
   for (INT i = 0; i < count; i++)
      DrawLine(c, pts[i], pts[(i + 1) % count]);
   return TRUE;
}

BOOL WINAPI Polyline(HDC hdc, const POINT *points, INT count)
{
   Canvas c(hdc);
   if (!c.ok || points == nullptr)
      return FALSE;
   for (INT i = 0; i + 1 < count; i++)
      DrawLine(c, ToTarget(c.dc, points[i].x, points[i].y), ToTarget(c.dc, points[i + 1].x, points[i + 1].y));
   return TRUE;
}

BOOL WINAPI PolyPolyline(HDC hdc, const POINT *points, const DWORD *counts, DWORD polylines)
{
   for (DWORD i = 0; i < polylines; i++)
   {
      if (!Polyline(hdc, points, (INT) counts[i]))
         return FALSE;
      points += counts[i];
   }
   return TRUE;
}

INT WINAPI SetPolyFillMode(HDC hdc, INT mode)
{
   if (GetDCObject(hdc) == nullptr || (mode != ALTERNATE && mode != WINDING))
      return 0;
   auto it = FillModes().find(hdc);
   INT old = it == FillModes().end() ? ALTERNATE : it->second;
   FillModes()[hdc] = mode;
   return old;
}

INT WINAPI GetPolyFillMode(HDC hdc)
{
   if (GetDCObject(hdc) == nullptr)
      return 0;
   auto it = FillModes().find(hdc);
   return it == FillModes().end() ? ALTERNATE : it->second;
}

BOOL WINAPI MoveToEx(HDC hdc, INT x, INT y, POINT *old)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   if (old)
      *old = dc->pos;
   dc->pos = {x, y};
   return TRUE;
}

BOOL WINAPI LineTo(HDC hdc, INT x, INT y)
{
   Canvas c(hdc);
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   if (c.ok)
      DrawLine(c, ToTarget(dc, dc->pos.x, dc->pos.y), ToTarget(dc, x, y));
   dc->pos = {x, y};
   return TRUE;
}

COLORREF WINAPI SetPixel(HDC hdc, INT x, INT y, COLORREF color)
{
   Canvas c(hdc);
   if (!c.ok)
      return CLR_INVALID;
   POINT p = ToTarget(c.dc, x, y);
   COLORREF rgb = ResolveColor(c.dc, color);
   c.Plot(p.x, p.y, PixelValue(c.t, rgb), R2_COPYPEN);
   return rgb;
}

COLORREF WINAPI GetPixel(HDC hdc, INT x, INT y)
{
   DC *dc = GetDCObject(hdc);
   RasterTarget t;
   if (dc == nullptr || !GetTarget(dc, &t))
      return CLR_INVALID;
   POINT p = ToTarget(dc, x, y);
   if (p.x < 0 || p.y < 0 || p.x >= t.width || p.y >= t.height)
      return CLR_INVALID;
   return PixelRgb(t, ReadPixel(t, p.x, p.y));
}

/************************************************************************/
// Blits

namespace w32 {

void Blit(Canvas &dst, const RasterTarget &src, DC *src_dc, int dx, int dy, int dw, int dh, int sx, int sy, int sw,
          int sh, DWORD rop)
{
   if (dw == 0 || dh == 0 || sw == 0 || sh == 0)
      return;
   bool flip_x = (dw < 0) != (sw < 0), flip_y = (dh < 0) != (sh < 0);
   if (dw < 0)
      dx += dw, dw = -dw;
   if (dh < 0)
      dy += dh, dh = -dh;
   if (sw < 0)
      sx += sw, sw = -sw;
   if (sh < 0)
      sy += sh, sh = -sh;

   // Source pixel -> destination pixel: same format copies raw; 8-bit to 8-bit
   // with the same color table copies indices; otherwise through RGB.
   bool same = src.bpp == dst.t.bpp && ((src.bpp != 8 && src.bpp != 4) || (src.colors == dst.t.colors) ||
                                        (src.num_colors == dst.t.num_colors && src.colors && dst.t.colors &&
                                         memcmp(src.colors, dst.t.colors, src.num_colors * sizeof(RGBQUAD)) == 0));
   // 8-bit sources into 8-bit targets with different tables: map each source
   // index once.
   uint32_t map[256];
   bool use_map = !same && (src.bpp == 8 || src.bpp == 4) && (dst.t.bpp == 8 || dst.t.bpp == 4) && src.colors;
   if (use_map)
      for (int i = 0; i < 256; i++)
         map[i] = i < src.num_colors
                     ? PixelValue(dst.t, RGB(src.colors[i].rgbRed, src.colors[i].rgbGreen, src.colors[i].rgbBlue))
                     : 0;
   // Monochrome sources take the destination DC's text/background colors.
   uint32_t mono_fg = PixelValue(dst.t, ResolveColor(dst.dc, dst.dc->text_color));
   uint32_t mono_bg = PixelValue(dst.t, ResolveColor(dst.dc, dst.dc->bk_color));
   uint32_t mask = ColorMask(dst.t);
   uint32_t alpha = dst.t.bpp == 32 ? 0xFF000000u : 0;
   GdiBrush *pattern_brush = Brush(dst.dc);
   (void) src_dc;

   auto convert = [&](uint32_t s) -> uint32_t {
      if (same)
         return s;
      if (use_map)
         return map[s & 0xFF];
      if (src.bpp == 1)
         return s ? mono_bg : mono_fg;
      if (dst.t.bpp == 1)
      {
         // To monochrome: pixels matching the source DC's background become 1.
         COLORREF bk = src_dc ? ResolveColor(src_dc, src_dc->bk_color) : RGB(255, 255, 255);
         return PixelRgb(src, s) == bk ? 1 : 0;
      }
      return PixelValue(dst.t, PixelRgb(src, s));
   };

   for (int y = 0; y < dh; y++)
   {
      int syy = sy + (int) ((int64_t) (flip_y ? dh - 1 - y : y) * sh / dh);
      if (syy < 0 || syy >= src.height)
         continue;
      int ty = dy + y;
      dst.Span(ty, dx, dx + dw, [&](int tx, int yy) {
         int x = tx - dx;
         int sxx = sx + (int) ((int64_t) (flip_x ? dw - 1 - x : x) * sw / dw);
         if (sxx < 0 || sxx >= src.width)
            return;
         uint32_t s = convert(ReadPixel(src, sxx, syy));
         uint32_t out;
         switch (rop)
         {
         case SRCCOPY:     out = s; break;
         case SRCPAINT:    out = ((s | ReadPixel(dst.t, tx, yy)) & mask) | alpha; break;
         case SRCAND:      out = ((s & ReadPixel(dst.t, tx, yy)) & mask) | alpha; break;
         case SRCINVERT:   out = ((s ^ ReadPixel(dst.t, tx, yy)) & mask) | alpha; break;
         case NOTSRCCOPY:  out = (~s & mask) | alpha; break;
         case SRCERASE:    out = ((s & ~ReadPixel(dst.t, tx, yy)) & mask) | alpha; break;
         case NOTSRCERASE: out = (~(s | ReadPixel(dst.t, tx, yy)) & mask) | alpha; break;
         case MERGECOPY:
         {
            uint32_t p = 0;
            BrushPixel(dst.dc, dst.t, pattern_brush, tx, yy, &p);
            out = ((s & p) & mask) | alpha;
            break;
         }
         case MERGEPAINT: out = ((~s | ReadPixel(dst.t, tx, yy)) & mask) | alpha; break;
         case DSTINVERT:  out = (~ReadPixel(dst.t, tx, yy) & mask) | alpha; break;
         default:
         {
            uint32_t p = 0;
            BrushPixel(dst.dc, dst.t, pattern_brush, tx, yy, &p);
            out = (Rop3(rop, p, s, ReadPixel(dst.t, tx, yy)) & mask) | alpha;
            break;
         }
         }
         if (dst.t.bpp == 32)
            out |= 0xFF000000u;
         WritePixel(dst.t, tx, yy, out);
      });
   }
}

}  // namespace w32

BOOL WINAPI StretchBlt(HDC dest, INT dx, INT dy, INT dw, INT dh, HDC source, INT sx, INT sy, INT sw, INT sh, DWORD rop)
{
   Canvas c(dest);
   if (!c.ok)
      return GetDCObject(dest) != nullptr;
   // Raster ops without a source.
   if (rop == PATCOPY || rop == PATINVERT || rop == BLACKNESS || rop == WHITENESS || rop == DSTINVERT)
      return PatBlt(dest, dx, dy, dw, dh, rop);
   DC *sdc = GetDCObject(source);
   RasterTarget s;
   if (sdc == nullptr || !GetTarget(sdc, &s))
      return FALSE;
   Blit(c, s, sdc, dx + c.dc->origin.x, dy + c.dc->origin.y, dw, dh, sx + sdc->origin.x, sy + sdc->origin.y, sw, sh,
        rop);
   return TRUE;
}

BOOL WINAPI BitBlt(HDC dest, INT dx, INT dy, INT width, INT height, HDC source, INT sx, INT sy, DWORD rop)
{
   return StretchBlt(dest, dx, dy, width, height, source, sx, sy, width, height, rop);
}

BOOL WINAPI GdiAlphaBlend(HDC dest, int dx, int dy, int dw, int dh, HDC source, int sx, int sy, int sw, int sh,
                          BLENDFUNCTION blend)
{
   DC *sdc = GetDCObject(source);
   RasterTarget s;
   if (sdc == nullptr || !GetTarget(sdc, &s) || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0)
      return FALSE;
   sx += sdc->origin.x;
   sy += sdc->origin.y;
   bool per_pixel = (blend.AlphaFormat & AC_SRC_ALPHA) && s.bpp == 32;
   int constant = blend.SourceConstantAlpha;
   return ForEachPixel(dest, RECT{dx, dy, dx + dw, dy + dh}, [&](const RasterTarget &t, int x, int y, int lx, int ly) {
      int px = sx + lx * sw / dw, py = sy + ly * sh / dh;
      if (px < 0 || py < 0 || px >= s.width || py >= s.height)
         return;
      uint32_t v = Read(s, px, py);
      COLORREF c = Rgb(s, v);
      int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
      if (per_pixel)
      {
         // Premultiplied source: out = src * k + dst * (1 - srcA * k).
         int a = (int) (v >> 24) * constant / 255;
         if (a == 0 && r == 0 && g == 0 && b == 0)
            return;
         COLORREF d = Rgb(t, Read(t, x, y));
         int nr = std::min(255, r * constant / 255 + GetRValue(d) * (255 - a) / 255);
         int ng = std::min(255, g * constant / 255 + GetGValue(d) * (255 - a) / 255);
         int nb = std::min(255, b * constant / 255 + GetBValue(d) * (255 - a) / 255);
         Write(t, x, y, PixelValue(t, RGB(nr, ng, nb)));
      }
      else
         Blend(t, x, y, r, g, b, constant);
   });
}

/************************************************************************/
// Metafiles

BOOL WINAPI PlayEnhMetaFile(HDC, HENHMETAFILE, const RECT *)
{
   // There are no metafiles (SS_ENHMETAFILE statics draw nothing).
   return FALSE;
}
