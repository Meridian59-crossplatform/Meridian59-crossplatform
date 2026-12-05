/*
 * events.h:  What the host reports to the domain, and the little it asks of it:
 *   input, focus, resizing and closing of the windows it made for HWNDs.  The
 *   host calls these on the GUI thread; the domain implements them
 *   (domain/user32/events.cpp, domain/d3d9/device.cpp).
 */

#ifndef W32_DOMAIN_HOST_EVENTS_H
#define W32_DOMAIN_HOST_EVENTS_H

#include "domain/win32.h"

namespace w32::events {

// Mouse: msg is WM_MOUSEMOVE, WM_LBUTTONDOWN ... WM_MOUSEWHEEL; (x, y) in the
// top-level window's surface coordinates (its menu bar, then its client area); keys the MK_* flags; wheel in WHEEL_DELTA
// units for WM_MOUSEWHEEL.  The domain finds the window under the point.
void Mouse(HWND top, UINT msg, int x, int y, UINT keys, int wheel = 0);
void MouseLeave(HWND top);

// Keyboard: vk is a VK_* code, scan the scan code; repeat when held down.  text is
// the UTF-8 the key typed (for WM_CHAR), if any.
void Key(HWND top, bool down, int vk, int scan, bool repeat, bool alt, const char *text);

void Focus(HWND top, bool focused);  // the top-level window gained/lost keyboard focus
void Activated(HWND top, bool active);
void Resized(HWND top, int width, int height);  // new surface size; surface reallocated
void Moved(HWND top, int x, int y);  // new client position, screen coordinates
void CloseRequested(HWND top);  // the user closed it: WM_CLOSE
void Minimized(HWND top, bool minimized);

// The user asked the application to quit (macOS: the application menu's Quit).
void QuitRequested();

// Whether the keyboard focus is in a text field (an edit, a rich edit), where
// the system's own editing shortcuts apply.
bool TextFieldFocused();
// The system's shortcut for select all, copy, paste, cut or undo (vk: 'A', 'C',
// 'V', 'X' or 'Z'; macOS: with Command) was pressed in top: as Ctrl+ the key
// to a focused text field, or nothing.
void EditShortcut(HWND top, int vk, int scan);

// The host made another OpenGL context current, or changed state in a GLSurface's
// context, since the surface's last Present: what Direct3D set there is gone.
void GLStateChanged();

}  // namespace w32::events

#endif
