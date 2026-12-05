/*
 * propsheet_list_test.c:  A property sheet page made and shown after the sheet is
 *   on screen, as the character maker's spells tab: its list boxes, filled in
 *   WM_INITDIALOG while the page is hidden, come up with their sunken edge
 *   (WS_BORDER in the template) and, overflowing, their vertical scroll bar, drawn
 *   by the paints the message loop runs, nothing forced.  The sheet's own erase
 *   (no WS_CLIPCHILDREN) must not leave them flat.  Writes the sheet to
 *   comctl32_propsheet_list.bmp.
 */

#include "testing/comctl32.h"

static HWND sheet;
static HWND page;
static int ncpaints[2];
static WNDPROC list_proc[2];
static BOOL script_ran;

static LRESULT CALLBACK ListSubclass(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   int i = GetDlgCtrlID(hwnd) - 1001;
   if (msg == WM_NCPAINT)
      ncpaints[i]++;
   return CallWindowProcA(list_proc[i], hwnd, msg, wparam, lparam);
}

static INT_PTR CALLBACK PageProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   (void) wparam;
   if (msg == WM_INITDIALOG && ((PROPSHEETPAGEA *) lparam)->lParam == 1)
   {
      page = hwnd;
      CHECK(!IsWindowVisible(hwnd));
      HWND list = GetDlgItem(hwnd, 1001);
      char text[32];
      for (int i = 0; i < 30; i++)
      {
         snprintf(text, sizeof(text), "Spell %02d", i);
         SendMessageA(list, LB_ADDSTRING, 0, (LPARAM) text);
      }
      SendMessageA(list, LB_SETCURSEL, 0, 0);
      for (int i = 0; i < 2; i++)
         list_proc[i] = (WNDPROC) SetWindowLongPtrA(GetDlgItem(hwnd, 1001 + i), GWLP_WNDPROC, (LONG_PTR) ListSubclass);
      return TRUE;
   }
   return FALSE;
}

// The list's window rect in the sheet's client coordinates.
static RECT InSheet(HWND list)
{
   RECT r;
   GetWindowRect(list, &r);
   MapWindowPoints(NULL, sheet, (POINT *) &r, 2);
   return r;
}

static void CALLBACK Script(HWND hwnd, UINT, UINT_PTR id, DWORD)
{
   KillTimer(hwnd, id);
   script_ran = TRUE;
   Pump(100);

   // The spells page, made and shown now; then only what the loop paints.
   CHECK(PropSheet_SetCurSel(sheet, 0, 1));
   CHECK(page != NULL && IsWindowVisible(page));
   Pump(300);

   HWND full = GetDlgItem(page, 1001), empty = GetDlgItem(page, 1002);
   int edge = GetSystemMetrics(SM_CXEDGE), bar = GetSystemMetrics(SM_CXVSCROLL);
   for (int i = 0; i < 2; i++)
   {
      HWND list = i ? empty : full;
      // The dialog manager made WS_BORDER (LISTBOX's default) a client edge.
      CHECK(GetWindowLongA(list, GWL_EXSTYLE) & WS_EX_CLIENTEDGE);
      CHECK(!(GetWindowLongA(list, GWL_STYLE) & WS_BORDER));
      CHECK(ncpaints[i] > 0);
   }
   // 30 items overflow the full list: its scroll bar is on; the empty one's is off.
   CHECK(GetWindowLongA(full, GWL_STYLE) & WS_VSCROLL);
   CHECK(!(GetWindowLongA(empty, GWL_STYLE) & WS_VSCROLL));
   RECT wr, cr;
   GetWindowRect(full, &wr);
   GetClientRect(full, &cr);
   CHECK_INT(cr.right, wr.right - wr.left - 2 * edge - bar);
   CHECK_INT(cr.bottom, wr.bottom - wr.top - 2 * edge);
   GetWindowRect(empty, &wr);
   GetClientRect(empty, &cr);
   CHECK_INT(cr.right, wr.right - wr.left - 2 * edge);

   // What is on screen: the sheet's surface.
   RECT sc;
   GetClientRect(sheet, &sc);
   Canvas32 c = MakeCanvas(sc.right, sc.bottom, RGB(255, 0, 255));
   HDC dc = GetDC(sheet);
   BitBlt(c.dc, 0, 0, sc.right, sc.bottom, dc, 0, 0, SRCCOPY);
   ReleaseDC(sheet, dc);
   DumpBmp(&c, "comctl32_propsheet_list.bmp");
   COLORREF shadow = GetSysColor(COLOR_BTNSHADOW), light = GetSysColor(COLOR_BTNHIGHLIGHT);
   for (int i = 0; i < 2; i++)
   {
      RECT r = InSheet(i ? empty : full);
      // The sunken edge: shadow outside top-left, highlight outside bottom-right.
      RECT top = {r.left + 4, r.top, r.right - 4, r.top + 1};
      RECT left = {r.left, r.top + 4, r.left + 1, r.bottom - 4};
      RECT bottom = {r.left + 4, r.bottom - 1, r.right - 4, r.bottom};
      CHECK_INT(CountColor(&c, top, shadow, 0), top.right - top.left);
      CHECK_INT(CountColor(&c, left, shadow, 0), left.bottom - left.top);
      CHECK_INT(CountColor(&c, bottom, light, 0), bottom.right - bottom.left);
   }
   // The full list's scroll bar: its up arrow's glyph inside the edge.
   RECT r = InSheet(full);
   RECT up = {r.right - edge - bar, r.top + edge, r.right - edge, r.top + edge + GetSystemMetrics(SM_CYVSCROLL)};
   CHECK(CountDark(&c, up, 40) > 3);
   FreeCanvas(&c);

   PropSheet_PressButton(sheet, PSBTN_CANCEL);
}

static int CALLBACK SheetCallback(HWND hwnd, UINT msg, LPARAM)
{
   if (msg == PSCB_INITIALIZED && hwnd)
   {
      sheet = hwnd;
      SetTimer(hwnd, 77, 200, Script);
   }
   return 0;
}

static LRESULT CALLBACK OwnerProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   return DefWindowProcA(hwnd, msg, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   (void) instance, (void) prev, (void) cmd, (void) show;
   InitCommonControls();
   HWND owner = MakeParent(OwnerProc, 100, 100);

   const char *titles[2] = {"Skills", "Spells"};
   PROPSHEETPAGEA psp[2] = {};
   for (int i = 0; i < 2; i++)
   {
      psp[i].dwSize = sizeof(PROPSHEETPAGEA);
      psp[i].dwFlags = PSP_USETITLE;
      psp[i].hInstance = GetModuleHandleA(NULL);
      psp[i].pszTemplate = MAKEINTRESOURCEA(101 + i);
      psp[i].pfnDlgProc = PageProc;
      psp[i].pszTitle = titles[i];
      psp[i].lParam = i;
   }
   PROPSHEETHEADERA psh = {};
   psh.dwSize = sizeof(PROPSHEETHEADERA);
   psh.dwFlags = PSH_PROPSHEETPAGE | PSH_NOAPPLYNOW | PSH_USECALLBACK;
   psh.pfnCallback = SheetCallback;
   psh.hwndParent = owner;
   psh.hInstance = GetModuleHandleA(NULL);
   psh.pszCaption = "New character";
   psh.nPages = 2;
   psh.ppsp = psp;
   PropertySheetA(&psh);
   CHECK(script_ran);

   DestroyWindow(owner);
   return CheckReport("comctl32_propsheet_list");
}
