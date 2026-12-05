/*
 * text.cpp:  Text output and measurement.  Fonts (domain/gdi32/font.h) rasterize runs
 *   into coverage masks; they are composited here in the text color, onto 8-bit
 *   targets as the nearest palette color, opaque or not as the background mode.
 *   The Unicode functions draw and measure text as the code page has it, as the
 *   ANSI ones do.
 */

#include "domain/gdi32/fontmap.h"
#include "domain/gdi32/gdi.h"

#include "domain/host/host.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstddef>

namespace w32 {

namespace {

// One pixel of row (target t) to v, for the formats without blending.
void PutPixel(const RasterTarget &t, uint8_t *row, int x, uint32_t v)
{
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

// What the ANSI functions draw for s: its code page form, in UTF-8.
std::string Drawn(const WCHAR *s, int n)
{
   std::string a = WideToAnsi(s, n);
   return AnsiToUtf8(a.c_str(), (int) a.size());
}

// Draws utf8 with its top-left at (x, y) (target coordinates).
void DrawRun(DC *dc, const RasterTarget &t, const Region &clip, int x, int y, const std::string &utf8, RECT *drawn)
{
   int w = 0, h = 0;
   std::vector<uint8_t> mask = RenderText(FontOf(dc), utf8, &w, &h);
   if (w <= 0 || h <= 0)
      return;
   COLORREF fg = ResolveColor(dc, dc->text_color);
   uint32_t fg_pixel = PixelValue(t, fg);
   BYTE fr = GetRValue(fg), fgc = GetGValue(fg), fb = GetBValue(fg);
   for (const RECT &r : clip.Rects())
   {
      int x0 = std::max((int) r.left, x), x1 = std::min((int) r.right, x + w);
      int y0 = std::max((int) r.top, y), y1 = std::min((int) r.bottom, y + h);
      for (int py = y0; py < y1; py++)
      {
         uint8_t *row = t.Row(py);
         const uint8_t *m = &mask[(size_t) (py - y) * w];
         for (int px = x0; px < x1; px++)
         {
            int a = m[px - x];
            if (a == 0)
               continue;
            if (t.bpp == 32)
            {
               uint8_t *p = row + (ptrdiff_t) px * 4;
               // Blend in the text color by coverage.
               p[0] = (uint8_t) ((p[0] * (255 - a) + fb * a) / 255);
               p[1] = (uint8_t) ((p[1] * (255 - a) + fgc * a) / 255);
               p[2] = (uint8_t) ((p[2] * (255 - a) + fr * a) / 255);
               p[3] = 0xFF;
            }
            else if (t.bpp == 24)
            {
               uint8_t *p = row + (ptrdiff_t) px * 3;
               p[0] = (uint8_t) ((p[0] * (255 - a) + fb * a) / 255);
               p[1] = (uint8_t) ((p[1] * (255 - a) + fgc * a) / 255);
               p[2] = (uint8_t) ((p[2] * (255 - a) + fr * a) / 255);
            }
            else if (a >= 128)
            {
               // Palettized targets can't blend: text is solid where mostly covered.
               if (t.bpp == 8)
                  row[px] = (uint8_t) fg_pixel;
               else if (t.bpp == 1)
                  PutPixel(t, row, px, fg_pixel);
            }
         }
      }
      RECT d = {x0, y0, x1, y1};
      if (x0 < x1 && y0 < y1)
         UnionRect(drawn, drawn, &d);
   }
}

}  // namespace

Font *FontOf(DC *dc)
{
   GdiFont *f = GetGdiObjectAs<GdiFont>(dc->font, OBJ_FONT);
   if (f == nullptr)
      f = GetGdiObjectAs<GdiFont>(GetStockObject(SYSTEM_FONT), OBJ_FONT);
   if (f->font == nullptr)
      f->font = MakeFont(f->log);
   return f->font;
}

}  // namespace w32

using namespace w32;

BOOL WINAPI ExtTextOutA(HDC hdc, INT x, INT y, UINT options, const RECT *rect, LPCSTR text, UINT count, const INT *dx)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   RasterTarget t;
   bool target = !dc->info_only && GetTarget(dc, &t);
   if (dc->text_align & TA_UPDATECP)
      x = dc->pos.x, y = dc->pos.y;

