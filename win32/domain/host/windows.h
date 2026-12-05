/*
 * windows.h:  The host's top-level windows, each with a surface GDI draws on.
 *   The domain calls these for the HWNDs that have no parent; the host
 *   implements them, and reports what happens to its windows through events.h.
 */

#ifndef W32_DOMAIN_HOST_WINDOWS_H
#define W32_DOMAIN_HOST_WINDOWS_H

#include "domain/host/image.h"
#include "domain/win32.h"

#include <cstdint>
#include <string>
#include <vector>

namespace w32::host {

// A top-level window: the host's own object, opaque to the domain.
class Top;

struct TopStyle
{
   bool caption = true;                // title bar
   bool resizable = false;
   bool minimize_box = false, maximize_box = false;
   bool tool = false;                  // no taskbar entry (WS_EX_TOOLWINDOW)
   bool popup_menu_like = false;       // undecorated, unmanaged (WS_POPUP without caption)
   bool owned_popup = false;           // a popup surface placed on its owner's (drop-down lists, tooltips): never
                                       // active or focused, positioned relative to the owner's client area
};

// 32-bit pixels, premultiplied BGRA in memory order (B, G, R, A), row 0 at the top:
// a 32-bit DIB's layout with an opaque alpha byte.
struct Surface
{
   uint8_t *pixels = nullptr;
   int width = 0, height = 0;
   int stride = 0;                     // bytes per row
};

class Windows
{
public:
   virtual ~Windows() = default;

   // Makes (hidden) a top-level window with client area width x height at screen
   // position (x, y), owned by owner (or none).  hwnd names it in events.
   virtual Top *CreateTop(HWND hwnd, const TopStyle &style, int x, int y, int width, int height, Top *owner) = 0;
   virtual void DestroyTop(Top *top) = 0;

   virtual void SetTitle(Top *top, const std::string &utf8) = 0;
   // The client area, screen coordinates.
   virtual void SetGeometry(Top *top, int x, int y, int width, int height) = 0;
   virtual void Show(Top *top, bool show) = 0;
   virtual void SetMinimized(Top *top, bool minimized) = 0;
   virtual void SetMaximized(Top *top, bool maximized) = 0;
   // Modal: blocks input to the owner while shown (DialogBox).
   virtual void SetModal(Top *top, bool modal) = 0;
   virtual void Activate(Top *top) = 0;
   virtual bool IsActive(Top *top) = 0;
   // The window's icon (where the desktop shows the application's, that): the
   // same picture in every size there is.
   virtual void SetIcon(Top *top, const std::vector<Image> &sizes) = 0;

   // The client area's pixels.  Valid until the next call into the host that may
   // resize the window.
   virtual Surface GetSurface(Top *top) = 0;
   // Shows rect of the surface on screen (after GDI drew into it).
   virtual void Present(Top *top, const RECT &rect) = 0;
};

}  // namespace w32::host

#endif
