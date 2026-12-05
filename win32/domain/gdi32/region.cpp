/*
 * region.cpp:  Region arithmetic, and the HRGN API on it: making regions (from
 *   rectangles, polygons, rounded rectangles, region data), combining and
 *   querying them, and painting them.
 */

#include "domain/gdi32/region.h"

#include "domain/gdi32/gdi.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace w32 {

namespace {

bool Valid(const RECT &r)
{
   return r.right > r.left && r.bottom > r.top;
}

// Appends the parts of a not covered by b.
void Difference(const RECT &a, const RECT &b, std::vector<RECT> &out)
{
   RECT i;
   if (!IntersectRect(&i, &a, &b))
   {
      out.push_back(a);
      return;
   }
   if (a.top < i.top)
      out.push_back({a.left, a.top, a.right, i.top});
   if (i.bottom < a.bottom)
      out.push_back({a.left, i.bottom, a.right, a.bottom});
   if (a.left < i.left)
      out.push_back({a.left, i.top, i.left, i.bottom});
   if (i.right < a.right)
      out.push_back({i.right, i.top, a.right, i.bottom});
}

}  // namespace

RECT Region::Bounds() const
{
   if (rects_.empty())
      return {0, 0, 0, 0};
   RECT b = rects_[0];
   for (const RECT &r : rects_)
      UnionRect(&b, &b, &r);
   return b;
}

bool Region::Contains(int x, int y) const
{
   POINT p = {x, y};
   for (const RECT &r : rects_)
      if (PtInRect(&r, p))
         return true;
   return false;
}

bool Region::Intersects(const RECT &rect) const
{
   RECT i;
   for (const RECT &r : rects_)
      if (IntersectRect(&i, &r, &rect))
         return true;
   return false;
}

void Region::Add(const RECT &r)
{
   if (!Valid(r))
      return;
   // Keep rectangles disjoint: add the parts of r not already covered.
   std::vector<RECT> pieces = {r};
   for (const RECT &have : rects_)
   {
      std::vector<RECT> next;
      for (const RECT &p : pieces)
         Difference(p, have, next);
      pieces.swap(next);
      if (pieces.empty())
         return;
   }
   rects_.insert(rects_.end(), pieces.begin(), pieces.end());
   // Many small rectangles slow every later operation; collapse to the bounds
   // past a limit (repaints get a little larger, never smaller).
   if (rects_.size() > 64)
   {
      RECT b = Bounds();
      rects_.assign(1, b);
   }
}

void Region::Add(const Region &r)
{
   for (const RECT &rect : r.rects_)
      Add(rect);
}

void Region::Subtract(const RECT &r)
{
   std::vector<RECT> out;
   for (const RECT &have : rects_)
      Difference(have, r, out);
   rects_.swap(out);
}

void Region::Subtract(const Region &r)
{
   for (const RECT &rect : r.rects_)
      Subtract(rect);
}

void Region::Intersect(const RECT &r)
{
   std::vector<RECT> out;
   RECT i;
   for (const RECT &have : rects_)
      if (IntersectRect(&i, &have, &r))
         out.push_back(i);
   rects_.swap(out);
}

void Region::Intersect(const Region &r)
{
   std::vector<RECT> out;
   RECT i;
   for (const RECT &a : rects_)
      for (const RECT &b : r.rects_)
         if (IntersectRect(&i, &a, &b))
            out.push_back(i);
   rects_.swap(out);
}

void Region::Offset(int dx, int dy)
{
   for (RECT &r : rects_)
      OffsetRect(&r, dx, dy);
}

}  // namespace w32

using namespace w32;

static INT Complexity(const Region &r)
{
   return r.Empty() ? NULLREGION : r.Rects().size() == 1 ? SIMPLEREGION : COMPLEXREGION;
}

