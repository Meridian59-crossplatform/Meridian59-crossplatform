/*
 * splash.cpp:  This fork's badge on the client's splash screen, the app
 *   icon's "XPLAT" label over the bottom right corner of whatever
 *   resource/splash.bgf the game folder has.  The splash screen is the client's
 *   own (clientd3d/statoffl.c), which stays as upstream has it: a hook sees its
 *   button made, and the main window, subclassed, draws the badge after the
 *   client painted.
 */

#define NOMINMAX
#include <windows.h>

#include "app.h"
#include "badge.h"  // made by the build (tools/cmd/icon)
#include "dibutil.h"
#include "resource.h"

namespace {

const int kScale = 3;   // screen pixels per badge pixel
const int kMargin = 8;  // between the badge and the picture's bottom and right edges
const char kSplash[] = "resource\\splash.bgf";

WNDPROC main_proc = nullptr;
bool has_splash = false;

// Whether the client has a picture to show: it loads the same file the same
// way right after it makes its button, and shows the button alone when it
// can't.
bool HasSplash()
{
   Bitmaps bitmaps;
   if (!DibOpenFile(kSplash, &bitmaps))
      return false;
   BitmapsFree(&bitmaps);
   return true;
}

// The client centres the picture and puts its button right below, as wide as
// the picture: the button's top right corner is the picture's bottom right.
void DrawBadge(HWND main)
{
   HWND button = GetDlgItem(main, IDC_DIALBUTTON);
   if (button == nullptr || !has_splash)
      return;
   RECT r;
   GetWindowRect(button, &r);
   MapWindowPoints(nullptr, main, (POINT *) &r, 2);
   int left = (int) r.right - kMargin - M59_BADGE_WIDTH * kScale;
   int top = (int) r.top - kMargin - M59_BADGE_HEIGHT * kScale;
   if (left < r.left || top < 0)
      return;

   static HBRUSH edge = CreateSolidBrush(M59_BADGE_EDGE), fill = CreateSolidBrush(M59_BADGE_FILL),
                 mark = CreateSolidBrush(M59_BADGE_MARK);
   HDC dc = GetDC(main);
   for (int y = 0; y < M59_BADGE_HEIGHT; y++)
      for (int x = 0; x < M59_BADGE_WIDTH; x++)
      {
         char cell = m59_badge[y][x];
         if (cell == ' ')
            continue;
         RECT pixel = {left + x * kScale, top + y * kScale, left + (x + 1) * kScale, top + (y + 1) * kScale};
         FillRect(dc, &pixel, cell == '+' ? edge : cell == '.' ? fill : mark);
      }
   ReleaseDC(main, dc);
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   LRESULT result = CallWindowProcA(main_proc, hwnd, msg, wparam, lparam);
   if (msg == WM_PAINT)
      DrawBadge(hwnd);
   return result;
}

// The splash screen's button is the main window's child with this id.
LRESULT CALLBACK ReturnHook(int code, WPARAM, LPARAM lparam)
{
   const CWPRETSTRUCT *sent = (const CWPRETSTRUCT *) lparam;
   if (code != HC_ACTION || sent->message != WM_CREATE || GetDlgCtrlID(sent->hwnd) != IDC_DIALBUTTON)
      return 0;
   HWND main = GetParent(sent->hwnd);
   if (main == nullptr || GetParent(main) != nullptr)
      return 0;
   has_splash = HasSplash();
   if (main_proc == nullptr)
      main_proc = (WNDPROC) SetWindowLongPtrA(main, GWLP_WNDPROC, (LONG_PTR) MainProc);
   return 0;
}

}  // namespace

void InstallSplashBadge()
{
   SetWindowsHookExA(WH_CALLWNDPROCRET, ReturnHook, nullptr, GetCurrentThreadId());
}
