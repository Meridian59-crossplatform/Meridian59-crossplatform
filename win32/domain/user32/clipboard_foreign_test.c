/*
 * clipboard_foreign_test.c:  Text another program copies, through the Windows
 *   API: it replaces what the program had on the clipboard (no owner, a new
 *   sequence number, every text format), is taken over once per change, pastes
 *   into an edit control, and gives way again to what the program copies next.
 *   The headless host plays the other program (infra/headless/script.h).
 */

#include <windows.h>
#include <string.h>

#include "infra/headless/script.h"
#include "testing/check.h"

static HGLOBAL Global(const void *bytes, size_t size)
{
   HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size);
   memcpy(GlobalLock(h), bytes, size);
   GlobalUnlock(h);
   return h;
}

// The program copies ANSI text, as hwnd.
static void Copy(HWND hwnd, const char *text)
{
   CHECK(OpenClipboard(hwnd));
   CHECK(EmptyClipboard());
   CHECK(SetClipboardData(CF_TEXT, Global(text, strlen(text) + 1)) != NULL);
   CHECK(CloseClipboard());
}

// The clipboard's ANSI text, or "" without any.
static const char *Text(HWND hwnd)
{
   static char text[256];
   text[0] = 0;
   CHECK(OpenClipboard(hwnd));
   if (HANDLE h = GetClipboardData(CF_TEXT))
   {
      lstrcpynA(text, (const char *) GlobalLock(h), sizeof(text));
      GlobalUnlock(h);
   }
   CHECK(CloseClipboard());
   return text;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   if (!w32::headless::Running())
   {
      printf("user32_clipboard_foreign: skipped (needs the headless host)\n");
      return 0;
   }
   HWND hwnd = CreateWindowExA(0, "Static", "", WS_POPUP, 0, 0, 100, 40, NULL, NULL, instance, NULL);
   HWND edit = CreateWindowExA(0, "Edit", "", WS_CHILD | WS_VISIBLE, 0, 0, 100, 20, hwnd, NULL, instance, NULL);
   CHECK(hwnd != NULL && edit != NULL);

   // The program's own text is on the system's clipboard, as UTF-8.
   Copy(hwnd, "Caf\xE9");
   char system[64] = "";
   CHECK(w32::headless::SystemClipboardText(system, sizeof(system)));
   CHECK_STR(system, "Caf\xC3\xA9");
   CHECK(GetClipboardOwner() == hwnd);

   // Another program copies: e acute and the euro sign, as UTF-8.
   static const char ansi[] = "Caf\xE9 \x80" "5";
   static const WCHAR wide[] = {'C', 'a', 'f', 0xE9, ' ', 0x20AC, '5', 0};
   DWORD sequence = GetClipboardSequenceNumber();
   w32::headless::CopyFromOutside("Caf\xC3\xA9 \xE2\x82\xAC" "5");
   CHECK(IsClipboardFormatAvailable(CF_UNICODETEXT));
   CHECK(IsClipboardFormatAvailable(CF_TEXT));
   CHECK(IsClipboardFormatAvailable(CF_OEMTEXT));
   CHECK(GetClipboardSequenceNumber() != sequence);
   CHECK(GetClipboardOwner() == NULL);
   CHECK(OpenClipboard(hwnd));
   CHECK_INT(EnumClipboardFormats(0), CF_UNICODETEXT);
   CHECK_INT(CountClipboardFormats(), 3);
   HANDLE h = GetClipboardData(CF_UNICODETEXT);
   CHECK(h != NULL);
   if (h)
   {
      CHECK(memcmp(GlobalLock(h), wide, sizeof(wide)) == 0);
      GlobalUnlock(h);
   }
   h = GetClipboardData(CF_TEXT);
   CHECK(h != NULL);
   if (h)
   {
      CHECK_STR((const char *) GlobalLock(h), ansi);
      GlobalUnlock(h);
   }
   CHECK(CloseClipboard());

   // Looked at again, it is the same text: nothing changes.
   sequence = GetClipboardSequenceNumber();
   CHECK_STR(Text(hwnd), ansi);
   CHECK(IsClipboardFormatAvailable(CF_TEXT));
   CHECK_INT(GetClipboardSequenceNumber(), sequence);

   // It pastes.
   SendMessageA(edit, WM_PASTE, 0, 0);
   char pasted[64] = "";
   GetWindowTextA(edit, pasted, sizeof(pasted));
   CHECK_STR(pasted, ansi);

   // The other program copies again: the new text replaces its last.
   w32::headless::CopyFromOutside("second");
   CHECK_STR(Text(hwnd), "second");
   CHECK(GetClipboardSequenceNumber() != sequence);

   // The program copies: its text is the clipboard's, here and on the system's,
   // and the other program's doesn't come back.
   Copy(hwnd, "ours");
   CHECK(GetClipboardOwner() == hwnd);
   CHECK(w32::headless::SystemClipboardText(system, sizeof(system)));
   CHECK_STR(system, "ours");
   CHECK_STR(Text(hwnd), "ours");
   CHECK(GetClipboardOwner() == hwnd);

   // The other program copies what it had copied before: it arrives again.
   w32::headless::CopyFromOutside("second");
   CHECK_STR(Text(hwnd), "second");
   CHECK(GetClipboardOwner() == NULL);

   // The program empties the clipboard: the system's is cleared with it.
   CHECK(OpenClipboard(hwnd));
   CHECK(EmptyClipboard());
   CHECK(CloseClipboard());
   CHECK(!w32::headless::SystemClipboardText(system, sizeof(system)));
   CHECK(!IsClipboardFormatAvailable(CF_TEXT));
   CHECK_STR(Text(hwnd), "");

   DestroyWindow(hwnd);
   return CheckReport("user32_clipboard_foreign");
}
