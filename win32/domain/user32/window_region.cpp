/*
 * window_region.cpp:  Window regions (SetWindowRgn, GetWindowRgn).
 */

#include "domain/gdi32/gdi.h"
#include "domain/user32/window.h"

#include <map>

using namespace w32;

namespace {

std::map<HWND, Region> &WindowRegions()
{
   static std::map<HWND, Region> regions;
   return regions;
}

INT RegionType(const Region &r)
{
   return r.Empty() ? NULLREGION : r.Rects().size() == 1 ? SIMPLEREGION : COMPLEXREGION;
}

}  // namespace

// A window's region: kept and returned; windows are still painted and hit as
// rectangles.
INT WINAPI SetWindowRgn(HWND hwnd, HRGN hrgn, BOOL redraw)
{
   if (GetWindowObject(hwnd) == nullptr)
      return 0;
   if (hrgn == nullptr)
      WindowRegions().erase(hwnd);
   else if (Region *r = GetRegion(hrgn))
   {
      WindowRegions()[hwnd] = *r;
      DeleteObject(hrgn);   // the system owns it now
   }
   if (redraw)
      RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
   return 1;
}

INT WINAPI GetWindowRgn(HWND hwnd, HRGN hrgn)
{
   auto it = WindowRegions().find(hwnd);
   Region *dst = GetRegion(hrgn);
   if (it == WindowRegions().end() || dst == nullptr || GetWindowObject(hwnd) == nullptr)
      return ERROR;
   *dst = it->second;
   return RegionType(*dst);
}
