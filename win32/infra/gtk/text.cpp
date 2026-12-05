/*
 * text.cpp:  The system's fonts and text on Pango.  Heights are Windows':
 *   negative for the characters' height (the em), positive for the cell's (ascent
 *   plus descent).  Windows' faces map to metric-compatible ones (Wine's MS Sans
 *   Serif, Tahoma, System ...; Liberation's Arial, Times New Roman, Courier
 *   New), and GDI computes its metrics from the font's tables, read here.
 */

#include "infra/gtk/gtk_backend.h"

#include <cstdint>
#include <fontconfig/fontconfig.h>
#include <pango/pangocairo.h>
#include <pango/pangofc-fontmap.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <strings.h>

namespace w32::host {

class Font
{
public:
   PangoFontDescription *desc = nullptr;
   PangoLayout *layout = nullptr;      // reused for measuring and drawing
};

}  // namespace w32::host

namespace w32::gtk {

namespace {

// Wine's fonts (fonts-wine), made to Windows' metrics, aren't in fontconfig's
// directories: the application's fonts.
void AddWineFonts(PangoFontMap *map)
{
   static const char *const dirs[] = {"/usr/share/wine/fonts", "/usr/local/share/wine/fonts",
                                      "/opt/wine/share/wine/fonts"};
   bool added = false;
   for (const char *d : dirs)
      if (FcConfigAppFontAddDir(FcConfigGetCurrent(), (const FcChar8 *) d))
         added = true;
   if (added && PANGO_IS_FC_FONT_MAP(map))
      pango_fc_font_map_config_changed(PANGO_FC_FONT_MAP(map));
}

PangoContext *Context()
{
   static PangoContext *context = [] {
      PangoFontMap *map = pango_cairo_font_map_get_default();
      AddWineFonts(map);
      PangoContext *c = pango_font_map_create_context(map);
      // Windows' fonts render at 96 dpi; Pango then measures in device pixels.
      pango_cairo_context_set_resolution(c, 96);
      cairo_font_options_t *options = cairo_font_options_create();
      cairo_font_options_set_antialias(options, CAIRO_ANTIALIAS_GRAY);
      cairo_font_options_set_hint_style(options, CAIRO_HINT_STYLE_SLIGHT);
      cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_ON);
      pango_cairo_context_set_font_options(c, options);
      cairo_font_options_destroy(options);
      return c;
   }();
   return context;
}

// Families to try for a Windows face name, best first: the metric-compatible
// ones (Wine's own, Liberation's), then near ones; null for other faces.
const char *KnownFamily(const char *face)
{
   struct Map
   {
      const char *windows, *family;
   };
   static const Map maps[] = {
      // MS Shell Dlg and Microsoft Sans Serif are Windows' substitutes for, and
      // have the metrics of, MS Sans Serif.
      {"MS Sans Serif", "MS Sans Serif,Microsoft Sans Serif,Liberation Sans,Sans"},
      {"MS Shell Dlg", "MS Sans Serif,Microsoft Sans Serif,Liberation Sans,Sans"},
      {"Microsoft Sans Serif", "Microsoft Sans Serif,MS Sans Serif,Liberation Sans,Sans"},
      {"MS Shell Dlg 2", "Tahoma,Liberation Sans,Sans"},
      {"Tahoma", "Tahoma,Liberation Sans,Sans"},
      {"Arial", "Arial,Liberation Sans,Sans"},
      {"Helvetica", "Arial,Liberation Sans,Sans"},
      {"Times New Roman", "Times New Roman,Liberation Serif,Serif"},
      {"Courier New", "Courier New,Liberation Mono,Monospace"},
      {"Courier", "Courier,Courier New,Liberation Mono,Monospace"},
      {"System", "System,MS Sans Serif,Liberation Sans,Sans"},
      {"Small Fonts", "Small Fonts,MS Sans Serif,Liberation Sans,Sans"},
      {"Fixedsys", "Fixedsys,Liberation Mono,Monospace"},
      {"Terminal", "Fixedsys,Liberation Mono,Monospace"},
      {"Verdana", "Verdana,DejaVu Sans,Sans"},
      {"Segoe UI", "Segoe UI,Noto Sans,DejaVu Sans,Liberation Sans,Sans"},
   };
   for (const Map &m : maps)
      if (strcasecmp(face, m.windows) == 0)
         return m.family;
   return nullptr;
}

const char *Family(const char *face, bool fixed_pitch)
{
   if (const char *known = KnownFamily(face))
      return known;
   // An installed face (GDI replaces the others before it asks), then near ones.
   static std::string family;
   const char *fallback = fixed_pitch ? "Courier New,Liberation Mono,Monospace" : "Arial,Liberation Sans,Sans";
   if (*face)
   {
      family = std::string(face) + "," + fallback;
      return family.c_str();
   }
   return fallback;
}

int Be16(const char *p, unsigned offset, unsigned length, bool is_signed)
{
   if (offset + 2 > length)
      return 0;
   unsigned v = ((unsigned char) p[offset] << 8) | (unsigned char) p[offset + 1];
   return is_signed ? (int) (int16_t) v : (int) v;
}

// The font's tables (head, OS/2, hhea) and its letters' advances, in font units.
void ReadTables(PangoFontDescription *desc, host::FontFacts &t)
{
   PangoFont *font = pango_font_map_load_font(pango_context_get_font_map(Context()), Context(), desc);
   if (font == nullptr)
      return;
   hb_face_t *face = hb_font_get_face(pango_font_get_hb_font(font));
   t.units_per_em = hb_face_get_upem(face);
   unsigned length;
   hb_blob_t *os2 = hb_face_reference_table(face, HB_TAG('O', 'S', '/', '2'));
   const char *p = hb_blob_get_data(os2, &length);
   if (p && length >= 78)
   {
      t.average_width = Be16(p, 2, length, true);
      t.win_ascent = Be16(p, 74, length, false);
      t.win_descent = Be16(p, 76, length, false);
      t.tables = t.win_ascent + t.win_descent > 0;
   }
   hb_blob_destroy(os2);
   hb_blob_t *hhea = hb_face_reference_table(face, HB_TAG('h', 'h', 'e', 'a'));
   p = hb_blob_get_data(hhea, &length);
   if (p && length >= 12)
   {
      t.ascender = Be16(p, 4, length, true);
      t.descender = Be16(p, 6, length, true);
      t.line_gap = Be16(p, 8, length, true);
      t.max_advance = Be16(p, 10, length, false);
   }
   hb_blob_destroy(hhea);
   hb_font_t *units = hb_font_create(face);   // scale: font units
   t.letters = true;
   for (int i = 0; i < 27 && t.letters; i++)
   {
      hb_codepoint_t glyph;
      if (!hb_font_get_nominal_glyph(units, i < 26 ? 'a' + i : ' ', &glyph))
         t.letters = false;
      else
         t.advances[i] = hb_font_get_glyph_h_advance(units, glyph);
   }
   hb_font_destroy(units);
   g_object_unref(font);
}

// Pango's own metrics for the description at its size.
void ReadFallback(PangoFontDescription *desc, host::FontFacts &t)
{
   PangoFontMetrics *pm = pango_context_get_metrics(Context(), desc, nullptr);
   t.fallback_ascent = (int) std::lround(pango_font_metrics_get_ascent(pm) / (double) PANGO_SCALE);
   t.fallback_descent = (int) std::lround(pango_font_metrics_get_descent(pm) / (double) PANGO_SCALE);
   t.fallback_average_width = (int) std::lround(pango_font_metrics_get_approximate_char_width(pm) /
                                                (double) PANGO_SCALE);
   pango_font_metrics_unref(pm);
}

PangoLayout *Layout(Font *f, const std::string &utf8)
{
   pango_layout_set_text(f->layout, utf8.c_str(), (int) utf8.size());
   return f->layout;
}

}  // namespace

