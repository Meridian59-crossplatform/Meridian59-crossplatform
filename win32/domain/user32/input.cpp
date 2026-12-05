/*
 * input.cpp:  The keyboard's state and synthesized keys, the pointer's position,
 *   mouse tracking and drag detection.
 */

#include "domain/host/host.h"
#include "domain/host/events.h"
#include "domain/user32/message.h"
#include "domain/user32/window.h"

using namespace w32;

/************************************************************************/
// Keyboard state

// As Windows: the keys' and mouse buttons' state as of the input messages the
// program has retrieved (a key tapped between two frames is still down while
// its WM_KEYDOWN is handled), not the keyboard's now.  Toggles, and the sided
// modifiers (VK_LSHIFT ...), which no message carries, are the keyboard's.
static BYTE queue_keys[256];

static bool Sided(int vk)
{
   return vk >= VK_LSHIFT && vk <= VK_RMENU;
}

static bool QueueKeyDown(int vk)
{
   if (vk < 0 || vk > 255)
      return false;
   return Sided(vk) ? host::Get().KeyDown(vk) : (queue_keys[vk] & 0x80) != 0;
}

namespace w32 {

void KeyStateFromMessage(const MSG &m)
{
   auto set = [](int vk, bool down) { queue_keys[vk] = down ? 0x80 : 0; };
   switch (m.message)
   {
   case WM_KEYDOWN:
   case WM_SYSKEYDOWN:    set((int) (m.wParam & 0xFF), true); break;
   case WM_KEYUP:
   case WM_SYSKEYUP:      set((int) (m.wParam & 0xFF), false); break;
   case WM_LBUTTONDOWN:
   case WM_LBUTTONDBLCLK: set(VK_LBUTTON, true); break;
   case WM_LBUTTONUP:     set(VK_LBUTTON, false); break;
   case WM_RBUTTONDOWN:
   case WM_RBUTTONDBLCLK: set(VK_RBUTTON, true); break;
   case WM_RBUTTONUP:     set(VK_RBUTTON, false); break;
   case WM_MBUTTONDOWN:
   case WM_MBUTTONDBLCLK: set(VK_MBUTTON, true); break;
   case WM_MBUTTONUP:     set(VK_MBUTTON, false); break;
   default:               break;
   }
}

void ResetKeyState()
{
   for (int vk = 0; vk < 256; vk++)
      queue_keys[vk] = host::Get().KeyDown(vk) ? 0x80 : 0;
}

}  // namespace w32

SHORT WINAPI GetKeyState(INT vk)
{
   // High bit: down; low bit: toggled.
   return (SHORT) ((QueueKeyDown(vk) ? 0x8000 : 0) | (host::Get().KeyToggled(vk) ? 1 : 0));
}

SHORT WINAPI GetAsyncKeyState(INT vk)
{
   return host::Get().KeyDown(vk) ? (SHORT) 0x8000 : 0;
}

// Synthesized keys go where the toolkit's do, typing what a US layout would
// for letters (with Ctrl, their control characters), digits, space, Return and
// Backspace.
VOID WINAPI keybd_event(BYTE vk, BYTE scan, DWORD flags, ULONG_PTR)
{
   HWND focus = GetFocus();
   if (focus == nullptr)
      return;
   bool down = !(flags & KEYEVENTF_KEYUP), shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
   bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
   char text[2] = "";
   if (down)
   {
      if (vk >= 'A' && vk <= 'Z')
         text[0] = (char) (control ? vk - 'A' + 1 : shift ? vk : vk - 'A' + 'a');
      else if ((vk >= '0' && vk <= '9') || vk == VK_SPACE || vk == VK_RETURN || vk == VK_BACK)
         text[0] = (char) (vk == VK_RETURN ? '\r' : vk);
   }
   events::Key(TopLevelOf(focus), down, vk, scan, false, (GetKeyState(VK_MENU) & 0x8000) != 0, text);
}

BOOL WINAPI GetKeyboardState(BYTE *state)
{
   if (state == nullptr)
      return FALSE;
   for (int vk = 0; vk < 256; vk++)
      state[vk] = (BYTE) ((QueueKeyDown(vk) ? 0x80 : 0) | (host::Get().KeyToggled(vk) ? 1 : 0));
   return TRUE;
}

BOOL WINAPI SetKeyboardState(BYTE *state)
{
   // The program's view of the keys, until messages change it (the client
   // clears held keys this way).
   if (state == nullptr)
      return FALSE;
   for (int vk = 0; vk < 256; vk++)
      queue_keys[vk] = state[vk] & 0x80;
   return TRUE;
}

/************************************************************************/
// The pointer

BOOL WINAPI GetCursorPos(POINT *p)
{
   if (p == nullptr)
      return FALSE;
   *p = host::Get().GetCursorPos();
   return TRUE;
}

BOOL WINAPI SetCursorPos(INT x, INT y)
{
   return host::Get().SetCursorPos(x, y);
}

BOOL WINAPI TrackMouseEvent(TRACKMOUSEEVENT *tme)
{
   // WM_MOUSELEAVE comes from the host's leave events for tracked windows.
   if (tme == nullptr)
      return FALSE;
   if (tme->dwFlags & TME_LEAVE)
      TrackLeave(tme->hwndTrack, !(tme->dwFlags & TME_CANCEL));
   return TRUE;
}

UINT WINAPI GetDoubleClickTime(void)
{
   return 500;
}

BOOL WINAPI DragDetect(HWND hwnd, POINT pt)
{
   // As Windows: with the capture, until the button goes up (no drag) or the
   // pointer leaves the drag rectangle around pt (screen coordinates) (drag).
   RECT rect;
   int cx = GetSystemMetrics(SM_CXDRAG), cy = GetSystemMetrics(SM_CYDRAG);
   SetRect(&rect, pt.x - cx, pt.y - cy, pt.x + cx, pt.y + cy);
   SetCapture(hwnd);
   for (;;)
   {
      MSG msg;
      if (!GetMessageA(&msg, nullptr, 0, 0))
      {
         PostQuitMessage((INT) msg.wParam);
         break;
      }
      if (msg.message == WM_LBUTTONUP || msg.message == WM_RBUTTONUP || msg.message == WM_MBUTTONUP)
      {
         ReleaseCapture();
         return FALSE;
      }
      if (msg.message == WM_MOUSEMOVE)
      {
         POINT p = {(SHORT) LOWORD(msg.lParam), (SHORT) HIWORD(msg.lParam)};
         ClientToScreen(msg.hwnd, &p);
         if (!PtInRect(&rect, p))
         {
            ReleaseCapture();
            return TRUE;
         }
         continue;
      }
      if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
         break;
      TranslateMessage(&msg);
      DispatchMessageA(&msg);
      if (GetCapture() != hwnd)
         return FALSE;
   }
   ReleaseCapture();
   return FALSE;
}
