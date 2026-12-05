/*
 * desktop.cpp:  What a program finds of its system without a desktop: the
 *   system's opener for files and links (which a test replaces in PATH), the
 *   program's own file, the fonts that ship in fonts/ next to the layer's
 *   library, the machine's memory.  No sound, no theme.  And the headless
 *   host's start, which the composition root (win32/main.cpp) calls for.
 */

#include "infra/headless/headless_host.h"

#include "infra/host.h"

#include <dlfcn.h>
#include <unistd.h>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <sys/sysctl.h>
#else
#include <fstream>
#endif

namespace w32::headless {

namespace {

bool running = false;

}  // namespace

std::vector<std::string> HeadlessHost::OpenerCommand(const std::string &target)
{
#ifdef __APPLE__
   return {"open", target};
#else
   return {"xdg-open", target};
#endif
}

std::string HeadlessHost::ProgramPath()
{
   char buf[4096];
#ifdef __APPLE__
   uint32_t size = sizeof(buf);
   if (_NSGetExecutablePath(buf, &size) == 0)
      return buf;
#else
   ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
   if (n > 0)
      return std::string(buf, n);
#endif
   return "meridian";
}

std::vector<std::string> HeadlessHost::FontDirs()
{
   std::vector<std::string> dirs;
   Dl_info info;
   if (dladdr((void *) &infra::CreateHeadlessHost, &info) && info.dli_fname)
   {
      std::string lib = info.dli_fname;
      size_t slash = lib.find_last_of('/');
      std::string dir = slash == std::string::npos ? std::string(".") : lib.substr(0, slash);
      dirs.push_back(dir + "/fonts");
#ifdef __APPLE__
      // In an app bundle, next to MacOS/ or Frameworks/.
      dirs.push_back(dir + "/../Resources/fonts");
#endif
   }
   // A system-wide Wine's.
   dirs.push_back("/usr/share/wine/fonts");
   dirs.push_back("/usr/local/share/wine/fonts");
   return dirs;
}

host::MemoryStatus HeadlessHost::Memory()
{
   host::MemoryStatus m;
#ifdef __APPLE__
   uint64_t memsize = 0;
   size_t len = sizeof(memsize);
   if (sysctlbyname("hw.memsize", &memsize, &len, nullptr, 0) == 0)
      m.total_phys = memsize;
   vm_statistics64_data_t vm;
   mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
   if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t) &vm, &count) == KERN_SUCCESS)
   {
      vm_size_t vm_page = 0;
      host_page_size(mach_host_self(), &vm_page);
      m.avail_phys = ((uint64_t) vm.free_count + vm.inactive_count + vm.purgeable_count) * vm_page;
   }
   xsw_usage swap;
   len = sizeof(swap);
   if (sysctlbyname("vm.swapusage", &swap, &len, nullptr, 0) == 0)
   {
      m.total_swap = swap.xsu_total;
      m.avail_swap = swap.xsu_avail;
   }
#else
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
#endif
   return m;
}

void HeadlessHost::Beep()
{
}

void HeadlessHost::SetDarkTheme(bool)
{
}

bool Running()
{
   return running;
}

}  // namespace w32::headless

std::unique_ptr<w32::host::Host> w32::infra::CreateHeadlessHost()
{
   w32::headless::running = true;
   return std::make_unique<w32::headless::HeadlessHost>();
}
