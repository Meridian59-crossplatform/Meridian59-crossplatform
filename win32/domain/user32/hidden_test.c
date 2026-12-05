/*
 * hidden_test.c:  A hidden window's DC draws nothing, nor does a visible window's
 *   under a hidden parent, as on Windows: the inventory's animated items redraw
 *   through their window's DC while another tab hides it.
 */

#include "testing/controls.h"

static HWND Child(HWND parent, int x, int y, int w, int h)
{
   static ATOM atom;
   if (!atom)
   {
      WNDCLASSA wc = {0};
      wc.lpfnWndProc = DefWindowProcA;
      wc.hInstance = GetModuleHandleA(NULL);
      wc.lpszClassName = "HiddenTestChild";
      atom = RegisterClassA(&wc);
   }
   return CreateWindowExA(0, "HiddenTestChild", "", WS_CHILD | WS_VISIBLE, x, y, w, h, parent, NULL,
                          GetModuleHandleA(NULL), NULL);
}

// Fills hwnd's client area red through GetDC.
static void FillRed(HWND hwnd)
{
   HDC hdc = GetDC(hwnd);
   RECT r;
   GetClientRect(hwnd, &r);
   HBRUSH red = CreateSolidBrush(RGB(255, 0, 0));
   FillRect(hdc, &r, red);
   DeleteObject(red);
   ReleaseDC(hwnd, hdc);
}

static COLORREF At(HWND hwnd, int x, int y)
{
   HDC hdc = GetDC(hwnd);
   COLORREF c = GetPixel(hdc, x, y);
   ReleaseDC(hwnd, hdc);
   return c;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR cmd, int show)
{
   HWND parent = MakeParent(200, 100);
   HWND tab = Child(parent, 10, 10, 80, 80);      // the inventory tab's window
   HWND item = Child(tab, 10, 10, 32, 32);        // an item drawn through its own DC
   HWND other = Child(parent, 110, 10, 80, 80);   // a window that is hidden itself
   HBRUSH white = (HBRUSH) GetStockObject(WHITE_BRUSH);
   RECT all = {0, 0, 200, 100};
   HDC pdc = GetDC(parent);
   FillRect(pdc, &all, white);
   ReleaseDC(parent, pdc);

   // Shown: drawing reaches the surface.
   FillRed(item);
   CHECK(At(parent, 30, 30) == RGB(255, 0, 0));

   // The parent hidden (the parent erases what it uncovers): the item's DC draws nothing.
   ShowWindow(tab, SW_HIDE);
   COLORREF uncovered = At(parent, 30, 30);
   CHECK(uncovered != RGB(255, 0, 0));
   FillRed(item);
   CHECK(At(parent, 30, 30) == uncovered);

   // The window itself hidden: the same.
   ShowWindow(other, SW_HIDE);
   uncovered = At(parent, 150, 50);
   FillRed(other);
   CHECK(At(parent, 150, 50) == uncovered);

   // Shown again: drawing reaches the surface again.
   ShowWindow(tab, SW_SHOW);
   FillRed(item);
   CHECK(At(parent, 30, 30) == RGB(255, 0, 0));

   DestroyWindow(parent);
   return CheckReport("user32_hidden");
}
