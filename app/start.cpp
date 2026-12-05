/*
 * start.cpp:  The client's start on Linux and macOS, before WinMain: it
 *   runs in its game folder, ~/.meridian59, as the Windows client runs in its
 *   install folder.  The client reads and writes everything there
 *   (meridian.ini, resource/, mail/, download/); its modules and fonts stay
 *   next to the program (LoadLibrary finds them there).  The About window gets
 *   this fork's entry (about.cpp) and the splash screen its badge (splash.cpp).
 */

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#define NOMINMAX
#include <windows.h>

#include "app.h"

namespace {

std::string game_folder;

std::string GameFolder()
{
   if (const char *home = getenv("MERIDIAN59_HOME"); home && *home)
      return home;
   const char *home = getenv("HOME");
   return std::string(home && *home ? home : ".") + "/.meridian59";
}

bool MakeFolder(const std::string &path)
{
   return mkdir(path.c_str(), 0755) == 0 || errno == EEXIST;
}

bool Prepare(const std::string &folder)
{
   if (!MakeFolder(folder))
      return false;
   for (const char *sub : {"resource", "mail", "download", "help", "ads"})
      MakeFolder(folder + "/" + sub);
   return true;
}

// Whether resource/ has any of the game's resources: its graphics (.bgf).
bool HasResources(const std::string &folder)
{
   DIR *dir = opendir((folder + "/resource").c_str());
   if (dir == nullptr)
      return false;
   bool found = false;
   while (dirent *e = readdir(dir))
   {
      size_t n = strlen(e->d_name);
      if (n > 4 && strcasecmp(e->d_name + n - 4, ".bgf") == 0)
      {
         found = true;
         break;
      }
   }
   closedir(dir);
   return found;
}

// folder for people to read: ~ for the home folder.
std::string Shown(const std::string &folder)
{
   const char *home = getenv("HOME");
   size_t n = home ? strlen(home) : 0;
   if (n > 0 && folder.compare(0, n, home) == 0 && (folder.size() == n || folder[n] == '/'))
      return "~" + folder.substr(n);
   return folder;
}

void OpenGameFolder()
{
   ShellExecuteA(nullptr, "open", game_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

}  // namespace

extern "C" __attribute__((visibility("default"))) int W32AppStart(int *, char **)
{
   game_folder = GameFolder();
   if (!Prepare(game_folder) || chdir(game_folder.c_str()) != 0)
   {
      std::string text = "Can't use the game folder " + game_folder + ": " + strerror(errno);
      MessageBoxA(nullptr, text.c_str(), "Meridian 59", MB_OK | MB_ICONERROR);
      return 1;
   }

   InstallAbout();
   InstallSplashBadge();
   if (!HasResources(game_folder))
   {
      // clang-format off
      std::string text = "The game's resources aren't included with this client and have to come from "
                         "elsewhere. Put them in\n\n" + Shown(game_folder) + "/resource\n\n"
                         "and start the client again. Open the game folder now?";
      // clang-format on
      if (MessageBoxA(nullptr, text.c_str(), "Meridian 59", MB_YESNO | MB_ICONINFORMATION) == IDYES)
         OpenGameFolder();
      return 0;
   }
   return -1;
}