   std::string utf8 = AnsiToUtf8(text ? text : "", text ? (int) count : 0);
   Font *font = FontOf(dc);
   FontMetrics fm = GetFontMetrics(font);
   int width;
   if (dx)
   {
      width = 0;
      for (UINT i = 0; i < count; i++)
         width += dx[i];
   }
   else
      width = TextWidth(font, utf8);

   // Alignment: the reference point is the text's left/center/right and
   // top/baseline/bottom.
   int left = x, top = y;
   switch (dc->text_align & (TA_LEFT | TA_RIGHT | TA_CENTER))
   {
   case TA_RIGHT:  left = x - width; break;
   case TA_CENTER: left = x - width / 2; break;
   default:        break;
   }
   switch (dc->text_align & (TA_TOP | TA_BOTTOM | TA_BASELINE))
   {
   case TA_BOTTOM:   top = y - fm.height; break;
   case TA_BASELINE: top = y - fm.ascent; break;
   default:          break;
   }
   if (dc->text_align & TA_UPDATECP)
      dc->pos.x = (dc->text_align & TA_RIGHT) ? left : left + width;

   if (!target)
      return TRUE;
   Region clip = EffectiveClip(dc, t);
   RECT drawn = {0, 0, 0, 0};
   int ox = dc->origin.x, oy = dc->origin.y;

   if (rect && (options & ETO_CLIPPED))
   {
      RECT r = *rect;
      OffsetRect(&r, ox, oy);
      clip.Intersect(r);
   }
   // The background: the rectangle (ETO_OPAQUE), else the text's cell when opaque.
   RECT bg = {0, 0, 0, 0};
   if (rect && (options & ETO_OPAQUE))
      bg = *rect;
   else if (dc->bk_mode == OPAQUE)
      bg = {left, top, left + width, top + fm.height};
   if (!IsRectEmpty(&bg))
   {
      OffsetRect(&bg, ox, oy);
      Region fill = clip;
      fill.Intersect(bg);
      uint32_t v = PixelValue(t, ResolveColor(dc, dc->bk_color));
      for (const RECT &r : fill.Rects())
         for (int py = r.top; py < r.bottom; py++)
            for (int px = r.left; px < r.right; px++)
               PutPixel(t, t.Row(py), px, v);
      UnionRect(&drawn, &drawn, &bg);
   }

   if (dx)
   {
      // Each character at its own advance.
      int px = left;
      for (UINT i = 0; i < count; i++)
      {
         DrawRun(dc, t, clip, px + ox, top + oy, AnsiToUtf8(text + i, 1), &drawn);
         px += dx[i];
      }
   }
   else
      DrawRun(dc, t, clip, left + ox, top + oy, utf8, &drawn);

   if (fm.underline || fm.strike_out)
   {
      uint32_t v = PixelValue(t, ResolveColor(dc, dc->text_color));
      int ly = top + oy + (fm.underline ? fm.ascent + 1 : fm.ascent * 2 / 3);
      RECT line = {left + ox, ly, left + ox + width, ly + 1};
      Region lr = clip;
      lr.Intersect(line);
      for (const RECT &r : lr.Rects())
         for (int px = r.left; px < r.right; px++)
            PutPixel(t, t.Row(r.top), px, v);
   }
   if (!IsRectEmpty(&drawn))
   {
      Region changed = clip;
      changed.Intersect(drawn);
      ShowTargetChanges(dc, changed);
   }
   return TRUE;
}

BOOL WINAPI ExtTextOutW(HDC hdc, INT x, INT y, UINT options, const RECT *rect, LPCWSTR text, UINT count, const INT *dx)
{
   if (GetDCObject(hdc) == nullptr)
      return FALSE;
   std::string a = (text && count) ? WideToAnsi(text, (int) count) : std::string();
   std::vector<INT> advances;
   if (dx && (options & ETO_PDY))
   {
      advances.reserve(count);
      for (UINT i = 0; i < count; i++)
         advances.push_back(dx[(size_t) i * 2]);
      dx = advances.data();
   }
   return ExtTextOutA(hdc, x, y, options & ~(ETO_PDY | ETO_GLYPH_INDEX), rect, a.c_str(), (UINT) a.size(),
                      a.size() == count ? dx : nullptr);
}

