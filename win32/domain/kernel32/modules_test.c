/*
 * modules_test.c:  Which language's resources a thread gets
 *   (SetThreadUILanguage); modules_test.rc has them.
 */

#include <windows.h>
#include <stdlib.h>

#include "testing/check.h"

static const char *Text(void)
{
   static char text[64];
   text[0] = 0;
   LoadStringA(GetModuleHandleA(NULL), 1, text, sizeof(text));
   return text;
}

static char other_text[64];

static DWORD WINAPI OtherThread(LPVOID param)
{
   LoadStringA(GetModuleHandleA(NULL), 1, other_text, sizeof(other_text));
   return 0;
}

int main(void)
{
   // The user's language, until the thread has its own.
   setenv("LC_ALL", "en_US.UTF-8", 1);
   LANGID user = GetUserDefaultLangID();
   CHECK_INT(user, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US));
   CHECK_STR(Text(), "Dark");

   // A neutral sublanguage finds the language's own.
   LANGID german = MAKELANGID(LANG_GERMAN, SUBLANG_NEUTRAL);
   CHECK_INT(SetThreadUILanguage(german), german);
   CHECK_STR(Text(), "Dunkel");
   LANGID portuguese = MAKELANGID(LANG_PORTUGUESE, SUBLANG_NEUTRAL);
   CHECK_INT(SetThreadUILanguage(portuguese), portuguese);
   CHECK_STR(Text(), "Escuro");

   // The locale and the other threads keep the user's.
   CHECK_INT(GetUserDefaultLangID(), user);
   HANDLE thread = CreateThread(NULL, 0, OtherThread, NULL, 0, NULL);
   CHECK_INT(WaitForSingleObject(thread, 5000), WAIT_OBJECT_0);
   CloseHandle(thread);
   CHECK_STR(other_text, "Dark");

   // A language the program has no text in falls back to English.
   SetThreadUILanguage(MAKELANGID(LANG_FRENCH, SUBLANG_NEUTRAL));
   CHECK_STR(Text(), "Dark");

   // 0 gives the thread the user's back.
   SetThreadUILanguage(german);
   CHECK_INT(SetThreadUILanguage(0), user);
   CHECK_STR(Text(), "Dark");

   return CheckReport("kernel32_modules");
}
