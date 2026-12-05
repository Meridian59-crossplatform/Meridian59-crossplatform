/*
 * mapping.cpp:  Logical and device coordinates: the map mode (MM_TEXT is the one
 *   drawn), window and viewport origins, DPtoLP and LPtoDP, and the layout.
 */

#include "domain/gdi32/gdi.h"

using namespace w32;

INT WINAPI SetMapMode(HDC hdc, INT mode)
{
   // Only MM_TEXT (device units) is drawn; the client sets nothing else for its
   // own drawing.
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return 0;
   INT old = dc->map_mode;
   dc->map_mode = mode;
   return old;
}

BOOL WINAPI SetWindowOrgEx(HDC hdc, INT x, INT y, POINT *old)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   if (old)
      *old = dc->window_org;
   dc->origin.x += dc->window_org.x - x;
   dc->origin.y += dc->window_org.y - y;
   dc->window_org = {x, y};
   return TRUE;
}

BOOL WINAPI GetWindowOrgEx(HDC hdc, POINT *p)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || p == nullptr)
      return FALSE;
   *p = dc->window_org;
   return TRUE;
}

BOOL WINAPI OffsetWindowOrgEx(HDC hdc, INT dx, INT dy, POINT *old)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   return SetWindowOrgEx(hdc, dc->window_org.x + dx, dc->window_org.y + dy, old);
}

BOOL WINAPI SetViewportOrgEx(HDC hdc, INT x, INT y, POINT *old)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   if (old)
      *old = dc->viewport_org;
   dc->origin.x += x - dc->viewport_org.x;
   dc->origin.y += y - dc->viewport_org.y;
   dc->viewport_org = {x, y};
   return TRUE;
}

BOOL WINAPI GetViewportOrgEx(HDC hdc, POINT *p)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || p == nullptr)
      return FALSE;
   *p = dc->viewport_org;
   return TRUE;
}

BOOL WINAPI OffsetViewportOrgEx(HDC hdc, INT dx, INT dy, POINT *old)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return FALSE;
   return SetViewportOrgEx(hdc, dc->viewport_org.x + dx, dc->viewport_org.y + dy, old);
}

BOOL WINAPI DPtoLP(HDC hdc, POINT *points, INT count)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || (points == nullptr && count))
      return FALSE;
   // MM_TEXT: logical = device - viewport origin + window origin.
   for (INT i = 0; i < count; i++)
   {
      points[i].x += dc->window_org.x - dc->viewport_org.x;
      points[i].y += dc->window_org.y - dc->viewport_org.y;
   }
   return TRUE;
}

BOOL WINAPI LPtoDP(HDC hdc, POINT *points, INT count)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || (points == nullptr && count))
      return FALSE;
   for (INT i = 0; i < count; i++)
   {
      points[i].x -= dc->window_org.x - dc->viewport_org.x;
      points[i].y -= dc->window_org.y - dc->viewport_org.y;
   }
   return TRUE;
}

DWORD WINAPI GetLayout(HDC hdc)
{
   DC *dc = GetDCObject(hdc);
   return dc ? dc->layout : GDI_ERROR;
}

DWORD WINAPI SetLayout(HDC hdc, DWORD layout)
{
   // Right-to-left layouts aren't drawn mirrored; the value is kept.
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return GDI_ERROR;
   DWORD old = dc->layout;
   dc->layout = layout;
   return old;
}
