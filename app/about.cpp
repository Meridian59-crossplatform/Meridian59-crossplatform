/*
 * about.cpp:  This fork's entry in the client's About window: its icon, name
 *   and version, the upstream commit it's built on and a link to its
 *   repository, below the credits.  The window is the client's own
 *   (clientd3d/about.c), which stays as upstream has it: a hook sees the dialog
 *   finish WM_INITDIALOG and adds to it, as a Windows program does with a
 *   dialog that isn't its own.
 */

#include <algorithm>
#include <string>

#define NOMINMAX
#include <windows.h>

#include "app.h"
#include "resource.h"

// The client's own.
extern HINSTANCE hInst;
INT_PTR CALLBACK AboutDialogProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);

namespace {

const char kTitle[] = "Meridian59-crossplatform v" M59_VERSION;
const char kBuiltOn[] = "Built on Meridian 59 at " M59_UPSTREAM;
const char kLink[] = "Open on GitHub";
const char kRepository[] = "https://github.com/Meridian59-crossplatform/Meridian59-crossplatform";
const COLORREF kLinkColour = RGB(0, 102, 204);
const int kIconSize = 32, kIconGap = 10, kLineGap = 2;
const int kLinkId = 0x7F01;  // above the client's own control ids

WNDPROC about_proc = nullptr;
HFONT bold_font = nullptr, link_font = nullptr;

SIZE TextSize(HWND dlg, HFONT font, const char *text)
{
   HDC dc = GetDC(dlg);
   HGDIOBJ old = SelectObject(dc, font);
   SIZE size = {};
   GetTextExtentPoint32A(dc, text, (int) strlen(text), &size);
   SelectObject(dc, old);
   ReleaseDC(dlg, dc);
   return size;
}

RECT ChildRect(HWND dlg, HWND child)
{
   RECT r;
   GetWindowRect(child, &r);
   MapWindowPoints(nullptr, dlg, (POINT *) &r, 2);
   return r;
}

HWND Static(HWND dlg, const char *text, int id, DWORD style, int x, int y, int width, int height, HFONT font)
{
   HWND hwnd = CreateWindowExA(0, "STATIC", text, WS_CHILD | WS_VISIBLE | style, x, y, width, height, dlg,
                               (HMENU) (INT_PTR) id, hInst, nullptr);
   SendMessageA(hwnd, WM_SETFONT, (WPARAM) font, FALSE);
   return hwnd;
}

// The About window with the entry in it: the link's colour, pointer and click.
LRESULT CALLBACK AboutProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   WNDPROC next = about_proc;
   switch (msg)
   {
   case WM_CTLCOLORSTATIC:
      if (GetDlgCtrlID((HWND) lparam) == kLinkId)
      {
         LRESULT brush = CallWindowProcA(next, hwnd, msg, wparam, lparam);
         SetTextColor((HDC) wparam, kLinkColour);
         return brush;
      }
      break;

   case WM_SETCURSOR:
      if (GetDlgCtrlID((HWND) wparam) == kLinkId)
      {
         SetCursor(LoadCursorA(nullptr, (LPCSTR) IDC_HAND));
         return TRUE;
      }
      break;

   case WM_COMMAND:
      if (LOWORD(wparam) == kLinkId && HIWORD(wparam) == STN_CLICKED)
      {
         ShellExecuteA(hwnd, "open", kRepository, nullptr, nullptr, SW_SHOWNORMAL);
         return 0;
      }
      break;

   case WM_NCDESTROY: SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR) next); break;
   default:           break;
   }
   return CallWindowProcA(next, hwnd, msg, wparam, lparam);
}

// Below the credits, because the client places its knights from the lines above
// them: a separator, then the icon with the three lines beside it, centred; the
// OK button moves down and the window grows by as much.
void AddEntry(HWND dlg)
{
   HFONT font = (HFONT) SendMessageA(dlg, WM_GETFONT, 0, 0);
   if (bold_font == nullptr)
   {
      LOGFONTA bold, link;
      GetObjectA(font, sizeof(bold), &bold);
      link = bold;
      bold.lfWeight = FW_BOLD;
      link.lfUnderline = TRUE;
      bold_font = CreateFontIndirectA(&bold);
      link_font = CreateFontIndirectA(&link);
   }

   RECT client;
   GetClientRect(dlg, &client);
   HWND ok = GetDlgItem(dlg, IDOK);
   RECT credits = ChildRect(dlg, GetDlgItem(dlg, IDC_SCROLL)), button = ChildRect(dlg, ok);
   int gap = button.top - credits.bottom;
   SIZE title = TextSize(dlg, bold_font, kTitle), built = TextSize(dlg, font, kBuiltOn),
        link = TextSize(dlg, link_font, kLink);
   int line = built.cy, step = line + kLineGap, text_height = 2 * step + line;
   int text_width = std::max({title.cx, built.cx, link.cx});

   int y = credits.bottom + gap;
   Static(dlg, "", -1, SS_ETCHEDHORZ, credits.left, y, credits.right - credits.left, 2, font);
   y += 2 + gap;
   int x = ((int) client.right - (kIconSize + kIconGap + text_width)) / 2;
   HWND icon = Static(dlg, "", -1, SS_ICON | SS_REALSIZEIMAGE, x, y + (text_height - kIconSize) / 2, kIconSize,
                      kIconSize, font);
   SendMessageA(icon, STM_SETICON,
                (WPARAM) LoadImageA(GetModuleHandleA(nullptr), "W32_APP_ICON", IMAGE_ICON, kIconSize, kIconSize,
                                    LR_DEFAULTCOLOR | LR_SHARED),
                0);
   x += kIconSize + kIconGap;
   Static(dlg, kTitle, -1, SS_NOPREFIX, x, y, text_width, line, bold_font);
   Static(dlg, kBuiltOn, -1, SS_NOPREFIX, x, y + step, text_width, line, font);
   // As wide as its text, so the pointer changes over the text only.
   Static(dlg, kLink, kLinkId, SS_NOPREFIX | SS_NOTIFY, x, y + 2 * step, link.cx, line, link_font);

   int extra = 2 + gap + text_height + gap;
   RECT window;
   GetWindowRect(dlg, &window);
   SetWindowPos(ok, nullptr, button.left, button.top + extra, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
   SetWindowPos(dlg, nullptr, window.left, window.top - extra / 2, window.right - window.left,
                window.bottom - window.top + extra, SWP_NOZORDER);
   about_proc = (WNDPROC) SetWindowLongPtrA(dlg, GWLP_WNDPROC, (LONG_PTR) AboutProc);
}

LRESULT CALLBACK ReturnHook(int code, WPARAM, LPARAM lparam)
{
   const CWPRETSTRUCT *sent = (const CWPRETSTRUCT *) lparam;
   if (code == HC_ACTION && sent->message == WM_INITDIALOG &&
       (DLGPROC) GetWindowLongPtrA(sent->hwnd, DWLP_DLGPROC) == AboutDialogProc)
      AddEntry(sent->hwnd);
   return 0;
}

}  // namespace

void InstallAbout()
{
   SetWindowsHookExA(WH_CALLWNDPROCRET, ReturnHook, nullptr, GetCurrentThreadId());
}