namespace {

// --- Polygon scan conversion -------------------------------------------------------

Region PolygonRegion(const POINT *points, const INT *counts, INT polygons, INT mode)
{
   struct Edge
   {
      double x0, y0, x1, y1;
      int dir;
   };
   std::vector<Edge> edges;
   int top = INT32_MAX, bottom = INT32_MIN;
   for (INT p = 0, base = 0; p < polygons; base += counts[p], p++)
      for (INT i = 0; i < counts[p]; i++)
      {
         POINT a = points[base + i], b = points[base + (i + 1) % counts[p]];
         top = std::min({top, (int) a.y, (int) b.y});
         bottom = std::max({bottom, (int) a.y, (int) b.y});
         if (a.y == b.y)
            continue;
         if (a.y < b.y)
            edges.push_back({(double) a.x, (double) a.y, (double) b.x, (double) b.y, 1});
         else
            edges.push_back({(double) b.x, (double) b.y, (double) a.x, (double) a.y, -1});
      }
   Region r;
   for (int y = top; y < bottom; y++)
   {
      // Pixel centers.
      double cy = y + 0.5;
      std::vector<std::pair<double, int>> xs;
      for (const Edge &e : edges)
         if (cy >= e.y0 && cy < e.y1)
            xs.push_back({e.x0 + (cy - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), e.dir});
      std::sort(xs.begin(), xs.end());
      int winding = 0;
      for (size_t i = 0; i + 1 < xs.size(); i++)
      {
         winding += xs[i].second;
         bool inside = mode == WINDING ? winding != 0 : (i % 2) == 0;
         if (!inside)
            continue;
         int x0 = (int) std::ceil(xs[i].first - 0.5), x1 = (int) std::ceil(xs[i + 1].first - 0.5);
         if (x1 > x0)
            r.Add(RECT{x0, y, x1, y + 1});
      }
   }
   return r;
}

HRGN NewRegion(const Region &r)
{
   HRGN h = CreateRectRgn(0, 0, 0, 0);
   if (Region *dst = GetRegion(h))
      *dst = r;
   return h;
}

}  // namespace

HRGN WINAPI CreateRectRgn(INT left, INT top, INT right, INT bottom)
{
   RECT r = {left, top, right, bottom};
   return (HRGN) AddGdiObject(new GdiRegion(Region(r)));
}

HRGN WINAPI CreateRectRgnIndirect(const RECT *r)
{
   return CreateRectRgn(r->left, r->top, r->right, r->bottom);
}

INT WINAPI CombineRgn(HRGN dest, HRGN a, HRGN b, INT mode)
{
   Region *d = GetRegion(dest), *ra = GetRegion(a), *rb = GetRegion(b);
   if (d == nullptr || ra == nullptr || (mode != RGN_COPY && rb == nullptr))
      return ERROR;
   Region result = *ra;
   switch (mode)
   {
   case RGN_AND:  result.Intersect(*rb); break;
   case RGN_OR:   result.Add(*rb); break;
   case RGN_DIFF: result.Subtract(*rb); break;
   case RGN_XOR:
   {
      Region both = *ra;
      both.Intersect(*rb);
      result.Add(*rb);
      result.Subtract(both);
      break;
   }
   case RGN_COPY: break;
   default:       return ERROR;
   }
   *d = std::move(result);
   return Complexity(*d);
}

INT WINAPI OffsetRgn(HRGN hrgn, INT dx, INT dy)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr)
      return ERROR;
   r->Offset(dx, dy);
   return Complexity(*r);
}

INT WINAPI GetRgnBox(HRGN hrgn, RECT *rect)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr || rect == nullptr)
      return ERROR;
   *rect = r->Bounds();
   return Complexity(*r);
}

BOOL WINAPI PtInRegion(HRGN hrgn, INT x, INT y)
{
   Region *r = GetRegion(hrgn);
   return r && r->Contains(x, y);
}

BOOL WINAPI SetRectRgn(HRGN hrgn, INT left, INT top, INT right, INT bottom)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr)
      return FALSE;
   r->Clear();
   r->Add(RECT{left, top, right, bottom});
   return TRUE;
}

HRGN WINAPI ExtCreateRegion(const XFORM *xform, DWORD size, const RGNDATA *data)
{
   if (data == nullptr || size < sizeof(RGNDATAHEADER) || data->rdh.iType != RDH_RECTANGLES)
   {
      SetLastError(ERROR_INVALID_PARAMETER);
      return nullptr;
   }
   Region r;
   const RECT *rects = (const RECT *) data->Buffer;
   for (DWORD i = 0; i < data->rdh.nCount; i++)
   {
      RECT rc = rects[i];
      if (xform)
      {
         // Translation and scale; rotations would make a non-rectangular region.
         rc = {(LONG) (rc.left * xform->eM11 + xform->eDx), (LONG) (rc.top * xform->eM22 + xform->eDy),
               (LONG) (rc.right * xform->eM11 + xform->eDx), (LONG) (rc.bottom * xform->eM22 + xform->eDy)};
      }
      if (rc.left < rc.right && rc.top < rc.bottom)
         r.Add(rc);
   }
   return NewRegion(r);
}

