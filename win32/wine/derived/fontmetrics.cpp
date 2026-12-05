/*
 * fontmetrics.cpp:  GDI's text metrics for a system font, from its tables, on
 *   what the host read of the font.  The cell and the external leading are
 *   after Wine 10's win32u/freetype.c (LGPL 2.1+,
 *   freetype_set_outline_text_metrics); the rest is this layer's own.
 */

#include "domain/gdi32/font.h"

#include "domain/host/fonts.h"

#include <algorithm>
#include <cmath>

namespace w32 {

// As Wine has them: the ascent and descent from OS/2's win ascent and descent,
// and the external leading from hhea's line gap less what the cell has over
// hhea's.  Not as Wine has them: the internal leading is the cell less the
// rounded em and never negative (Wine scales the difference in font units);
// the average width is recomputed from the letters' advances (Wine scales
// xAvgCharWidth); the widest character is hhea's largest advance (Wine takes
// the bounding box's width); and a font whose win ascent and descent are both 0
// gets the toolkit's own metrics (Wine takes hhea's ascender and descender).
void SystemFontMetrics(const host::FontFacts &facts, FontMetrics *metrics)
{
   double scale = facts.em / facts.units_per_em;
   if (facts.tables)
   {
      metrics->ascent = (int) std::lround(facts.win_ascent * facts.em / facts.units_per_em);
      metrics->descent = (int) std::lround(facts.win_descent * facts.em / facts.units_per_em);
      int external = facts.line_gap - ((facts.win_ascent + facts.win_descent) - (facts.ascender - facts.descender));
      metrics->external_leading = std::max(0, (int) std::lround(external * scale));
   }
   else
   {
      metrics->ascent = facts.fallback_ascent;
      metrics->descent = facts.fallback_descent;
      metrics->external_leading = 0;
   }
   metrics->height = metrics->ascent + metrics->descent;
   metrics->internal_leading = std::max(0, metrics->height - (int) std::lround(facts.em));
   // GDI's tmAveCharWidth is xAvgCharWidth, which Windows' fonts carry as OS/2
   // version 1's weighted average of the lowercase letters and space; newer fonts
   // (Liberation's, Wine's) average all glyphs instead.  The old formula, on the
   // same advances, gives Windows' value.
   static const int weights[27] = {64, 14, 27, 35, 100, 20, 14, 42, 63, 3, 6,  35, 20, 56,
                                   56, 17, 4,  49, 56,  71, 31, 10, 18, 3, 18, 2,  166};
   int average = facts.average_width;
   if (facts.letters)
   {
      long total = 0;
      for (int i = 0; i < 27; i++)
         total += (long) facts.advances[i] * weights[i];
      average = (int) (total / 1000);
   }
   metrics->average_width = std::max(1, (int) std::lround(average * scale));
   // The toolkit's estimate where the tables give no width; it says nothing of
   // the widest character, taken as twice it then.
   bool estimate = facts.fallback_average_width >= 0;
   if (estimate && (!facts.tables || average <= 0))
      metrics->average_width = std::max(1, facts.fallback_average_width);
   if (estimate && !facts.tables)
      metrics->max_width = metrics->average_width * 2;
   else
      metrics->max_width = std::max(metrics->average_width, (int) std::lround(facts.max_advance * scale));
}

}  // namespace w32
