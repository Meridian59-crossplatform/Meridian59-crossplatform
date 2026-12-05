/*
 * nonclient.h:  The parts of a window's frame the layer draws itself: the menu
 *   bar of top-level windows (user32/menu.cpp) and the standard scroll bars of
 *   windows with WS_VSCROLL/WS_HSCROLL (wine/derived/scroll.cpp).
 */

#ifndef W32_DOMAIN_USER32_NONCLIENT_H
#define W32_DOMAIN_USER32_NONCLIENT_H

#include "domain/win32.h"

namespace w32 {

struct Window;

// Height of w's menu bar (0 without a menu), for the client area's offset.
int MenuBarHeight(Window *w);
// Makes menu the menu bar of top-level window hwnd (at creation).
void AttachMenu(HWND hwnd, HMENU menu);
// Repaints the menu bar of top-level window w.
void PaintMenuBar(Window *w);
// Mouse input on the menu bar strip (x, y in the window's surface coordinates);
// true if it was there.
bool MenuBarMouse(Window *w, UINT msg, int x, int y);
// A window class's menu (lpszMenuName), and destroying a window's menu.
HMENU LoadClassMenu(HINSTANCE instance, LPCSTR name);
void DestroyWindowMenu(HMENU menu);

// Draws hwnd's WS_VSCROLL/WS_HSCROLL bars on its window DC hdc.
void DrawStandardScrollBars(HWND hwnd, HDC hdc);
// HTVSCROLL, HTHSCROLL, HTSIZE (the corner) or HTNOWHERE for a point in window
// coordinates of hwnd's non-client area.
LRESULT ScrollBarHitTest(HWND hwnd, POINT window_pt);
// A button press on a bar (SB_CTL: client coordinates; SB_VERT/SB_HORZ: screen
// coordinates), tracked until the button goes up.
void TrackScrollBar(HWND hwnd, int bar, POINT pt);

}  // namespace w32

#endif
