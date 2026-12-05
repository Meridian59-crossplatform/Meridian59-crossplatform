/*
 * appkit_backend.h:  What the AppKit adapter's Objective-C++ files share (no
 *   Windows headers here: bridge.h).  Our coordinates have the primary screen's
 *   top-left at (0, 0), y down; AppKit's have its bottom-left, y up.
 */

#ifndef W32_INFRA_APPKIT_APPKIT_BACKEND_H
#define W32_INFRA_APPKIT_APPKIT_BACKEND_H

#include "infra/appkit/bridge.h"
#include "infra/appkit/vk.h"

#include <cstdint>

#import <AppKit/AppKit.h>

@class M59View;

namespace w32::mac {

class GLView;

}  // namespace w32::mac

namespace w32::host {

class Top
{
public:
   void *hwnd = nullptr;           // the domain's HWND
   NSWindow *window = nil;
   M59View *view = nil;            // the content view: shows pixels, takes input
   id delegate = nil;
   std::vector<uint8_t> pixels;    // the surface: BGRA, row 0 at the top
   int width = 0, height = 0;
   int x = 0, y = 0;               // surface position, our screen coordinates
   NSCursor *cursor = nil;
   bool cursor_hidden = false;
   bool resizable = false;
   mac::GLView *gl = nullptr;      // Direct3D frames over the surface (infra/appkit/glsurface.mm)
};

}  // namespace w32::host

namespace w32::mac {

// AppKit screen coordinates <-> ours.
NSRect ToAppKit(int x, int y, int width, int height);
Point FromAppKit(NSPoint p);

// A VK_* code for a macOS virtual key code, or 0.
int KeyCodeToVk(unsigned short keycode);

// The GL view follows the surface's size; DestroyTop frees it.
void UpdateGLView(Top *top);
void DestroyGLView(Top *top);
// GDI drew r (surface coordinates) over the GL view.  On Windows both draw to
// one surface and the last one wins: a program that paints its window and
// then presents its next frame shows the frame, so the view hides only if no
// frame follows shortly (a game drawing its map with GDI in place of Direct3D
// frames).
void GLViewDrawnOver(Top *top, const Rect &r);

}  // namespace w32::mac

#endif