BOOL WINAPI TextOutA(HDC hdc, INT x, INT y, LPCSTR text, INT count)
{
   return ExtTextOutA(hdc, x, y, 0, nullptr, text, count < 0 ? 0 : count, nullptr);
}

BOOL WINAPI TextOutW(HDC hdc, INT x, INT y, LPCWSTR text, INT count)
{
   return ExtTextOutW(hdc, x, y, 0, nullptr, text, count < 0 ? 0 : (UINT) count, nullptr);
}

BOOL WINAPI GetTextExtentPoint32A(HDC hdc, LPCSTR text, INT count, SIZE *size)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || size == nullptr)
      return FALSE;
   Font *font = FontOf(dc);
   size->cx = TextWidth(font, AnsiToUtf8(text ? text : "", text ? count : 0));
   size->cy = GetFontMetrics(font).height;
   return TRUE;
}

BOOL WINAPI GetTextExtentPoint32W(HDC hdc, LPCWSTR text, INT count, SIZE *size)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || size == nullptr || count < 0)
      return FALSE;
   Font *font = FontOf(dc);
   size->cx = TextWidth(font, Drawn(text, text ? count : 0));
   size->cy = GetFontMetrics(font).height;
   return TRUE;
}

BOOL WINAPI GetTextExtentPointA(HDC hdc, LPCSTR text, INT count, SIZE *size)
{
   return GetTextExtentPoint32A(hdc, text, count, size);
}

BOOL WINAPI GetTextExtentPointW(HDC hdc, LPCWSTR text, INT count, SIZE *size)
{
   return GetTextExtentPoint32W(hdc, text, count, size);
}

BOOL WINAPI GetTextExtentExPointW(HDC hdc, LPCWSTR text, INT count, INT max_extent, INT *fit, INT *dx, SIZE *size)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || count < 0 || (count && text == nullptr))
      return FALSE;
   Font *font = FontOf(dc);
   std::vector<int> edges = CharEdges(font, Drawn(text, count));
   edges.resize(count, edges.empty() ? 0 : edges.back());
   if (dx)
      for (int i = 0; i < count; i++)
         dx[i] = edges[i];
   if (fit)
   {
      int n = 0;
      while (n < count && edges[n] <= max_extent)
         n++;
      *fit = n;
   }
   if (size)
   {
      size->cx = count ? edges.back() : 0;
      size->cy = GetFontMetrics(font).height;
   }
   return TRUE;
}

BOOL WINAPI GetTextExtentExPointA(HDC hdc, LPCSTR text, INT count, INT max_extent, INT *fit, INT *dx, SIZE *size)
{
   if (count < 0 || (count && text == nullptr))
      return FALSE;
   std::basic_string<WCHAR> w = AnsiToWide(text, count);
   return GetTextExtentExPointW(hdc, w.c_str(), (INT) w.size(), max_extent, fit, dx, size);
}

BOOL WINAPI GetTextMetricsA(HDC hdc, TEXTMETRICA *tm)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || tm == nullptr)
      return FALSE;
   FontMetrics fm = GetFontMetrics(FontOf(dc));
   memset(tm, 0, sizeof(*tm));
   tm->tmHeight = fm.height;
   tm->tmAscent = fm.ascent;
   tm->tmDescent = fm.descent;
   tm->tmInternalLeading = fm.internal_leading;
   tm->tmExternalLeading = fm.external_leading;
   tm->tmAveCharWidth = fm.average_width;
   tm->tmMaxCharWidth = fm.max_width;
   tm->tmWeight = fm.weight;
   tm->tmItalic = fm.italic;
   tm->tmUnderlined = fm.underline;
   tm->tmStruckOut = fm.strike_out;
   tm->tmFirstChar = 32;
   tm->tmLastChar = 255;
   tm->tmDefaultChar = '?';
   tm->tmBreakChar = ' ';
   tm->tmPitchAndFamily = TMPF_VECTOR | TMPF_TRUETYPE | TMPF_FIXED_PITCH;   // FIXED_PITCH set means variable
   tm->tmCharSet = ANSI_CHARSET;
   // A raster face's size (domain/gdi32/fontmap.h): no vector bits, its own pitch and
   // character set, and the emboldened's overhang.
   GdiFont *f = GetGdiObjectAs<GdiFont>(dc->font, OBJ_FONT);
   RealizedFont w = f ? RealizeFont(f->log) : RealizedFont{};
   if (!w.raster.empty())
   {
      bool fixed = w.raster == "Courier" || w.raster == "Fixedsys" || w.raster == "Terminal";
      tm->tmPitchAndFamily = fixed ? 0 : TMPF_FIXED_PITCH;
      if (w.raster == "Terminal")
         tm->tmCharSet = OEM_CHARSET;
   }
   tm->tmOverhang = w.overhang;
   return TRUE;
}

