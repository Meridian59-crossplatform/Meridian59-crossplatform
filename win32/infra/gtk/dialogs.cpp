/*
 * dialogs.cpp:  The common dialogs as GTK 4's color and font choosers.
 */

#include "infra/gtk/gtk_backend.h"

#include <algorithm>
#include <cstring>
#include <cmath>

namespace w32::gtk {

namespace {

struct ColorRequest
{
   void (*done)(bool, COLORREF, void *);
   void *data;
};

void OnColor(GObject *source, GAsyncResult *result, gpointer user)
{
   auto *r = static_cast<ColorRequest *>(user);
   GdkRGBA *rgba = gtk_color_dialog_choose_rgba_finish(GTK_COLOR_DIALOG(source), result, nullptr);
   COLORREF c = 0;
   if (rgba)
   {
      auto channel = [](float v) { return (BYTE) std::clamp((int) std::lround(v * 255.0f), 0, 255); };
      c = RGB(channel(rgba->red), channel(rgba->green), channel(rgba->blue));
      gdk_rgba_free(rgba);
   }
   r->done(rgba != nullptr, c, r->data);
   g_object_unref(source);
   delete r;
}

struct FontRequest
{
   void (*done)(bool, const host::FontChoice &, void *);
   void *data;
   host::FontChoice initial;
};

void OnFont(GObject *source, GAsyncResult *result, gpointer user)
{
   auto *r = static_cast<FontRequest *>(user);
   PangoFontDescription *desc = gtk_font_dialog_choose_font_finish(GTK_FONT_DIALOG(source), result, nullptr);
   host::FontChoice font = r->initial;
   if (desc)
   {
      const char *family = pango_font_description_get_family(desc);
      font.face = family ? family : "";
      // Character height in pixels, from points at 96 DPI unless absolute.
      double size = pango_font_description_get_size(desc) / (double) PANGO_SCALE;
      if (!pango_font_description_get_size_is_absolute(desc))
         size = size * 96.0 / 72.0;
      if (size > 0)
         font.height = -(int) std::lround(size);
      font.weight = pango_font_description_get_weight(desc);
      PangoStyle style = pango_font_description_get_style(desc);
      font.italic = style == PANGO_STYLE_ITALIC || style == PANGO_STYLE_OBLIQUE;
      pango_font_description_free(desc);
   }
   r->done(desc != nullptr, font, r->data);
   g_object_unref(source);
   delete r;
}

GtkWindow *Parent(Top *owner)
{
   return owner ? GTK_WINDOW(owner->window) : nullptr;
}

}  // namespace

void GtkHost::PickColor(Top *owner, COLORREF initial, void (*done)(bool, COLORREF, void *), void *data)
{
   Init();
   GtkColorDialog *dialog = gtk_color_dialog_new();
   gtk_color_dialog_set_with_alpha(dialog, FALSE);
   gtk_color_dialog_set_modal(dialog, TRUE);
   GdkRGBA rgba = {GetRValue(initial) / 255.0f, GetGValue(initial) / 255.0f, GetBValue(initial) / 255.0f, 1.0f};
   gtk_color_dialog_choose_rgba(dialog, Parent(owner), &rgba, nullptr, OnColor, new ColorRequest{done, data});
}

void GtkHost::PickFont(Top *owner, const host::FontChoice &initial,
                       void (*done)(bool, const host::FontChoice &, void *), void *data)
{
   Init();
   GtkFontDialog *dialog = gtk_font_dialog_new();
   gtk_font_dialog_set_modal(dialog, TRUE);
   PangoFontDescription *desc = pango_font_description_new();
   pango_font_description_set_family(desc, initial.face.c_str());
   if (initial.height)
      pango_font_description_set_absolute_size(desc, abs(initial.height) * PANGO_SCALE);
   pango_font_description_set_weight(desc, (PangoWeight) initial.weight);
   pango_font_description_set_style(desc, initial.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
   gtk_font_dialog_choose_font(dialog, Parent(owner), desc, nullptr, OnFont, new FontRequest{done, data, initial});
   pango_font_description_free(desc);
}

}  // namespace w32::gtk
