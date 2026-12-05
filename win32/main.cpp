/*
 * main.cpp:  The composition root, and the program's entry.  It joins the two
 *   halves of the layer, which don't know each other: the domain (domain/) is
 *   told how to make the host it runs on, and infra/ is what makes it: the
 *   adapter built for this system, or with M59_HOST=headless in the environment
 *   the headless host (the tests' runner sets it).  Then, as the program's entry,
 *   it does what Windows does before WinMain.
 */

#include "domain/kernel32/dlls.h"
#include "domain/kernel32/module.h"
#include "domain/host/host.h"
#include "infra/host.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" int __argc;
extern "C" char **__argv;

// The client's entry point.  Weak: programs with their own main (build tools)
// link the layer without one.
extern "C" int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
   __attribute__((weak));

// The program's own start (app/), once the layer is up and before WinMain:
// removes its options from argv, and returns -1 to go on or the exit code.
extern "C" int W32AppStart(int *argc, char **argv) __attribute__((weak));

namespace w32 {

namespace {

std::vector<void (*)()> &Attaches()
{
   static std::vector<void (*)()> attaches;
   return attaches;
}

}  // namespace

DllAttach::DllAttach(void (*attach)())
{
   Attaches().push_back(attach);
}

void AttachDlls()
{
   for (void (*attach)() : Attaches())
      attach();
}

}  // namespace w32

namespace {

// The host the environment asks for, read when the host is first used.
std::unique_ptr<w32::host::Host> MakeHost()
{
   const char *name = getenv("M59_HOST");
   if (name != nullptr && strcmp(name, "headless") == 0)
      return w32::infra::CreateHeadlessHost();
   return w32::infra::CreateHost();
}

// Named as the library loads: a program with its own main (the tests without
// windows, build tools) never enters the one below, and makes the host on its
// first use.
[[maybe_unused]] const bool composed = (w32::host::SetFactory(MakeHost), true);

std::string command_line;

}  // namespace

extern "C" W32_EXPORT LPSTR WINAPI GetCommandLineA(void)
{
   return (LPSTR) command_line.c_str();
}

W32_EXPORT int main(int argc, char **argv)
{
   if (WinMain == nullptr)
      return 1;
   w32::host::Get().Start();
   w32::AttachDlls();
   if (W32AppStart)
   {
      int code = W32AppStart(&argc, argv);
      if (code >= 0)
         return code;
   }
   __argc = argc;
   __argv = argv;
   // The command line WinMain gets: the arguments after the program, quoted when
   // they have spaces (GetCommandLine has the program too).
   std::string args;
   for (int i = 1; i < argc; i++)
   {
      std::string a = argv[i];
      if (!args.empty())
         args += ' ';
      args += a.find(' ') != std::string::npos ? "\"" + a + "\"" : a;
   }
   command_line = std::string("\"") + argv[0] + "\"" + (args.empty() ? "" : " " + args);
   return WinMain(w32::MainModule(), nullptr, (LPSTR) (command_line.c_str() + command_line.size() - args.size()),
                  SW_SHOWNORMAL);
}