BOOL WINAPI GetTextMetricsW(HDC hdc, TEXTMETRICW *tm)
{
   TEXTMETRICA a;
   if (tm == nullptr || !GetTextMetricsA(hdc, &a))
      return FALSE;
   tm->tmHeight = a.tmHeight;
   tm->tmAscent = a.tmAscent;
   tm->tmDescent = a.tmDescent;
   tm->tmInternalLeading = a.tmInternalLeading;
   tm->tmExternalLeading = a.tmExternalLeading;
   tm->tmAveCharWidth = a.tmAveCharWidth;
   tm->tmMaxCharWidth = a.tmMaxCharWidth;
   tm->tmWeight = a.tmWeight;
   tm->tmOverhang = a.tmOverhang;
   tm->tmDigitizedAspectX = a.tmDigitizedAspectX;
   tm->tmDigitizedAspectY = a.tmDigitizedAspectY;
   tm->tmFirstChar = 0x20;
   tm->tmLastChar = 0xFFFC;
   tm->tmDefaultChar = 0x1F;
   tm->tmBreakChar = 0x20;
   tm->tmItalic = a.tmItalic;
   tm->tmUnderlined = a.tmUnderlined;
   tm->tmStruckOut = a.tmStruckOut;
   tm->tmPitchAndFamily = a.tmPitchAndFamily;
   tm->tmCharSet = a.tmCharSet;
   return TRUE;
}

INT WINAPI GetTextFaceA(HDC hdc, INT size, LPSTR name)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return 0;
   GdiFont *f = GetGdiObjectAs<GdiFont>(dc->font, OBJ_FONT);
   // The face realized, as Windows' (a missing one's substitute).
   std::string realized = f ? RealizeFont(f->log).face : "System";
   const char *face = realized.c_str();
   if (name == nullptr)
      return (INT) strlen(face) + 1;
   lstrcpynA(name, face, size);
   return (INT) strlen(name);
}

INT WINAPI GetTextFaceW(HDC hdc, INT size, LPWSTR name)
{
   char a[LF_FACESIZE];
   if (!GetTextFaceA(hdc, sizeof(a), a))
      return 0;
   std::basic_string<WCHAR> w = AnsiToWide(a);
   if (name == nullptr)
      return (INT) w.size() + 1;
   lstrcpynW(name, w.c_str(), size);
   return lstrlenW(name);
}

BOOL WINAPI GetCharABCWidthsA(HDC hdc, UINT first, UINT last, ABC *abc)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || abc == nullptr || last < first)
      return FALSE;
   Font *font = FontOf(dc);
   for (UINT ch = first; ch <= last; ch++)
   {
      char c = (char) ch;
      std::string u = AnsiToUtf8(&c, 1);
      // The code point of the Windows-1252 character.
      uint32_t cp = 0;
      unsigned char b0 = u.empty() ? 0 : (unsigned char) u[0];
      if (b0 < 0x80)
         cp = b0;
      else if ((b0 & 0xE0) == 0xC0 && u.size() >= 2)
         cp = ((b0 & 0x1F) << 6) | (u[1] & 0x3F);
      else if ((b0 & 0xF0) == 0xE0 && u.size() >= 3)
         cp = ((b0 & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
      int a, b, cc;
      CharWidths(font, cp, &a, &b, &cc);
      abc[ch - first] = {a, (UINT) std::max(b, 0), cc};
   }
   return TRUE;
}

BOOL WINAPI GetCharABCWidthsW(HDC hdc, UINT first, UINT last, ABC *abc)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || abc == nullptr || last < first)
      return FALSE;
   Font *font = FontOf(dc);
   for (UINT ch = first; ch <= last; ch++)
   {
      int a, b, c;
      CharWidths(font, ch, &a, &b, &c);
      abc[ch - first] = {a, (UINT) std::max(b, 0), c};
   }
   return TRUE;
}

