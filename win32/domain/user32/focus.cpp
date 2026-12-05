/*
 * focus.cpp:  The keyboard focus, the mouse capture and the active window.
 */

#include "domain/user32/window.h"

#include "domain/host/host.h"
#include "domain/user32/message.h"

namespace w32 {

HWND focus_window = nullptr;
HWND capture_window = nullptr;
HWND active_window = nullptr;

HWND FocusWindow()
{
   return focus_window;
}
HWND ActiveWindow()
{
   return active_window;
}
void SetActiveWindowState(HWND hwnd)
{
   active_window = hwnd;
}

}  // namespace w32

using namespace w32;

HWND WINAPI GetFocus(void)
{
   return GetWindowObject(focus_window) ? focus_window : nullptr;
}

HWND WINAPI SetFocus(HWND hwnd)
{
   HWND old = GetFocus();
   if (hwnd == old)
      return old;
   if (hwnd != nullptr)
   {
      Window *w = GetWindowObject(hwnd);
      if (w == nullptr)
         return nullptr;
      // Focus goes to a top-level window's tree: activate it first.
      HWND top = TopLevelOf(hwnd);
      if (Window *t = GetWindowObject(top); t && t->top && t->visible && !host::Get().IsActive(t->top))
         host::Get().Activate(t->top);
   }
   // As Windows: the focus moves first, so the window losing it sees the new
   // one in GetFocus() (the client redraws its focus borders by it); a
   // WM_KILLFOCUS handler that moves it again cancels the WM_SETFOCUS.
   focus_window = hwnd;
   if (old)
   {
      SendMessageA(old, WM_KILLFOCUS, (WPARAM) hwnd, 0);
      if (GetFocus() != hwnd)
         return old;
   }
   if (hwnd && IsWindow(hwnd))
   {
      SendMessageA(hwnd, WM_SETFOCUS, (WPARAM) old, 0);
   }
   return old;
}

HWND WINAPI GetCapture(void)
{
   return GetWindowObject(capture_window) ? capture_window : nullptr;
}

HWND WINAPI SetCapture(HWND hwnd)
{
   HWND old = GetCapture();
   capture_window = hwnd;
   if (Window *t = GetWindowObject(TopLevelOf(hwnd)); t && t->top)
      host::Get().CaptureMouse(t->top, true);
   if (old && old != hwnd)
      SendMessageA(old, WM_CAPTURECHANGED, 0, (LPARAM) hwnd);
   return old;
}

BOOL WINAPI ReleaseCapture(void)
{
   HWND old = GetCapture();
   capture_window = nullptr;
   if (old)
   {
      if (Window *t = GetWindowObject(TopLevelOf(old)); t && t->top)
         host::Get().CaptureMouse(t->top, false);
      SendMessageA(old, WM_CAPTURECHANGED, 0, 0);
   }
   return TRUE;
}

HWND WINAPI GetActiveWindow(void)
{
   return GetWindowObject(active_window) ? active_window : nullptr;
}

HWND WINAPI GetForegroundWindow(void)
{
   return GetActiveWindow();
}

HWND WINAPI SetActiveWindow(HWND hwnd)
{
   HWND old = GetActiveWindow();
   if (Window *w = GetWindowObject(TopLevelOf(hwnd)); w && w->top)
      host::Get().Activate(w->top);
   return old;
}

BOOL WINAPI SetForegroundWindow(HWND hwnd)
{
   SetActiveWindow(hwnd);
   return TRUE;
}
