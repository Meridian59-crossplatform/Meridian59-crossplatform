/*
 * clipboard.cpp:  The system's clipboard on the display's GdkClipboard.  GDK
 *   reads another program's text asynchronously, inside its event loop: a read
 *   runs the loop until the text is there, or gives up after a moment.  The text
 *   is read once per change of the clipboard and kept.
 */

#include "infra/gtk/gtk_backend.h"

namespace w32::gtk {

namespace {

// How long a read waits for the program that holds the clipboard.
const guint kReadTimeoutMs = 500;

GdkClipboard *watched = nullptr;   // the display's clipboard, once its changes are followed
bool stale = true;                 // changed since foreign was read
bool has_foreign = false;
std::string foreign;               // another program's text, as last read

void OnChanged(GdkClipboard *, gpointer)
{
   stale = true;
}

// The display's clipboard, or nullptr without a display (GTK not started).
GdkClipboard *Board()
{
   GdkDisplay *display = gdk_display_get_default();
   if (display == nullptr)
      return nullptr;
   GdkClipboard *clipboard = gdk_display_get_clipboard(display);
   if (watched != clipboard)
   {
      watched = clipboard;
      stale = true;
      g_signal_connect(clipboard, "changed", G_CALLBACK(OnChanged), nullptr);
   }
   return clipboard;
}

// A read in flight; the reader that gave up waiting leaves it to its callback.
struct Read
{
   bool done = false, abandoned = false;
   bool ok = false;
   std::string text;
};

void OnRead(GObject *source, GAsyncResult *result, gpointer data)
{
   auto *read = static_cast<Read *>(data);
   char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), result, nullptr);
   if (read->abandoned)
   {
      g_free(text);
      delete read;
      return;
   }
   if (text)
   {
      read->ok = true;
      read->text = text;
      g_free(text);
   }
   read->done = true;
}

gboolean OnReadTimeout(gpointer data)
{
   *static_cast<bool *>(data) = true;
   return G_SOURCE_CONTINUE;
}

}  // namespace

void GtkHost::SetClipboardText(const std::string &utf8)
{
   if (GdkClipboard *clipboard = Board())
      gdk_clipboard_set_text(clipboard, utf8.c_str());
}

bool GtkHost::GetClipboardText(std::string *utf8)
{
   GdkClipboard *clipboard = Board();
   if (clipboard == nullptr || gdk_clipboard_is_local(clipboard))
      return false;
   if (stale)
   {
      stale = false;
      has_foreign = false;
      foreign.clear();
      if (gdk_content_formats_contain_gtype(gdk_clipboard_get_formats(clipboard), G_TYPE_STRING))
      {
         auto *read = new Read;
         GCancellable *cancel = g_cancellable_new();
         gdk_clipboard_read_text_async(clipboard, cancel, OnRead, read);
         bool timed_out = false;
         guint timer = g_timeout_add(kReadTimeoutMs, OnReadTimeout, &timed_out);
         while (!read->done && !timed_out)
            g_main_context_iteration(g_main_context_default(), TRUE);
         g_source_remove(timer);
         if (read->done)
         {
            has_foreign = read->ok;
            foreign = read->text;
            delete read;
         }
         else
         {
            // Its callback still runs, cancelled: it frees the read.  The next
            // look at the clipboard tries again.
            read->abandoned = true;
            g_cancellable_cancel(cancel);
            stale = true;
         }
         g_object_unref(cancel);
      }
   }
   if (!has_foreign)
      return false;
   *utf8 = foreign;
   return true;
}

}  // namespace w32::gtk