BOOL WINAPI GetCharWidth32A(HDC hdc, UINT first, UINT last, INT *widths)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || widths == nullptr || last < first)
      return FALSE;
   Font *font = FontOf(dc);
   for (UINT ch = first; ch <= last; ch++)
   {
      char c = (char) ch;
      widths[ch - first] = TextWidth(font, AnsiToUtf8(&c, 1));
   }
   return TRUE;
}

BOOL WINAPI GetCharWidth32W(HDC hdc, UINT first, UINT last, INT *widths)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || widths == nullptr || last < first)
      return FALSE;
   Font *font = FontOf(dc);
   for (UINT ch = first; ch <= last; ch++)
   {
      WCHAR c = (WCHAR) ch;
      widths[ch - first] = TextWidth(font, Drawn(&c, 1));
   }
   return TRUE;
}

BOOL WINAPI GetCharWidthW(HDC hdc, UINT first, UINT last, INT *widths)
{
   return GetCharWidth32W(hdc, first, last, widths);
}

BOOL WINAPI GetCharWidthA(HDC hdc, UINT first, UINT last, INT *widths)
{
   return GetCharWidth32A(hdc, first, last, widths);
}

DWORD WINAPI GetKerningPairsA(HDC hdc, DWORD count, KERNINGPAIR *pairs)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return 0;
   // The printable Windows-1252 characters' pairs that kern.  Computed once per
   // font: the client asks twice (count, then the pairs).
   Font *font = FontOf(dc);
   static Font *cached_font = nullptr;
   static std::vector<KERNINGPAIR> cached;
   if (cached_font != font)
   {
      cached.clear();
      cached_font = font;
      for (int a = 32; a < 127; a++)
         for (int b = 32; b < 127; b++)
            if (int k = Kerning(font, (uint32_t) a, (uint32_t) b))
               cached.push_back({(WORD) a, (WORD) b, k});
   }
   if (pairs == nullptr)
      return (DWORD) cached.size();
   DWORD n = std::min<DWORD>(count, (DWORD) cached.size());
   std::copy(cached.begin(), cached.begin() + n, pairs);
   return n;
}

LONG WINAPI GdiGetCharDimensions(HDC hdc, TEXTMETRICW *tm, LONG *height)
{
   // As Windows: the average width of the alphabet, rounded.
   static const WCHAR alphabet[] = u"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
   SIZE size;
   if (tm && !GetTextMetricsW(hdc, tm))
      return 0;
   if (!GetTextExtentPointW(hdc, alphabet, 52, &size))
      return 0;
   if (height)
      *height = size.cy;
   return (size.cx / 26 + 1) / 2;
}

UINT WINAPI GetTextCharsetInfo(HDC hdc, FONTSIGNATURE *fs, DWORD)
{
   if (fs)
   {
      memset(fs, 0, sizeof(*fs));
      fs->fsCsb[0] = FS_LATIN1;
   }
   return GetDCObject(hdc) ? ANSI_CHARSET : DEFAULT_CHARSET;
}

UINT WINAPI GetTextCharset(HDC hdc)
{
   return GetTextCharsetInfo(hdc, nullptr, 0);
}

DWORD WINAPI GdiGetCodePage(HDC)
{
   return 1252;
}

// gdi32's undocumented export (Wine's edit.c asks for CJK fonts only).
extern "C" W32_EXPORT BOOL WINAPI GetCharWidthInfo(HDC, void *)
{
   return FALSE;
}
