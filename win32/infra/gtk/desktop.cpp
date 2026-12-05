/*
 * desktop.cpp:  The Linux desktop: xdg-open opens files and links, the program
 *   is /proc/self/exe, the fonts that ship with it are in fonts/ next to the
 *   layer's library, /proc/meminfo has the memory; and the adapter's start, which the composition root
 *   (win32/main.cpp) calls for.
 */

#include "infra/gtk/gtk_backend.h"

#include "infra/host.h"

#include <dlfcn.h>
#include <fstream>
#include <unistd.h>

namespace w32::gtk {

std::vector<std::string> GtkHost::OpenerCommand(const std::string &target)
{
   return {"xdg-open", target};
}

std::string GtkHost::ProgramPath()
{
   char buf[4096];
   ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
   return n > 0 ? std::string(buf, n) : std::string("meridian");
}

std::vector<std::string> GtkHost::FontDirs()
{
   std::vector<std::string> dirs;
   Dl_info info;
   if (dladdr((void *) &infra::CreateHost, &info) && info.dli_fname)
   {
      std::string lib = info.dli_fname;
      size_t slash = lib.find_last_of('/');
      dirs.push_back((slash == std::string::npos ? std::string(".") : lib.substr(0, slash)) + "/fonts");
   }
   // fonts-wine's.
   dirs.push_back("/usr/share/wine/fonts");
   dirs.push_back("/usr/local/share/wine/fonts");
   return dirs;
}

host::MemoryStatus GtkHost::Memory()
{
   host::MemoryStatus m;
   // MemAvailable is what can be had without swapping; the kB values.
   std::ifstream in("/proc/meminfo");
   std::string key;
   uint64_t value;
   bool have_available = false;
   uint64_t free = 0, cached = 0, buffers = 0;
   while (in >> key >> value)
   {
      if (key == "MemTotal:")
         m.total_phys = value * 1024;
      else if (key == "MemAvailable:")
         m.avail_phys = value * 1024, have_available = true;
      else if (key == "MemFree:")
         free = value * 1024;
      else if (key == "Cached:")
         cached = value * 1024;
      else if (key == "Buffers:")
         buffers = value * 1024;
      else if (key == "SwapTotal:")
         m.total_swap = value * 1024;
      else if (key == "SwapFree:")
         m.avail_swap = value * 1024;
      in.ignore(256, '\n');
   }
   if (!have_available)
      m.avail_phys = free + cached + buffers;
   return m;
}

void GtkHost::Beep()
{
   if (GdkDisplay *display = gdk_display_get_default())
      gdk_display_beep(display);
}

void GtkHost::SetDarkTheme(bool dark)
{
   Init();
   g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", dark ? TRUE : FALSE, nullptr);
}

}  // namespace w32::gtk

std::unique_ptr<w32::host::Host> w32::infra::CreateHost()
{
   return std::make_unique<w32::gtk::GtkHost>();
}
