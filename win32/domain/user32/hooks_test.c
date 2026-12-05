/*
 * hooks_test.c:  SetWindowsHookEx's WH_CALLWNDPROCRET: the hook sees each sent
 *   message with what the window procedure returned, after it returned, until
 *   it's unhooked; posted messages and other hook types don't reach it.
 */

#include <windows.h>
#include <string.h>

#include "testing/check.h"

#define WM_PROBE (WM_APP + 1)

static int seen, procs_run_when_seen;
static int procs_run;
static CWPRETSTRUCT last;

static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   if (msg == WM_PROBE)
   {
      procs_run++;
      return (LRESULT) wparam * 2;
   }
   return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static LRESULT CALLBACK Hook(int code, WPARAM wparam, LPARAM lparam)
{
   const CWPRETSTRUCT *info = (const CWPRETSTRUCT *) lparam;
   if (code == HC_ACTION && info->message == WM_PROBE)
   {
      seen++;
      procs_run_when_seen = procs_run;
      last = *info;
   }
   return 0;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   WNDCLASSA wc = {0};
   wc.lpfnWndProc = Proc;
   wc.hInstance = instance;
   wc.lpszClassName = "HookProbe";
   RegisterClassA(&wc);
   HWND hwnd = CreateWindowExA(0, "HookProbe", "", WS_POPUP, 0, 0, 10, 10, NULL, NULL, instance, NULL);
   CHECK(hwnd != NULL);

   HHOOK hook = SetWindowsHookExA(WH_CALLWNDPROCRET, Hook, NULL, GetCurrentThreadId());
   CHECK(hook != NULL);

   CHECK_INT(SendMessageA(hwnd, WM_PROBE, 21, 7), 42);
   CHECK_INT(seen, 1);
   CHECK_INT(procs_run_when_seen, 1);
   CHECK(last.hwnd == hwnd);
   CHECK_INT(last.message, WM_PROBE);
   CHECK_INT(last.wParam, 21);
   CHECK_INT(last.lParam, 7);
   CHECK_INT(last.lResult, 42);

   CHECK_INT(SendMessageW(hwnd, WM_PROBE, 4, 0), 8);
   CHECK_INT(seen, 2);
   CHECK_INT(last.lResult, 8);

   // A posted message is dispatched, not sent: the hook doesn't see it.
   PostMessageA(hwnd, WM_PROBE, 1, 0);
   MSG msg;
   while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
      DispatchMessageA(&msg);
   CHECK_INT(procs_run, 3);
   CHECK_INT(seen, 2);

   CHECK(UnhookWindowsHookEx(hook));
   SendMessageA(hwnd, WM_PROBE, 1, 0);
   CHECK_INT(seen, 2);
   CHECK(!UnhookWindowsHookEx(hook));

   SetLastError(0);
   CHECK(SetWindowsHookExA(WH_CBT, Hook, NULL, GetCurrentThreadId()) == NULL);
   CHECK_INT(GetLastError(), ERROR_INVALID_HOOK_FILTER);

   DestroyWindow(hwnd);
   return CheckReport("user32_hooks");
}
