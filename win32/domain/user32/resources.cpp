/*
 * resources.cpp:  LoadString and LoadBitmap: string tables and bitmaps from a
 *   module's resources, and the OEM bitmaps (Windows' classic glyphs), drawn.
 */

#define OEMRESOURCE   // the OBM_* ids
#include "domain/kernel32/module.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

using namespace w32;

INT WINAPI LoadStringA(HINSTANCE instance, UINT id, LPSTR buffer, INT size)
{
   // String tables: block (id / 16) + 1 holds 16 counted UTF-16 strings.
   const BYTE *data;
   DWORD length;
   if (buffer == nullptr || size <= 0)
      return 0;
   buffer[0] = 0;
   if (!FindResourceData(instance, MAKEINTRESOURCEA((id >> 4) + 1), (LPCSTR) RT_STRING, &data, &length))
      return 0;
   const WORD *p = (const WORD *) data, *end = (const WORD *) (data + length);
   for (UINT i = 0; i < (id & 15) && p < end; i++)
      p += 1 + *p;
   if (p >= end || *p == 0)
      return 0;
   INT n = WideCharToMultiByte(CP_ACP, 0, (LPCWSTR) (p + 1), *p, buffer, size - 1, nullptr, nullptr);
   buffer[n] = 0;
   return n;
}

INT WINAPI LoadStringW(HINSTANCE instance, UINT id, LPWSTR buffer, INT size)
{
   // String tables: block (id / 16) + 1 holds 16 counted UTF-16 strings.  With
   // size 0, the buffer receives a pointer to the string in the resource.
   const BYTE *data;
   DWORD length;
   if (buffer == nullptr)
      return 0;
   if (!FindResourceData(instance, MAKEINTRESOURCEA((id >> 4) + 1), (LPCSTR) RT_STRING, &data, &length))
   {
      if (size > 0)
         buffer[0] = 0;
      return 0;
   }
   const WORD *p = (const WORD *) data, *end = (const WORD *) (data + length);
   for (UINT i = 0; i < (id & 15) && p < end; i++)
      p += 1 + *p;
   if (p >= end)
   {
      if (size > 0)
         buffer[0] = 0;
      return 0;
   }
   int n = *p;
   if (size == 0)
   {
      *(const WCHAR **) buffer = (const WCHAR *) (p + 1);
      return n;
   }
   n = std::min(n, size - 1);
   memcpy(buffer, p + 1, n * sizeof(WCHAR));
   buffer[n] = 0;
   return n;
}

HBITMAP WINAPI LoadBitmapA(HINSTANCE instance, LPCSTR name)
{
   const BYTE *data;
   DWORD size;
   if (!FindResourceData(instance, name, (LPCSTR) RT_BITMAP, &data, &size))
      return nullptr;
   // A packed DIB: header, color table, bits (bottom-up unless the height is negative).
   const BITMAPINFO *bi = (const BITMAPINFO *) data;
   const BITMAPINFOHEADER &h = bi->bmiHeader;
   int colors = h.biBitCount <= 8 ? (h.biClrUsed ? h.biClrUsed : 1 << h.biBitCount) : 0;
   const BYTE *bits = data + h.biSize + colors * sizeof(RGBQUAD) + ((h.biCompression == BI_BITFIELDS) ? 12 : 0);
   void *out = nullptr;
   HBITMAP bmp = CreateDIBSection(nullptr, bi, DIB_RGB_COLORS, &out, nullptr, 0);
   if (bmp == nullptr)
      return nullptr;
   int stride = ((h.biWidth * h.biBitCount + 31) / 32) * 4;
   memcpy(out, bits, std::min<size_t>((size_t) stride * abs(h.biHeight), size - (bits - data)));
   return bmp;
}

// The OEM bitmaps (LoadBitmap(NULL, OBM_*)): Windows' classic glyphs, drawn.
static HBITMAP OemBitmap(UINT id)
{
   UINT type = DFC_SCROLL, state;
   int size = GetSystemMetrics(SM_CXVSCROLL);
   switch (id)
   {
   case OBM_COMBO:    state = DFCS_SCROLLCOMBOBOX; break;
   case OBM_UPARROW:  state = DFCS_SCROLLUP; break;
   case OBM_DNARROW:  state = DFCS_SCROLLDOWN; break;
   case OBM_LFARROW:  state = DFCS_SCROLLLEFT; break;
   case OBM_RGARROW:  state = DFCS_SCROLLRIGHT; break;
   case OBM_UPARROWD: state = DFCS_SCROLLUP | DFCS_PUSHED; break;
   case OBM_DNARROWD: state = DFCS_SCROLLDOWN | DFCS_PUSHED; break;
   case OBM_LFARROWD: state = DFCS_SCROLLLEFT | DFCS_PUSHED; break;
   case OBM_RGARROWD: state = DFCS_SCROLLRIGHT | DFCS_PUSHED; break;
   case OBM_UPARROWI: state = DFCS_SCROLLUP | DFCS_INACTIVE; break;
   case OBM_DNARROWI: state = DFCS_SCROLLDOWN | DFCS_INACTIVE; break;
   case OBM_LFARROWI: state = DFCS_SCROLLLEFT | DFCS_INACTIVE; break;
   case OBM_RGARROWI: state = DFCS_SCROLLRIGHT | DFCS_INACTIVE; break;
   case OBM_CHECK:    type = DFC_MENU, state = DFCS_MENUCHECK, size = 13; break;
   case OBM_MNARROW:  type = DFC_MENU, state = DFCS_MENUARROW, size = 13; break;
   case OBM_CLOSE:    type = DFC_CAPTION, state = DFCS_CAPTIONCLOSE, size = GetSystemMetrics(SM_CYCAPTION) - 2; break;
   default:           return nullptr;
   }
   HDC screen = GetDC(nullptr);
   HBITMAP bitmap = CreateCompatibleBitmap(screen, size, size);
   ReleaseDC(nullptr, screen);
   HDC dc = CreateCompatibleDC(nullptr);
   HGDIOBJ old = SelectObject(dc, bitmap);
   RECT r = {0, 0, size, size};
   DrawFrameControl(dc, &r, type, state);
   SelectObject(dc, old);
   DeleteDC(dc);
   return bitmap;
}

HBITMAP WINAPI LoadBitmapW(HINSTANCE instance, LPCWSTR name)
{
   if (instance == nullptr && IS_INTRESOURCE(name))
      return OemBitmap(LOWORD(name));
   return LoadBitmapA(instance, AnsiArg(name).get());
}