bool GtkHost::FaceInstalled(const std::string &face)
{
   if (KnownFamily(face.c_str()))
      return true;
   PangoFontFamily **families = nullptr;
   int n = 0;
   pango_context_list_families(Context(), &families, &n);
   bool found = false;
   for (int i = 0; i < n && !found; i++)
      found = strcasecmp(pango_font_family_get_name(families[i]), face.c_str()) == 0;
   g_free((gpointer) families);
   return found;
}

Font *GtkHost::MakeFont(const host::FontRequest &request, host::FontFacts *facts)
{
   auto *f = new Font;
   f->desc = pango_font_description_new();
   pango_font_description_set_family(f->desc, Family(request.face.c_str(), request.fixed_pitch));
   pango_font_description_set_weight(f->desc, (PangoWeight) std::clamp(request.weight, 100, 1000));
   pango_font_description_set_style(f->desc, request.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
   // The em in pixels: |height| for character heights; for cell heights, the em
   // whose win ascent plus descent is the height (GDI's ppem), or without the
   // tables, the em that brings Pango's own cell to it.
   int height = request.height == 0 ? -13 : request.height;
   pango_font_description_set_absolute_size(f->desc, std::abs(height) * PANGO_SCALE);
   host::FontFacts t;
   ReadTables(f->desc, t);
   double em = std::abs(height);
   if (height > 0 && t.tables)
      em = height * t.units_per_em / (t.win_ascent + t.win_descent);
   else if (height > 0)
   {
      ReadFallback(f->desc, t);
      int own = t.fallback_ascent + t.fallback_descent;
      double cell = own > 0 ? own : height;
      em = height * (double) height / cell;
   }
   pango_font_description_set_absolute_size(f->desc, em * PANGO_SCALE);
   t.em = em;
   ReadFallback(f->desc, t);
   f->layout = pango_layout_new(Context());
   pango_layout_set_font_description(f->layout, f->desc);
   *facts = t;
   return f;
}

void GtkHost::DestroyFont(Font *f)
{
   if (f == nullptr)
      return;
   if (f->layout)
      g_object_unref(f->layout);
   if (f->desc)
      pango_font_description_free(f->desc);
   delete f;
}

int GtkHost::TextWidth(Font *f, const std::string &utf8)
{
   if (utf8.empty())
      return 0;
   PangoRectangle logical;
   pango_layout_get_pixel_extents(Layout(f, utf8), nullptr, &logical);
   return logical.width;
}

std::vector<int> GtkHost::CharEdges(Font *f, const std::string &utf8)
{
   std::vector<int> edges;
   if (utf8.empty())
      return edges;
   PangoLayout *layout = Layout(f, utf8);
   PangoLayoutLine *line = pango_layout_get_line_readonly(layout, 0);
   for (const char *p = utf8.c_str(); *p; p = g_utf8_next_char(p))
   {
      int x = 0;
      pango_layout_line_index_to_x(line, (int) (p - utf8.c_str()), TRUE, &x);
      edges.push_back(PANGO_PIXELS(x));
   }
   return edges;
}

void GtkHost::CharWidths(Font *f, uint32_t cp, int *a, int *b, int *c)
{
   char buf[8];
   std::string s(buf, g_unichar_to_utf8(cp, buf));
   PangoRectangle ink, logical;
   pango_layout_get_pixel_extents(Layout(f, s), &ink, &logical);
   *a = ink.width > 0 ? ink.x - logical.x : 0;
   *b = ink.width > 0 ? ink.width : 0;
   *c = logical.width - *a - *b;
}

std::vector<uint8_t> GtkHost::RenderText(Font *f, const std::string &utf8, int ascent, int cell_height, int *width,
                                         int *height)
{
   PangoLayout *layout = Layout(f, utf8);
   PangoRectangle ink, logical;
   pango_layout_get_pixel_extents(layout, &ink, &logical);
   // Room for what hangs past the advance (italics, bearings).
   int w = std::max(logical.width, ink.x + ink.width) + 1;
   // Down to what hangs below the cell too (a stand-in's descenders), as GDI
   // draws it: clipped by the DC, not by the cell.
   int baseline = pango_layout_get_baseline(layout) / PANGO_SCALE;
   int h = std::max(cell_height, ascent - baseline + ink.y + ink.height + 1);
   *width = w;
   *height = h;
   std::vector<uint8_t> mask((size_t) w * h, 0);
   if (w <= 0 || h <= 0 || utf8.empty())
      return mask;
   int stride = cairo_format_stride_for_width(CAIRO_FORMAT_A8, w);
   std::vector<uint8_t> buf((size_t) stride * h, 0);
   cairo_surface_t *s = cairo_image_surface_create_for_data(buf.data(), CAIRO_FORMAT_A8, w, h, stride);
   cairo_t *cr = cairo_create(s);
   cairo_set_source_rgba(cr, 0, 0, 0, 1);
   // The layout's baseline at the ascent asked for.
   cairo_move_to(cr, 0, ascent - baseline);
   pango_cairo_show_layout(cr, layout);
   cairo_destroy(cr);
   cairo_surface_flush(s);
   cairo_surface_destroy(s);
   for (int y = 0; y < h; y++)
      memcpy(&mask[(size_t) y * w], &buf[(size_t) y * stride], w);
   return mask;
}

}  // namespace w32::gtk
