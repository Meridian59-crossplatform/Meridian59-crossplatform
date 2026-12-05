/*
 * font.cpp:  Fonts realized: Windows' raster fonts first, drawn from their own
 *   bitmaps, else the system's fonts through the host.
 */

#include "domain/gdi32/font.h"

#include "domain/gdi32/fontmap.h"
#include "domain/gdi32/rasterfont.h"
#include "domain/host/host.h"
#include "domain/text.h"

#include <map>
#include <utility>

namespace w32 {

class Font
{
public:
   const RasterFont *raster = nullptr;   // Windows' raster faces: their own bitmaps
   host::Font *system = nullptr;         // the others
   FontMetrics metrics;
   std::map<std::pair<uint32_t, uint32_t>, int> kerning;
};

namespace {

std::string Utf8(uint32_t codepoint)
{
   std::string s;
   AppendUtf8(s, codepoint);
   return s;
}

}  // namespace

Font *MakeFont(const LOGFONTA &lf)
{
   auto *f = new Font;
   if ((f->raster = OpenRasterFont(lf)) != nullptr)
   {
      RasterMetrics m = RasterFontMetrics(f->raster);
      f->metrics.height = m.height;
      f->metrics.ascent = m.ascent;
      f->metrics.descent = m.descent;
      f->metrics.internal_leading = m.internal_leading;
      f->metrics.external_leading = m.external_leading;
      f->metrics.average_width = m.average_width;
      f->metrics.max_width = m.max_width;
      f->metrics.weight = m.weight;
      f->metrics.italic = lf.lfItalic != 0;
      f->metrics.underline = lf.lfUnderline != 0;
      f->metrics.strike_out = lf.lfStrikeOut != 0;
      f->metrics.face = m.face;
      return f;
   }
   // Windows' face and, for its own faces, its metrics (domain/gdi32/fontmap.h): drawn by
   // the face's stand-in at the em they make.
   RealizedFont w = RealizeFont(lf);
   host::FontRequest request;
   request.face = AnsiToUtf8(w.known ? w.draw.c_str() : lf.lfFaceName);
   request.height = w.known ? -w.em : lf.lfHeight;
   request.weight = lf.lfWeight ? lf.lfWeight : FW_NORMAL;
   request.italic = lf.lfItalic != 0;
   request.fixed_pitch = (lf.lfPitchAndFamily & 0x3) == FIXED_PITCH;
   host::FontFacts facts;
   f->system = host::Get().MakeFont(request, &facts);
   SystemFontMetrics(facts, &f->metrics);
   f->metrics.weight = request.weight;
   if (w.known)
   {
      f->metrics.height = w.height;
      f->metrics.ascent = w.ascent;
      f->metrics.descent = w.descent;
      f->metrics.internal_leading = w.internal_leading;
      f->metrics.external_leading = w.external_leading;
      f->metrics.average_width = w.average_width;
      if (w.max_width)
         f->metrics.max_width = w.max_width;
      f->metrics.weight = w.weight;
   }
   f->metrics.italic = lf.lfItalic != 0;
   f->metrics.underline = lf.lfUnderline != 0;
   f->metrics.strike_out = lf.lfStrikeOut != 0;
   f->metrics.face = w.face;
   return f;
}

FontMetrics GetFontMetrics(Font *f)
{
   return f->metrics;
}

int TextWidth(Font *f, const std::string &utf8)
{
   if (utf8.empty())
      return 0;
   if (f->raster)
      return RasterTextWidth(f->raster, Utf8ToAnsi(utf8));
   return host::Get().TextWidth(f->system, utf8);
}

std::vector<int> CharEdges(Font *f, const std::string &utf8)
{
   if (utf8.empty())
      return {};
   if (!f->raster)
      return host::Get().CharEdges(f->system, utf8);
   // Each code point's trailing edge: the widths so far.
   std::vector<int> edges;
   int x = 0;
   for (size_t i = 0; i < utf8.size() && utf8[i];)
   {
      size_t start = i;
      NextCodepoint(utf8, i);
      std::string ansi = Utf8ToAnsi(utf8.substr(start, i - start));
      x += RasterTextWidth(f->raster, ansi.empty() ? "?" : ansi);
      edges.push_back(x);
   }
   return edges;
}

void CharWidths(Font *f, uint32_t codepoint, int *a, int *b, int *c)
{
   if (f->raster)
   {
      std::string ansi = Utf8ToAnsi(Utf8(codepoint));
      RasterCharWidths(f->raster, ansi.empty() ? '?' : (unsigned char) ansi[0], a, b, c);
      return;
   }
   host::Get().CharWidths(f->system, codepoint, a, b, c);
}

int Kerning(Font *f, uint32_t first, uint32_t second)
{
   if (f->raster)
      return 0;
   // What the pair's run is narrower or wider by than its characters' own.
   auto key = std::make_pair(first, second);
   if (auto it = f->kerning.find(key); it != f->kerning.end())
      return it->second;
   std::string a = Utf8(first), b = Utf8(second);
   int k = TextWidth(f, a + b) - TextWidth(f, a) - TextWidth(f, b);
   f->kerning[key] = k;
   return k;
}

std::vector<uint8_t> RenderText(Font *f, const std::string &utf8, int *width, int *height)
{
   if (f->raster)
      return RasterRender(f->raster, Utf8ToAnsi(utf8), width, height);
   return host::Get().RenderText(f->system, utf8, f->metrics.ascent, f->metrics.height, width, height);
}

}  // namespace w32
