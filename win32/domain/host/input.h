/*
 * input.h:  The pointer, its cursor and the keyboard's state.  The domain asks
 *   the host; the host reports the input itself through events.h.
 */

#ifndef W32_DOMAIN_HOST_INPUT_H
#define W32_DOMAIN_HOST_INPUT_H

#include "domain/host/image.h"
#include "domain/win32.h"

#include <string>

namespace w32::host {

class Top;

struct CursorShape
{
   std::string standard;               // a CSS cursor name ("default", "wait" ...), or empty: the image
   Image image;
};

class Input
{
public:
   virtual ~Input() = default;

   // Pointer position in screen coordinates, as last seen (on Wayland the pointer
   // can't be queried or warped globally; its position over the host's windows
   // is tracked).
   virtual POINT GetCursorPos() = 0;
   virtual bool SetCursorPos(int x, int y) = 0;
   // The cursor shown over top.
   virtual void SetCursor(Top *top, const CursorShape &cursor) = 0;
   virtual void ShowCursor(Top *top, bool show) = 0;
   virtual void CaptureMouse(Top *top, bool capture) = 0;
   // Keyboard state of a virtual key (VK_*), from the last input events.
   virtual bool KeyDown(int vk) = 0;
   virtual bool KeyToggled(int vk) = 0;
};

}  // namespace w32::host

#endif
