/*
 * tabbedtext.cpp:  Text with tab stops: TabbedTextOut and GetTabbedTextExtent.
 *   After Wine's user32/text.c (LGPL 2.1+), drawn and measured with the layer's
 *   GDI.
 */

#include "domain/text.h"
#include "domain/win32.h"

#include <cstdlib>
#include <string>

using namespace w32;

// After Wine's user32/text.c TEXT_TabbedTextOut.
static LONG TabbedText(HDC hdc, INT x, INT y, LPCWSTR s, INT count, INT tab_count, const INT *tabs, INT origin,
                       bool display)
{
   if (s == nullptr || count == 0)
      return 0;
   if (tabs == nullptr)
      tab_count = 0;
   TEXTMETRICW tm;
   GetTextMetricsW(hdc, &tm);
   INT def_width;
   if (tab_count == 1)
   {
      def_width = *tabs;
      tab_count = 0;
   }
   else
      def_width = 8 * tm.tmAveCharWidth;
   int start = x;
   SIZE extent = {0, 0};
   while (count > 0)
   {
      int i, j;
      INT x0 = x;
      RECT r;
      r.left = x0;
      for (i = 0; i < count; i++)
         if (s[i] != '\t')
            break;
      for (j = i; j < count; j++)
         if (s[j] == '\t')
            break;
      GetTextExtentPointW(hdc, s + i, j - i, &extent);
      if (i)
      {
         for (; tab_count >= i; tabs++, tab_count--)
         {
            if (origin + abs(*tabs) > x)
            {
               if (tabs[i - 1] >= 0)
               {
                  x0 = origin + tabs[i - 1];
                  x = x0 + extent.cx;
                  break;
               }
               else if (origin - tabs[i - 1] - extent.cx > x)
               {
                  x = origin - tabs[i - 1];
                  x0 = x - extent.cx;
                  break;
               }
            }
         }
         if (tab_count < i && def_width > 0)
         {
            x0 = origin + ((x - origin) / def_width + i) * def_width;
            x = x0 + extent.cx;
         }
         else if (tab_count < i && def_width < 0)
         {
            x = origin + ((x - origin + extent.cx) / -def_width + i) * -def_width;
            x0 = x - extent.cx;
         }
      }
      else
         x += extent.cx;
      if (!extent.cy)
         extent.cy = tm.tmHeight;
      if (display)
      {
         r.top = y;
         r.right = x;
         r.bottom = y + extent.cy;
         ExtTextOutW(hdc, x0, y, GetBkMode(hdc) == OPAQUE ? ETO_OPAQUE : 0, &r, s + i, j - i, nullptr);
      }
      count -= j;
      s += j;
   }
   return MAKELONG(x - start, extent.cy);
}

LONG WINAPI TabbedTextOutW(HDC hdc, INT x, INT y, LPCWSTR s, INT count, INT tab_count, const INT *tabs, INT origin)
{
   if (count < 0 && s)
      count = lstrlenW(s);
   return TabbedText(hdc, x, y, s, count, tab_count, tabs, origin, true);
}

LONG WINAPI TabbedTextOutA(HDC hdc, INT x, INT y, LPCSTR s, INT count, INT tab_count, const INT *tabs, INT origin)
{
   std::basic_string<WCHAR> w = AnsiToWide(s, count);
   return TabbedText(hdc, x, y, s ? w.c_str() : nullptr, (INT) w.size(), tab_count, tabs, origin, true);
}

DWORD WINAPI GetTabbedTextExtentW(HDC hdc, LPCWSTR s, INT count, INT tab_count, const INT *tabs)
{
   if (count < 0 && s)
      count = lstrlenW(s);
   return (DWORD) TabbedText(hdc, 0, 0, s, count, tab_count, tabs, 0, false);
}

DWORD WINAPI GetTabbedTextExtentA(HDC hdc, LPCSTR s, INT count, INT tab_count, const INT *tabs)
{
   std::basic_string<WCHAR> w = AnsiToWide(s, count);
   return (DWORD) TabbedText(hdc, 0, 0, s ? w.c_str() : nullptr, (INT) w.size(), tab_count, tabs, 0, false);
}