DWORD WINAPI GetRegionData(HRGN hrgn, DWORD size, RGNDATA *data)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr)
      return 0;
   DWORD need = sizeof(RGNDATAHEADER) + (DWORD) (r->Rects().size() * sizeof(RECT));
   if (data == nullptr)
      return need;
   if (size < need)
      return 0;
   data->rdh.dwSize = sizeof(RGNDATAHEADER);
   data->rdh.iType = RDH_RECTANGLES;
   data->rdh.nCount = (DWORD) r->Rects().size();
   data->rdh.nRgnSize = (DWORD) (r->Rects().size() * sizeof(RECT));
   data->rdh.rcBound = r->Bounds();
   memcpy(data->Buffer, r->Rects().data(), r->Rects().size() * sizeof(RECT));
   return need;
}

HRGN WINAPI CreatePolygonRgn(const POINT *points, INT count, INT mode)
{
   if (points == nullptr || count < 2)
      return CreateRectRgn(0, 0, 0, 0);
   return NewRegion(PolygonRegion(points, &count, 1, mode));
}

HRGN WINAPI CreatePolyPolygonRgn(const POINT *points, const INT *counts, INT polygons, INT mode)
{
   if (points == nullptr || counts == nullptr || polygons <= 0)
      return CreateRectRgn(0, 0, 0, 0);
   return NewRegion(PolygonRegion(points, counts, polygons, mode));
}

HRGN WINAPI CreateRoundRectRgn(INT left, INT top, INT right, INT bottom, INT ew, INT eh)
{
   if (left > right)
      std::swap(left, right);
   if (top > bottom)
      std::swap(top, bottom);
   ew = std::min(std::abs(ew), right - left);
   eh = std::min(std::abs(eh), bottom - top);
   Region r;
   if (ew < 2 || eh < 2)
   {
      r.Add(RECT{left, top, right, bottom});
      return NewRegion(r);
   }
   // Each row's span: the corner ellipses' inset where the row is in a corner.
   double rx = ew / 2.0, ry = eh / 2.0;
   for (int y = top; y < bottom; y++)
   {
      double cy = y + 0.5;
      double dy = 0;
      if (cy < top + ry)
         dy = top + ry - cy;
      else if (cy > bottom - ry)
         dy = cy - (bottom - ry);
      double inset = dy > 0 ? rx - rx * std::sqrt(std::max(0.0, 1.0 - (dy / ry) * (dy / ry))) : 0;
      int x0 = left + (int) std::lround(inset), x1 = right - (int) std::lround(inset);
      if (x1 > x0)
         r.Add(RECT{x0, y, x1, y + 1});
   }
   return NewRegion(r);
}

HRGN WINAPI CreateEllipticRgn(INT left, INT top, INT right, INT bottom)
{
   return CreateRoundRectRgn(left, top, right, bottom, right - left, bottom - top);
}

BOOL WINAPI FillRgn(HDC hdc, HRGN hrgn, HBRUSH brush)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr)
      return FALSE;
   for (const RECT &rect : r->Rects())
      FillRect(hdc, &rect, brush);
   return TRUE;
}

BOOL WINAPI FrameRgn(HDC hdc, HRGN hrgn, HBRUSH brush, INT width, INT height)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr || width <= 0 || height <= 0)
      return FALSE;
   // The frame: the region less itself shrunk by width and height.
   Region inner = *r;
   for (int dx : {-width, width})
   {
      Region s = *r;
      s.Offset(dx, 0);
      inner.Intersect(s);
   }
   for (int dy : {-height, height})
   {
      Region s = *r;
      s.Offset(0, dy);
      inner.Intersect(s);
   }
   Region frame = *r;
   frame.Subtract(inner);
   for (const RECT &rc : frame.Rects())
      FillRect(hdc, &rc, brush);
   return TRUE;
}

BOOL WINAPI InvertRgn(HDC hdc, HRGN hrgn)
{
   Region *r = GetRegion(hrgn);
   if (r == nullptr)
      return FALSE;
   for (const RECT &rc : r->Rects())
      InvertRect(hdc, &rc);
   return TRUE;
}
