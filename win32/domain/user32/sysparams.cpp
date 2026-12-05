/*
 * sysparams.cpp:  System metrics and parameters (Windows' classic values, which
 *   the client's layout assumes), monitors and the display, and MessageBeep.
 */

#include "domain/host/host.h"
#include "domain/text.h"
#include "domain/user32/cursor.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

using namespace w32;

INT WINAPI GetSystemMetrics(INT index)
{
   RECT screen = host::Get().ScreenRect(), work = host::Get().WorkArea();
   switch (index)
   {
   case SM_CXSCREEN:          return screen.right - screen.left;
   case SM_CYSCREEN:          return screen.bottom - screen.top;
   case SM_CXVIRTUALSCREEN:   return screen.right - screen.left;
   case SM_CYVIRTUALSCREEN:   return screen.bottom - screen.top;
   case SM_XVIRTUALSCREEN:
   case SM_YVIRTUALSCREEN:    return 0;
   case SM_CXFULLSCREEN:      return work.right - work.left;
   case SM_CYFULLSCREEN:      return work.bottom - work.top;
   case SM_CXMAXIMIZED:       return work.right - work.left;
   case SM_CYMAXIMIZED:       return work.bottom - work.top;
   case SM_CXVSCROLL:
   case SM_CYHSCROLL:         return 16;
   case SM_CYVSCROLL:
   case SM_CXHSCROLL:         return 16;
   case SM_CXHTHUMB:
   case SM_CYVTHUMB:          return 16;
   case SM_CYCAPTION:         return 19;
   case SM_CYSMCAPTION:       return 15;
   case SM_CYMENU:            return 19;
   case SM_CXBORDER:
   case SM_CYBORDER:          return 1;
   case SM_CXEDGE:
   case SM_CYEDGE:            return 2;
   case SM_CXDLGFRAME:
   case SM_CYDLGFRAME:        return 3;
   case SM_CXFRAME:
   case SM_CYFRAME:           return 4;
   case SM_CXICON:
   case SM_CYICON:            return kIconSize;
   case SM_CXSMICON:
   case SM_CYSMICON:          return 16;
   case SM_CXCURSOR:
   case SM_CYCURSOR:          return 32;
   case SM_CXDOUBLECLK:
   case SM_CYDOUBLECLK:       return 4;
   case SM_CXDRAG:
   case SM_CYDRAG:            return 4;
   case SM_CMOUSEBUTTONS:     return 3;
   case SM_MOUSEPRESENT:      return 1;
   case SM_MOUSEWHEELPRESENT: return 1;
   case SM_CMONITORS:         return 1;
   case SM_SWAPBUTTON:        return 0;
   case SM_CXMIN:             return 112;
   case SM_CYMIN:             return 27;
   case SM_CXMINTRACK:        return 112;
   case SM_CYMINTRACK:        return 27;
   case SM_CXMAXTRACK:        return screen.right - screen.left + 12;
   case SM_CYMAXTRACK:        return screen.bottom - screen.top + 12;
   default:                   break;
   }
   return 0;
}

