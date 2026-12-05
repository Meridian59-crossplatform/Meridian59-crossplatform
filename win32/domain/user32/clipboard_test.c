/*
 * clipboard_test.c:  The clipboard through the Windows API: text set in one
 *   format read back in the others, the formats listed, a registered format's
 *   bytes, ownership and WM_DESTROYCLIPBOARD, and EmptyClipboard.  The program's
 *   text also goes to the system's clipboard and must still be the program's
 *   own when it looks again.  Text another program copied is
 *   clipboard_foreign_test.c's.
 */

#include <windows.h>
#include <string.h>

#include "testing/check.h"

static int destroyed;

static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   if (msg == WM_DESTROYCLIPBOARD)
      destroyed++;
   return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static HGLOBAL Global(const void *bytes, size_t size)
{
   HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, size);
   memcpy(GlobalLock(h), bytes, size);
   GlobalUnlock(h);
   return h;
}

// Lets the system's clipboard settle: the host's events run.
static void Pump(void)
{
   for (int i = 0; i < 10; i++)
   {
      MSG msg;
      while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
         DispatchMessageA(&msg);
      Sleep(10);
   }
}

static bool Listed(UINT format)
{
   for (UINT f = EnumClipboardFormats(0); f != 0; f = EnumClipboardFormats(f))
      if (f == format)
         return true;
   return false;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   WNDCLASSA wc = {0};
   wc.lpfnWndProc = Proc;
   wc.hInstance = instance;
   wc.lpszClassName = "ClipboardProbe";
   RegisterClassA(&wc);
   HWND first = CreateWindowExA(0, "ClipboardProbe", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, instance, NULL);
   HWND second = CreateWindowExA(0, "ClipboardProbe", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, instance, NULL);
   CHECK(first != NULL && second != NULL);

   // Closed: nothing can be put there or taken.
   SetLastError(0);
   CHECK(GetClipboardData(CF_TEXT) == NULL);
   CHECK_INT(GetLastError(), ERROR_CLIPBOARD_NOT_OPEN);
   CHECK(!EmptyClipboard());
   CHECK(!CloseClipboard());

   // ANSI text in, with characters outside ASCII: e acute and the euro sign.
   static const char ansi[] = "Caf\xE9 \x80" "5";
   static const WCHAR wide[] = {'C', 'a', 'f', 0xE9, ' ', 0x20AC, '5', 0};
   DWORD sequence = GetClipboardSequenceNumber();
   CHECK(OpenClipboard(first));
   CHECK(GetOpenClipboardWindow() == first);
   CHECK(!OpenClipboard(second));
   CHECK(EmptyClipboard());
   CHECK(GetClipboardOwner() == first);
   CHECK(SetClipboardData(CF_TEXT, Global(ansi, sizeof(ansi))) != NULL);
   CHECK(CloseClipboard());
   CHECK(GetOpenClipboardWindow() == NULL);
   CHECK(GetClipboardSequenceNumber() != sequence);

   // It went to the system's clipboard; looked at again, it's still ours.
   Pump();
   CHECK(IsClipboardFormatAvailable(CF_TEXT));
   CHECK(IsClipboardFormatAvailable(CF_UNICODETEXT));
   CHECK(IsClipboardFormatAvailable(CF_OEMTEXT));
   CHECK(!IsClipboardFormatAvailable(CF_BITMAP));
   CHECK(OpenClipboard(second));
   CHECK(GetClipboardOwner() == first);
   HANDLE h = GetClipboardData(CF_TEXT);
   CHECK(h != NULL);
   if (h)
   {
      CHECK_STR((const char *) GlobalLock(h), ansi);
      GlobalUnlock(h);
   }
   h = GetClipboardData(CF_UNICODETEXT);
   CHECK(h != NULL);
   if (h)
   {
      CHECK(memcmp(GlobalLock(h), wide, sizeof(wide)) == 0);
      GlobalUnlock(h);
   }
   CHECK(GetClipboardData(CF_BITMAP) == NULL);
   CHECK_INT(EnumClipboardFormats(0), CF_TEXT);
   CHECK(Listed(CF_TEXT) && Listed(CF_UNICODETEXT) && Listed(CF_OEMTEXT));
   CHECK(CountClipboardFormats() >= 3);
   CHECK(CloseClipboard());

   // Unicode text in, by another window: the first owner is told, and the ANSI
   // form follows the new text.
   static const WCHAR wide2[] = {0x201C, 'h', 'i', 0x201D, 0};
   static const char ansi2[] = "\x93hi\x94";
   destroyed = 0;
   CHECK(OpenClipboard(second));
   CHECK(EmptyClipboard());
   CHECK_INT(destroyed, 1);
   CHECK(GetClipboardOwner() == second);
   CHECK(SetClipboardData(CF_UNICODETEXT, Global(wide2, sizeof(wide2))) != NULL);
   CHECK(CloseClipboard());
   Pump();
   CHECK(OpenClipboard(first));
   h = GetClipboardData(CF_TEXT);
   CHECK(h != NULL);
   if (h)
   {
      CHECK_STR((const char *) GlobalLock(h), ansi2);
      GlobalUnlock(h);
   }
   CHECK_INT(EnumClipboardFormats(0), CF_UNICODETEXT);
   CHECK(CloseClipboard());

   // A registered format's bytes, next to text.
   UINT custom = RegisterClipboardFormatA("ClipboardProbe Bytes");
   CHECK(custom >= 0xC000);
   CHECK_INT(RegisterClipboardFormatA("clipboardprobe bytes"), custom);
   char name[64] = "";
   CHECK(GetClipboardFormatNameA(custom, name, sizeof(name)) > 0);
   static const unsigned char bytes[] = {0, 1, 2, 0, 255, 0};
   CHECK(OpenClipboard(first));
   CHECK(EmptyClipboard());
   CHECK(SetClipboardData(custom, Global(bytes, sizeof(bytes))) != NULL);
   CHECK(SetClipboardData(CF_TEXT, Global("x", 2)) != NULL);
   CHECK(CloseClipboard());
   Pump();
   CHECK(IsClipboardFormatAvailable(custom));
   CHECK(OpenClipboard(first));
   h = GetClipboardData(custom);
   CHECK(h != NULL);
   if (h)
   {
      CHECK(GlobalSize(h) >= sizeof(bytes));
      CHECK(memcmp(GlobalLock(h), bytes, sizeof(bytes)) == 0);
      GlobalUnlock(h);
   }
   CHECK_INT(EnumClipboardFormats(0), custom);
   CHECK(Listed(CF_TEXT));
   CHECK(CloseClipboard());

   // Emptied: nothing is left, and the text that went to the system's clipboard
   // doesn't come back from it.
   sequence = GetClipboardSequenceNumber();
   CHECK(OpenClipboard(first));
   CHECK(EmptyClipboard());
   CHECK_INT(CountClipboardFormats(), 0);
   CHECK(GetClipboardData(CF_TEXT) == NULL);
   CHECK(CloseClipboard());
   Pump();
   CHECK(GetClipboardSequenceNumber() != sequence);
   CHECK(!IsClipboardFormatAvailable(CF_TEXT));
   CHECK(!IsClipboardFormatAvailable(CF_UNICODETEXT));
   CHECK(!IsClipboardFormatAvailable(custom));
   CHECK(OpenClipboard(second));
   CHECK_INT(EnumClipboardFormats(0), 0);
   CHECK(GetClipboardData(CF_UNICODETEXT) == NULL);
   CHECK(CloseClipboard());

   DestroyWindow(first);
   DestroyWindow(second);
   return CheckReport("user32_clipboard");
}
