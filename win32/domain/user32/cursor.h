/*
 * cursor.h:  Cursors and icons (HCURSOR, HICON): a standard shape, or an image
 *   with a hot spot from the binary's resources.
 */

#ifndef W32_DOMAIN_USER32_CURSOR_H
#define W32_DOMAIN_USER32_CURSOR_H

#include "domain/win32.h"

#include <cstdint>
#include <string>
#include <vector>

namespace w32 {

namespace host {
class Top;
}

struct CursorImage
{
   std::string standard;           // a CSS cursor name ("default", "wait" ...), or empty
   int width = 0, height = 0;
   int hot_x = 0, hot_y = 0;
   std::vector<uint32_t> pixels;   // straight-alpha ARGB (0xAARRGGBB), rows top first
   // An icon from a resource: every image its group has (this one among them),
   // for window and application icons that want several sizes.
   std::vector<CursorImage> sizes;
};

// Windows' icon size at 96 dpi (SM_CXICON, SM_CYICON).
constexpr int kIconSize = 32;

// The cursor or icon behind h, or nullptr.
const CursorImage *GetCursorImage(HANDLE h);
// A new cursor or icon handle for image (made with new; the table keeps it).
HANDLE AddCursorImage(CursorImage *image);
// Gives the host's window icon's every size (nothing for a handle that is no
// icon).
void SetTopIcon(host::Top *top, HICON icon);
// The icon a top-level window shows in the taskbar, Dock and title bar: the
// program's W32_APP_ICON when its resources have one, else the window's own.
HICON TopLevelIcon(HICON icon);

}  // namespace w32

#endif