BOOL WINAPI SystemParametersInfoA(UINT action, UINT param, PVOID out, UINT)
{
   switch (action)
   {
   case SPI_GETWORKAREA:
      if (out)
         *(RECT *) out = host::Get().WorkArea();
      return TRUE;
   case SPI_GETNONCLIENTMETRICS:
   {
      auto *m = (NONCLIENTMETRICSA *) out;
      if (m == nullptr)
         return FALSE;
      UINT size = m->cbSize;
      memset(m, 0, sizeof(*m));
      m->cbSize = size;
      m->iBorderWidth = 1;
      m->iScrollWidth = m->iScrollHeight = 16;
      m->iCaptionWidth = m->iCaptionHeight = 18;
      m->iMenuWidth = m->iMenuHeight = 18;
      m->iSmCaptionWidth = m->iSmCaptionHeight = 14;
      // Windows 11's fonts: Segoe UI 9 points, all of them.
      LOGFONTA lf = {};
      lf.lfHeight = -12;
      lf.lfWeight = FW_NORMAL;
      lf.lfCharSet = DEFAULT_CHARSET;
      strcpy(lf.lfFaceName, "Segoe UI");
      m->lfMenuFont = m->lfStatusFont = m->lfMessageFont = m->lfSmCaptionFont = m->lfCaptionFont = lf;
      return TRUE;
   }
   case SPI_GETKEYBOARDDELAY:
      if (out)
         *(INT *) out = 1;
      return TRUE;
   case SPI_GETKEYBOARDSPEED:
      if (out)
         *(DWORD *) out = 31;
      return TRUE;
   case SPI_GETMOUSESPEED:
      if (out)
         *(INT *) out = 10;
      return TRUE;
   case SPI_GETWHEELSCROLLLINES:
      if (out)
         *(UINT *) out = 3;
      return TRUE;
   case SPI_GETSCREENSAVEACTIVE:
      if (out)
         *(BOOL *) out = FALSE;
      return TRUE;
   case SPI_SETSCREENSAVEACTIVE:
   case SPI_SETKEYBOARDSPEED:
   case SPI_SETKEYBOARDDELAY:    return TRUE;
   default:                      break;
   }
   (void) param;
   return FALSE;
}

static void FontAtoW(const LOGFONTA &a, LOGFONTW *w)
{
   memcpy(w, &a, offsetof(LOGFONTA, lfFaceName));
   std::basic_string<WCHAR> face = AnsiToWide(a.lfFaceName);
   memset(w->lfFaceName, 0, sizeof(w->lfFaceName));
   memcpy(w->lfFaceName, face.data(), std::min(face.size(), (size_t) LF_FACESIZE - 1) * sizeof(WCHAR));
}

BOOL WINAPI SystemParametersInfoW(UINT action, UINT param, LPVOID out, UINT ini)
{
   switch (action)
   {
   case SPI_GETNONCLIENTMETRICS:
   {
      auto *w = (NONCLIENTMETRICSW *) out;
      if (w == nullptr)
         return FALSE;
      NONCLIENTMETRICSA a = {};
      a.cbSize = sizeof(a);
      if (!SystemParametersInfoA(action, sizeof(a), &a, ini))
         return FALSE;
      UINT size = w->cbSize;
      memset(w, 0, sizeof(*w));
      w->cbSize = size;
      w->iBorderWidth = a.iBorderWidth;
      w->iScrollWidth = a.iScrollWidth;
      w->iScrollHeight = a.iScrollHeight;
      w->iCaptionWidth = a.iCaptionWidth;
      w->iCaptionHeight = a.iCaptionHeight;
      w->iSmCaptionWidth = a.iSmCaptionWidth;
      w->iSmCaptionHeight = a.iSmCaptionHeight;
      w->iMenuWidth = a.iMenuWidth;
      w->iMenuHeight = a.iMenuHeight;
      FontAtoW(a.lfCaptionFont, &w->lfCaptionFont);
      FontAtoW(a.lfSmCaptionFont, &w->lfSmCaptionFont);
      FontAtoW(a.lfMenuFont, &w->lfMenuFont);
      FontAtoW(a.lfStatusFont, &w->lfStatusFont);
      FontAtoW(a.lfMessageFont, &w->lfMessageFont);
      return TRUE;
   }
   case SPI_GETICONTITLELOGFONT:
   {
      if (out == nullptr)
         return FALSE;
      NONCLIENTMETRICSA a = {};
      a.cbSize = sizeof(a);
      SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(a), &a, 0);
      FontAtoW(a.lfMessageFont, (LOGFONTW *) out);
      return TRUE;
   }
   case SPI_GETKEYBOARDCUES:
   case SPI_GETFLATMENU:
   case SPI_GETGRADIENTCAPTIONS:
   case SPI_GETCOMBOBOXANIMATION:
   case SPI_GETLISTBOXSMOOTHSCROLLING:
   case SPI_GETHOTTRACKING:
   case SPI_GETMENUANIMATION:
   case SPI_GETTOOLTIPANIMATION:
   case SPI_GETSELECTIONFADE:
   case SPI_GETUIEFFECTS:
   case SPI_GETCLIENTAREAANIMATION:
      // The classic, plain behaviour: no cues hidden, no animation.
      if (out == nullptr)
         return FALSE;
      *(BOOL *) out = action == SPI_GETKEYBOARDCUES;
      return TRUE;
   case SPI_GETFONTSMOOTHING:
      if (out)
         *(BOOL *) out = TRUE;
      return out != nullptr;
   case SPI_GETFOCUSBORDERWIDTH:
   case SPI_GETFOCUSBORDERHEIGHT:
      if (out)
         *(UINT *) out = 1;
      return out != nullptr;
   case SPI_GETCARETWIDTH:
      if (out)
         *(DWORD *) out = 1;
      return out != nullptr;
   case SPI_GETMOUSEHOVERWIDTH:
   case SPI_GETMOUSEHOVERHEIGHT:
      if (out)
         *(UINT *) out = 4;
      return out != nullptr;
   case SPI_GETMOUSEHOVERTIME:
      if (out)
         *(UINT *) out = 400;
      return out != nullptr;
   case SPI_GETDRAGFULLWINDOWS:
      if (out)
         *(BOOL *) out = TRUE;
      return out != nullptr;
   default: break;
   }
   return SystemParametersInfoA(action, param, out, ini);
}

