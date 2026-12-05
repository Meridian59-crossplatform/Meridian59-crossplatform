/*
 * syscolors.cpp:  The system colors (Windows 10's, what GetSysColor answers there,
 *   classic controls and all) and the stock brushes and pens made of them.
 */

#include "domain/gdi32/gdi.h"

namespace w32 {

namespace {

// Windows 10's colors (what GetSysColor answers there, classic controls and
// all), by COLOR_* index.
const COLORREF kSysColors[] = {
   RGB(200, 200, 200),   // COLOR_SCROLLBAR
   RGB(0, 0, 0),         // COLOR_BACKGROUND
   RGB(153, 180, 209),   // COLOR_ACTIVECAPTION
   RGB(191, 205, 219),   // COLOR_INACTIVECAPTION
   RGB(240, 240, 240),   // COLOR_MENU
   RGB(255, 255, 255),   // COLOR_WINDOW
   RGB(100, 100, 100),   // COLOR_WINDOWFRAME
   RGB(0, 0, 0),         // COLOR_MENUTEXT
   RGB(0, 0, 0),         // COLOR_WINDOWTEXT
   RGB(0, 0, 0),         // COLOR_CAPTIONTEXT
   RGB(180, 180, 180),   // COLOR_ACTIVEBORDER
   RGB(244, 247, 252),   // COLOR_INACTIVEBORDER
   RGB(171, 171, 171),   // COLOR_APPWORKSPACE
   RGB(0, 120, 215),     // COLOR_HIGHLIGHT
   RGB(255, 255, 255),   // COLOR_HIGHLIGHTTEXT
   RGB(240, 240, 240),   // COLOR_BTNFACE
   RGB(160, 160, 160),   // COLOR_BTNSHADOW
   RGB(109, 109, 109),   // COLOR_GRAYTEXT
   RGB(0, 0, 0),         // COLOR_BTNTEXT
   RGB(0, 0, 0),         // COLOR_INACTIVECAPTIONTEXT
   RGB(255, 255, 255),   // COLOR_BTNHIGHLIGHT
   RGB(105, 105, 105),   // COLOR_3DDKSHADOW
   RGB(227, 227, 227),   // COLOR_3DLIGHT
   RGB(0, 0, 0),         // COLOR_INFOTEXT
   RGB(255, 255, 225),   // COLOR_INFOBK
   RGB(181, 181, 181),   // 25 (unused)
   RGB(0, 102, 204),     // COLOR_HOTLIGHT
   RGB(185, 209, 234),   // COLOR_GRADIENTACTIVECAPTION
   RGB(215, 228, 242),   // COLOR_GRADIENTINACTIVECAPTION
   RGB(51, 153, 255),    // COLOR_MENUHILIGHT
   RGB(240, 240, 240),   // COLOR_MENUBAR
};

}  // namespace

// A pen of a system color (stock: DeleteObject leaves it).
HPEN SysColorPen(int index)
{
   static HPEN pens[COLOR_MENUBAR + 1];
   if (index < 0 || index > COLOR_MENUBAR)
      return (HPEN) GetStockObject(BLACK_PEN);
   if (pens[index] == nullptr)
   {
      pens[index] = CreatePen(PS_SOLID, 1, GetSysColor(index));
      if (GdiObject *o = GetGdiObject(pens[index]))
         o->stock = true;
   }
   return pens[index];
}

// The 50% gray checkerboard (0x55/0xAA rows): text-color and background-color pixels.
HBRUSH Brush55AA()
{
   static HBRUSH brush = [] {
      static const WORD pattern[] = {0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA};
      HBITMAP bitmap = CreateBitmap(8, 8, 1, 1, pattern);
      HBRUSH b = CreatePatternBrush(bitmap);
      if (GdiObject *o = GetGdiObject(b))
         o->stock = true;
      return b;
   }();
   return brush;
}

}  // namespace w32

using namespace w32;

DWORD WINAPI GetSysColor(INT index)
{
   if (index < 0 || index >= (INT) (sizeof(kSysColors) / sizeof(kSysColors[0])))
      return 0;
   return kSysColors[index];
}

HBRUSH WINAPI GetSysColorBrush(INT index)
{
   static HBRUSH brushes[sizeof(kSysColors) / sizeof(kSysColors[0])];
   if (index < 0 || index >= (INT) (sizeof(kSysColors) / sizeof(kSysColors[0])))
      return nullptr;
   if (brushes[index] == nullptr)
   {
      auto *b = new GdiBrush;
      b->color = kSysColors[index];
      b->sys_color = index;
      b->stock = true;
      brushes[index] = (HBRUSH) AddGdiObject(b);
   }
   return brushes[index];
}
