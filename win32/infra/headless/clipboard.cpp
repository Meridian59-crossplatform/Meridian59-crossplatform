/*
 * clipboard.cpp:  The system's clipboard as a string in the process, and who
 *   put it there: the program, or another one, which a test plays (script.h).
 */

#include "infra/headless/headless_host.h"

#include <algorithm>
#include <cstring>

namespace w32::headless {

namespace {

std::string text;                  // empty: none
bool foreign = false;              // another program's, not ours

}  // namespace

void HeadlessHost::SetClipboardText(const std::string &utf8)
{
   text = utf8;
   foreign = false;
}

bool HeadlessHost::GetClipboardText(std::string *utf8)
{
   if (!foreign || text.empty())
      return false;
   *utf8 = text;
   return true;
}

void CopyFromOutside(const char *utf8)
{
   text = utf8;
   foreign = true;
}

bool SystemClipboardText(char *utf8, size_t size)
{
   if (text.empty() || size == 0)
      return false;
   size_t n = std::min(text.size(), size - 1);
   memcpy(utf8, text.data(), n);
   utf8[n] = 0;
   return true;
}

}  // namespace w32::headless
