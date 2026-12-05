/*
 * desktop.h:  The desktop the program runs on, where it differs between
 *   systems: how the user's files and links open, where the program and the
 *   data that ships with it are, the machine's memory, the alert sound and the
 *   theme.  The domain
 *   asks; the host answers.
 */

#ifndef W32_DOMAIN_HOST_DESKTOP_H
#define W32_DOMAIN_HOST_DESKTOP_H

#include <cstdint>
#include <string>
#include <vector>

namespace w32::host {

// Bytes; zero for what the system doesn't tell.
struct MemoryStatus
{
   uint64_t total_phys = 0, avail_phys = 0;   // avail: what can be had without swapping
   uint64_t total_swap = 0, avail_swap = 0;
};

class Desktop
{
public:
   virtual ~Desktop() = default;

   // The command (program, then arguments) that opens target, a file, folder or
   // URL, with the user's application for it.
   virtual std::vector<std::string> OpenerCommand(const std::string &target) = 0;
   // The running program's file.
   virtual std::string ProgramPath() = 0;
   // Where Windows' raster fonts (.fon) may be, best first: the directories of
   // the ones that ship with the program, then of a system-wide Wine's.
   virtual std::vector<std::string> FontDirs() = 0;

   // The machine's memory and how much of it is free.
   virtual MemoryStatus Memory() = 0;

   virtual void Beep() = 0;
   // Dark or light window decorations and system widgets (menus, choosers).
   virtual void SetDarkTheme(bool dark) = 0;
};

}  // namespace w32::host

#endif