/************************************************************************/
// Monitors: one, the primary screen.

static HMONITOR TheMonitor()
{
   return (HMONITOR) (UINT_PTR) 0x12340000;
}

HMONITOR WINAPI MonitorFromWindow(HWND, DWORD)
{
   return TheMonitor();
}

HMONITOR WINAPI MonitorFromPoint(POINT, DWORD)
{
   return TheMonitor();
}

HMONITOR WINAPI MonitorFromRect(const RECT *, DWORD)
{
   return TheMonitor();
}

BOOL WINAPI GetMonitorInfoA(HMONITOR monitor, MONITORINFO *info)
{
   if (monitor != TheMonitor() || info == nullptr)
      return FALSE;
   info->rcMonitor = host::Get().ScreenRect();
   info->rcWork = host::Get().WorkArea();
   info->dwFlags = MONITORINFOF_PRIMARY;
   if (info->cbSize >= sizeof(MONITORINFOEXA))
      strcpy(((MONITORINFOEXA *) info)->szDevice, "\\\\.\\DISPLAY1");
   return TRUE;
}

BOOL WINAPI GetMonitorInfoW(HMONITOR monitor, MONITORINFO *info)
{
   if (info == nullptr)
      return FALSE;
   if (info->cbSize >= sizeof(MONITORINFOEXW))
   {
      MONITORINFOEXA a = {};
      a.cbSize = sizeof(a);
      if (!GetMonitorInfoA(monitor, (MONITORINFO *) &a))
         return FALSE;
      auto *w = (MONITORINFOEXW *) info;
      w->rcMonitor = a.rcMonitor;
      w->rcWork = a.rcWork;
      w->dwFlags = a.dwFlags;
      std::basic_string<WCHAR> device = AnsiToWide(a.szDevice);
      lstrcpynW(w->szDevice, device.c_str(), CCHDEVICENAME);
      return TRUE;
   }
   return GetMonitorInfoA(monitor, info);
}

BOOL WINAPI EnumDisplaySettingsA(LPCSTR, DWORD mode, DEVMODEA *dm)
{
   // The current mode only.
   if (dm == nullptr || (mode != ENUM_CURRENT_SETTINGS && mode != ENUM_REGISTRY_SETTINGS && mode != 0))
      return FALSE;
   RECT screen = host::Get().ScreenRect();
   WORD size = dm->dmSize;
   memset(dm, 0, sizeof(*dm));
   dm->dmSize = size ? size : sizeof(*dm);
   dm->dmPelsWidth = screen.right - screen.left;
   dm->dmPelsHeight = screen.bottom - screen.top;
   dm->dmBitsPerPel = 32;
   dm->dmDisplayFrequency = 60;
   dm->dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
   return TRUE;
}

UINT WINAPI GetDpiForWindow(HWND hwnd)
{
   return IsWindow(hwnd) ? 96 : 0;
}

BOOL WINAPI MessageBeep(UINT)
{
   host::Get().Beep();
   return TRUE;
}
