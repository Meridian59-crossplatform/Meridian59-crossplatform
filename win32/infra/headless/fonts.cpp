/*
 * fonts.cpp:  No system fonts.  No face is installed, so GDI's font mapper
 *   substitutes as Windows does for a missing face, and the domain's own raster
 *   fonts draw themselves.  What still reaches the host draws with the one font
 *   there is here, the kind a system falls back to for characters no font has:
 *   every character a box, half an em wide, with metrics in Arial's proportions.
 *   Text has a place and a size, and can't be read.
 */

#include "infra/headless/headless_host.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace w32::headless {

namespace {

// The one font, at a size.  Goes under the port's Font by a cast, as windows
// do under its Top (headless_host.h).
class BoxFont
{
public:
   int em = 0;
   int ascent = 0, descent = 0;
   int advance = 0;                // every character's
   int stroke = 1;                 // the box's line width
};

const BoxFont *Of(Font *font)
{
   return reinterpret_cast<const BoxFont *>(font);
}

// Arial's, in ems.
const double kAscent = 0.905, kDescent = 0.212, kCapHeight = 0.716;

// The code points of utf8; a byte that starts no sequence counts as one.
std::vector<uint32_t> Codepoints(const std::string &utf8)
{
   std::vector<uint32_t> out;
   for (size_t i = 0; i < utf8.size();)
   {
      unsigned char c = (unsigned char) utf8[i];
      int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
      uint32_t cp = more == 3 ? c & 0x07 : more == 2 ? c & 0x0F : more == 1 ? c & 0x1F : c;
      i++;
      for (; more > 0 && i < utf8.size() && ((unsigned char) utf8[i] & 0xC0) == 0x80; more--, i++)
         cp = (cp << 6) | ((unsigned char) utf8[i] & 0x3F);
      out.push_back(cp);
   }
   return out;
}

// Control characters take no room; the rest are all as wide.
int Advance(const BoxFont *font, uint32_t codepoint)
{
   return codepoint < 0x20 ? 0 : font->advance;
}

bool Blank(uint32_t codepoint)
{
   return codepoint <= 0x20 || codepoint == 0xA0;
}

}  // namespace

bool HeadlessHost::FaceInstalled(const std::string &)
{
   return false;
}

Font *HeadlessHost::MakeFont(const host::FontRequest &request, host::FontFacts *facts)
{
   auto *font = new BoxFont;
   // Negative: the em; positive: the cell, ascent plus descent; none: 12 points.
   if (request.height < 0)
      font->em = -request.height;
   else if (request.height > 0)
      font->em = std::max(1, (int) std::lround(request.height / (kAscent + kDescent)));
   else
      font->em = 16;
   font->ascent = std::max(1, (int) std::lround(font->em * kAscent));
   font->descent = (int) std::lround(font->em * kDescent);
   if (request.height > 0)
      font->descent = std::max(0, request.height - font->ascent);
   font->advance = std::max(1, (font->em + 1) / 2);
   font->stroke = request.weight >= 600 && font->advance >= 6 ? 2 : 1;
   // Its tables say what it is, in units that are its pixels.
   facts->em = font->em;
   facts->tables = true;
   facts->units_per_em = font->em;
   facts->win_ascent = facts->ascender = font->ascent;
   facts->win_descent = font->descent;
   facts->descender = -font->descent;
   facts->max_advance = font->advance;
   facts->letters = true;
   std::fill(std::begin(facts->advances), std::end(facts->advances), font->advance);
   return reinterpret_cast<Font *>(font);
}

void HeadlessHost::DestroyFont(Font *font)
{
   delete Of(font);
}

int HeadlessHost::TextWidth(Font *handle, const std::string &utf8)
{
   const BoxFont *font = Of(handle);
   int width = 0;
   for (uint32_t cp : Codepoints(utf8))
      width += Advance(font, cp);
   return width;
}

std::vector<int> HeadlessHost::CharEdges(Font *handle, const std::string &utf8)
{
   const BoxFont *font = Of(handle);
   std::vector<int> edges;
   int x = 0;
   for (uint32_t cp : Codepoints(utf8))
      edges.push_back(x += Advance(font, cp));
   return edges;
}

void HeadlessHost::CharWidths(Font *handle, uint32_t codepoint, int *a, int *b, int *c)
{
   const BoxFont *font = Of(handle);
   // The box, then a pixel between it and the next.
   int advance = Advance(font, codepoint);
   *a = 0;
   *b = std::max(advance - 1, 0);
   *c = advance - *b;
}

std::vector<uint8_t> HeadlessHost::RenderText(Font *handle, const std::string &utf8, int ascent, int cell_height,
                                              int *width, int *height)
{
   const BoxFont *font = Of(handle);
   *width = std::max(TextWidth(handle, utf8), 1);
   *height = std::max(cell_height, ascent + font->descent);
   std::vector<uint8_t> mask((size_t) *width * *height, 0);
   // Boxes stand on the baseline, as tall as capitals.
   int bottom = std::clamp(ascent, 1, *height);
   int top = std::max(0, bottom - std::max(2, (int) std::lround(font->em * kCapHeight)));
   int x = 0;
   for (uint32_t cp : Codepoints(utf8))
   {
      int advance = Advance(font, cp);
      int right = x + std::max(advance - 1, 1);
      if (!Blank(cp) && advance > 0)
         for (int row = top; row < bottom; row++)
            for (int col = x; col < right && col < *width; col++)
               if (row - top < font->stroke || bottom - row <= font->stroke || col - x < font->stroke ||
                   right - col <= font->stroke)
                  mask[(size_t) row * *width + col] = 0xFF;
      x += advance;
   }
   return mask;
}

}  // namespace w32::headless
