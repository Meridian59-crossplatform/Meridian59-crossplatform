/*
 * script.h:  What a test program tells the headless host, and asks it: the
 *   part of a desktop that is outside the program (another program's copied
 *   text, the user's choice in a menu), and what the program put on it (its
 *   text on the clipboard, the frames Direct3D presented).  Exported from the
 *   layer's library; without the headless host (M59_HOST=headless) Running()
 *   is false and the rest does nothing.  Self-contained: tests include it as
 *   "infra/headless/script.h".
 */

#ifndef W32_INFRA_HEADLESS_SCRIPT_H
#define W32_INFRA_HEADLESS_SCRIPT_H

#include "domain/host/graphics.h"

#include <stddef.h>
#include <stdint.h>

// Plain types only: test programs are Windows programs, and include this after
// <windows.h> as it is there, min and max macros and all.

namespace w32::headless {

// Whether the program runs on the headless host.
W32_EXPORT bool Running();

// Another program copies utf8: the system clipboard's contents are its text
// from then on.
W32_EXPORT void CopyFromOutside(const char *utf8);
// The system clipboard's text, whoever put it there, cut to size bytes with
// its end; false if it has none.
W32_EXPORT bool SystemClipboardText(char *utf8, size_t size);

// The user's choice in the next menu that opens: the item's id, if the menu
// or a submenu of it has the item and it isn't grayed.  Otherwise, and unasked,
// a menu closes with nothing chosen.
W32_EXPORT void ChooseInNextMenu(UINT id);

// The last frame Direct3D presented in a top-level window, read back from
// OpenGL.
struct Frame
{
   int presents;                       // frames presented so far
   int width, height;                  // of the frame's texture
   RECT dest;                          // where it went, the window's surface coordinates
   const uint32_t *pixels;             // 0xAARRGGBB, row 0 at the top; the host's, until the window's next frame
};
// False if hwnd is no top-level window, or nothing was presented in it.
W32_EXPORT bool GetPresentedFrame(HWND hwnd, Frame *frame);

}  // namespace w32::headless

#endif
