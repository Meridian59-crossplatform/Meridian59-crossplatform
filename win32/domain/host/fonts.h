/*
 * fonts.h:  The system's fonts: measuring and rasterizing text with the faces
 *   installed on it.  GDI (domain/gdi32/font.cpp) decides which font a LOGFONT
 *   means and draws Windows' raster fonts itself; for the rest it calls the
 *   host, which implements this.
 */

#ifndef W32_DOMAIN_HOST_FONTS_H
#define W32_DOMAIN_HOST_FONTS_H

#include <cstdint>
#include <string>
#include <vector>

namespace w32::host {

// A system font at one size: the host's own object, opaque to the domain.
class Font;

struct FontRequest
{
   std::string face;                   // a Windows face name, UTF-8; empty: any of the pitch
   int height = 0;                     // pixels: negative, of the characters (the em); positive, of the cell
   int weight = 400;                   // FW_*
   bool italic = false;
   bool fixed_pitch = false;
};

// What the host read of the font it made, not interpreted: GDI derives its text
// metrics from these (domain/gdi32/font.h, SystemFontMetrics).  Table values and
// advances are in font units.
struct FontFacts
{
   double em = 0;                      // the em the font was made at, pixels
   bool tables = false;                // whether OS/2 is there and its win ascent plus descent is above 0
   double units_per_em = 2048;         // head unitsPerEm
   int win_ascent = 0, win_descent = 0;   // OS/2 usWinAscent, usWinDescent
   int average_width = 0;              // OS/2 xAvgCharWidth
   int ascender = 0, descender = 0;    // hhea ascender, descender (negative below the baseline)
   int line_gap = 0;                   // hhea lineGap
   int max_advance = 0;                // hhea advanceWidthMax
   bool letters = false;               // whether the font has all of 'a'..'z' and space
   int advances[27] = {};              // their advances, 'a'..'z' then space, when it does
   // The toolkit's own metrics at the em, pixels: for a font without the tables.
   int fallback_ascent = 0, fallback_descent = 0;
   int fallback_average_width = -1;    // an estimate of the average character; below 0: the toolkit has none
};

class Fonts
{
public:
   virtual ~Fonts() = default;

   // Whether a font of the face (a Windows face name, UTF-8) is installed, or one
   // that stands in for it (Liberation's for Arial ...).
   virtual bool FaceInstalled(const std::string &face) = 0;
   // The installed font nearest the request (Windows' faces mapped to their
   // stand-ins), and what it read of it.
   virtual Font *MakeFont(const FontRequest &request, FontFacts *facts) = 0;
   virtual void DestroyFont(Font *font) = 0;
   // Advance width of utf8 (a run, kerned and shaped as drawn).
   virtual int TextWidth(Font *font, const std::string &utf8) = 0;
   // For each code point of utf8, the x of its trailing edge in the run as
   // TextWidth measures and RenderText draws it (so the last is the run's width).
   virtual std::vector<int> CharEdges(Font *font, const std::string &utf8) = 0;
   // One character's ABC widths (leading bearing, ink width, trailing bearing).
   virtual void CharWidths(Font *font, uint32_t codepoint, int *a, int *b, int *c) = 0;
   // Draws utf8 as coverage (0-255) into a width x height 8-bit mask, with the
   // text's left edge at column 0 and its baseline ascent rows down; width is
   // TextWidth plus overhang, height at least the cell's (GDI's metrics for the
   // font, which may differ from the font's own) and more if the text hangs
   // below it.
   virtual std::vector<uint8_t> RenderText(Font *font, const std::string &utf8, int ascent, int cell_height, int *width,
                                           int *height) = 0;
};

}  // namespace w32::host

#endif
