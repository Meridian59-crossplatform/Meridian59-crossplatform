/*
 * clip.cpp:  A DC's clipping region: set, combined with regions and rectangles,
 *   and read, and what of the target may be drawn (GetClipBox, RectVisible,
 *   PtVisible).
 */

#include "domain/gdi32/gdi.h"

#include <algorithm>

using namespace w32;

INT WINAPI SelectClipRgn(HDC hdc, HRGN hrgn)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return ERROR;
   if (Region *r = GetRegion(hrgn))
   {
      dc->clip = *r;
      POINT device = DeviceOrigin(dc);   // the region is in device coordinates
      dc->clip.Offset(device.x, device.y);
      dc->has_clip = true;
      return dc->clip.Empty() ? NULLREGION : SIMPLEREGION;
   }
   dc->clip.Clear();
   dc->has_clip = false;
   return SIMPLEREGION;
}

INT WINAPI GetClipRgn(HDC hdc, HRGN hrgn)
{
   DC *dc = GetDCObject(hdc);
   Region *r = GetRegion(hrgn);
   if (dc == nullptr || r == nullptr)
      return -1;
   if (!dc->has_clip)
      return 0;
   *r = dc->clip;
   POINT device = DeviceOrigin(dc);
   r->Offset(-device.x, -device.y);
   return 1;
}

INT WINAPI ExtSelectClipRgn(HDC hdc, HRGN hrgn, INT mode)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return ERROR;
   if (mode == RGN_COPY)
      return SelectClipRgn(hdc, hrgn);
   Region *r = GetRegion(hrgn);
   if (r == nullptr)
      return ERROR;
   POINT device = DeviceOrigin(dc);
   Region add = *r;
   add.Offset(device.x, device.y);
   RasterTarget t;
   Region current = dc->has_clip
                       ? dc->clip
                       : (GetTarget(dc, &t) ? Region(RECT{0, 0, t.width, t.height}) : Region(RECT{0, 0, 32767, 32767}));
   switch (mode)
   {
   case RGN_AND:  current.Intersect(add); break;
   case RGN_OR:   current.Add(add); break;
   case RGN_DIFF: current.Subtract(add); break;
   case RGN_XOR:
   {
      Region both = current;
      both.Intersect(add);
      current.Add(add);
      current.Subtract(both);
      break;
   }
   default: return ERROR;
   }
   dc->clip = current;
   dc->has_clip = true;
   return current.Empty() ? NULLREGION : (current.Rects().size() == 1 ? SIMPLEREGION : COMPLEXREGION);
}

INT WINAPI IntersectClipRect(HDC hdc, INT left, INT top, INT right, INT bottom)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return ERROR;
   RECT r = {left + dc->origin.x, top + dc->origin.y, right + dc->origin.x, bottom + dc->origin.y};
   if (!dc->has_clip)
   {
      dc->clip = Region(r);
      dc->has_clip = true;
   }
   else
      dc->clip.Intersect(r);
   return dc->clip.Empty() ? NULLREGION : SIMPLEREGION;
}

INT WINAPI ExcludeClipRect(HDC hdc, INT left, INT top, INT right, INT bottom)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr)
      return ERROR;
   RasterTarget t;
   if (!dc->has_clip)
   {
      dc->clip = GetTarget(dc, &t) ? Region(RECT{0, 0, t.width, t.height}) : Region(RECT{0, 0, 32767, 32767});
      dc->has_clip = true;
   }
   dc->clip.Subtract(RECT{left + dc->origin.x, top + dc->origin.y, right + dc->origin.x, bottom + dc->origin.y});
   return dc->clip.Empty() ? NULLREGION : COMPLEXREGION;
}

INT WINAPI GetClipBox(HDC hdc, RECT *rect)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || rect == nullptr)
      return ERROR;
   RasterTarget t;
   if (!GetTarget(dc, &t))
   {
      *rect = {0, 0, 0, 0};
      return NULLREGION;
   }
   Region clip = EffectiveClip(dc, t);
   *rect = clip.Bounds();
   OffsetRect(rect, -dc->origin.x, -dc->origin.y);
   return clip.Empty() ? NULLREGION : SIMPLEREGION;
}

BOOL WINAPI RectVisible(HDC hdc, const RECT *rect)
{
   DC *dc = GetDCObject(hdc);
   RasterTarget t;
   if (dc == nullptr || rect == nullptr || !GetTarget(dc, &t))
      return FALSE;
   RECT r = *rect;
   if (r.left > r.right)
      std::swap(r.left, r.right);
   if (r.top > r.bottom)
      std::swap(r.top, r.bottom);
   OffsetRect(&r, dc->origin.x, dc->origin.y);
   return EffectiveClip(dc, t).Intersects(r);
}

BOOL WINAPI PtVisible(HDC hdc, INT x, INT y)
{
   RECT r = {x, y, x + 1, y + 1};
   return RectVisible(hdc, &r);
}
