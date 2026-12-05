/*
 * menu_popup_test.c:  TrackPopupMenu to its end: the menu loop's messages to
 *   the window (WM_ENTERMENULOOP, WM_INITMENUPOPUP, WM_EXITMENULOOP), a menu
 *   closed with nothing chosen, and a choice returned (TPM_RETURNCMD) or posted
 *   as WM_COMMAND.  The headless host plays the user
 *   (infra/headless/script.h).
 */

#include <windows.h>

#include "infra/headless/script.h"
#include "testing/check.h"

enum { ID_ONE = 101, ID_TWO, ID_GRAYED, ID_DEEP };

static int entered, inited, exited, commands;
static UINT last_command;

static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   switch (msg)
   {
   case WM_ENTERMENULOOP: entered++; break;
   case WM_INITMENUPOPUP: inited++; break;
   case WM_EXITMENULOOP:  exited++; break;
   case WM_COMMAND:
      commands++;
      last_command = LOWORD(wparam);
      return 0;
   default: break;
   }
   return DefWindowProcA(hwnd, msg, wparam, lparam);
}

static void Pump(void)
{
   MSG msg;
   while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE))
      DispatchMessageA(&msg);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   if (!w32::headless::Running())
   {
      printf("user32_menu_popup: skipped (needs the headless host)\n");
      return 0;
   }
   WNDCLASSA wc = {0};
   wc.lpfnWndProc = Proc;
   wc.hInstance = instance;
   wc.lpszClassName = "MenuPopupProbe";
   RegisterClassA(&wc);
   HWND hwnd = CreateWindowExA(0, "MenuPopupProbe", "", WS_POPUP, 0, 0, 200, 100, NULL, NULL, instance, NULL);
   CHECK(hwnd != NULL);
   ShowWindow(hwnd, SW_SHOW);
   Pump();

   HMENU menu = CreatePopupMenu();
   HMENU deeper = CreatePopupMenu();
   AppendMenuA(menu, MF_STRING, ID_ONE, "&One");
   AppendMenuA(menu, MF_STRING, ID_TWO, "&Two");
   AppendMenuA(menu, MF_STRING | MF_GRAYED, ID_GRAYED, "&Grayed");
   AppendMenuA(deeper, MF_STRING, ID_DEEP, "&Deep");
   AppendMenuA(menu, MF_POPUP, (UINT_PTR) deeper, "&More");

   // Closed with nothing chosen: no command, returned or posted.
   CHECK_INT(TrackPopupMenu(menu, TPM_RETURNCMD, 10, 10, 0, hwnd, NULL), 0);
   CHECK_INT(entered, 1);
   CHECK(inited >= 1);
   CHECK_INT(exited, 1);
   Pump();
   CHECK_INT(commands, 0);

   // An item chosen, with TPM_RETURNCMD: its id is the result, and isn't posted.
   w32::headless::ChooseInNextMenu(ID_TWO);
   CHECK_INT(TrackPopupMenu(menu, TPM_RETURNCMD, 10, 10, 0, hwnd, NULL), ID_TWO);
   Pump();
   CHECK_INT(commands, 0);

   // Without it: TRUE, and WM_COMMAND is posted.
   w32::headless::ChooseInNextMenu(ID_ONE);
   CHECK_INT(TrackPopupMenu(menu, 0, 10, 10, 0, hwnd, NULL), TRUE);
   CHECK_INT(commands, 0);
   Pump();
   CHECK_INT(commands, 1);
   CHECK_INT(last_command, ID_ONE);

   // An item of a submenu.
   w32::headless::ChooseInNextMenu(ID_DEEP);
   CHECK_INT(TrackPopupMenu(menu, TPM_RETURNCMD, 10, 10, 0, hwnd, NULL), ID_DEEP);

   // A grayed item can't be chosen, nor one the menu doesn't have.
   w32::headless::ChooseInNextMenu(ID_GRAYED);
   CHECK_INT(TrackPopupMenu(menu, TPM_RETURNCMD, 10, 10, 0, hwnd, NULL), 0);
   w32::headless::ChooseInNextMenu(999);
   CHECK_INT(TrackPopupMenu(menu, TPM_RETURNCMD, 10, 10, 0, hwnd, NULL), 0);
   CHECK_INT(TrackPopupMenu(menu, TPM_RETURNCMD, 10, 10, 0, hwnd, NULL), 0);
   CHECK_INT(entered, 7);
   CHECK_INT(exited, 7);

   DestroyMenu(menu);
   DestroyWindow(hwnd);
   return CheckReport("user32_menu_popup");
}
