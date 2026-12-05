/*
 * font.h:  The font GDI draws and measures a LOGFONT's text with: one of
 *   Windows' raster fonts when it realizes one (domain/gdi32/rasterfont.h), else
 *   a system font from the host, under Windows' face name and, for Windows' own
 *   faces, with its metrics (domain/gdi32/fontmap.h).
 */

#ifndef W32_DOMAIN_GDI32_FONT_H
#define W32_DOMAIN_GDI32_FONT_H

#include "domain/win32.h"

#include <cstdint>
#include <string>
#include <vector>

namespace w32 {

namespace host {
struct FontFacts;
}

class Font;

struct FontMetrics
{
   int height = 0;              // ascent + descent
   int ascent = 0, descent = 0;
   int internal_leading = 0, external_leading = 0;
   int average_width = 0, max_width = 0;
   int weight = FW_NORMAL;
   bool italic = false, underline = false, strike_out = false;
   std::string face;            // as GetTextFace gives it
};

// The font for a LOGFONT: the face, the height in pixels (negative: of the
// characters; positive: of the cell), weight, italic, underline, strike-out.
Font *MakeFont(const LOGFONTA &lf);
FontMetrics GetFontMetrics(Font *font);
// GDI's text metrics for a system font, from what the host read of it: height,
// ascent, descent, the leadings and the widths (wine/derived/fontmetrics.cpp).
void SystemFontMetrics(const host::FontFacts &facts, FontMetrics *metrics);
// Advance width of utf8 (a run, kerned and shaped as drawn).
int TextWidth(Font *font, const std::string &utf8);
// For each code point of utf8, the x of its trailing edge in the run as TextWidth
// measures and RenderText draws it (so the last is the run's width).
std::vector<int> CharEdges(Font *font, const std::string &utf8);
// One character's ABC widths (leading bearing, ink width, trailing bearing).
void CharWidths(Font *font, uint32_t codepoint, int *a, int *b, int *c);
// Kerning between two characters (adjustment to the advance, pixels; 0 if none).
int Kerning(Font *font, uint32_t first, uint32_t second);
// Draws utf8 as coverage (0-255) into a width x height 8-bit mask, with the
// text's top-left (not its baseline) at the mask's (0, 0); width is TextWidth
// plus overhang, height the font's height.
std::vector<uint8_t> RenderText(Font *font, const std::string &utf8, int *width, int *height);

}  // namespace w32

#endif
