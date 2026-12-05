/*
 * msimg32.cpp:  AlphaBlend, which is gdi32's GdiAlphaBlend.
 */

#include "domain/win32.h"

BOOL WINAPI AlphaBlend(HDC dest, int dx, int dy, int dw, int dh, HDC source, int sx, int sy, int sw, int sh,
                       BLENDFUNCTION blend)
{
   return GdiAlphaBlend(dest, dx, dy, dw, dh, source, sx, sy, sw, sh, blend);
}
