/*
 * dwmapi.cpp:  DwmSetWindowAttribute: a window's dark mode, which is the
 *   toolkit's theme for the whole application.
 */

#include "domain/host/host.h"
#include "domain/user32/window.h"

#include <dwmapi.h>

using namespace w32;

// dwmapi.h declares it without DECLSPEC_IMPORT.
W32_EXPORT HRESULT WINAPI DwmSetWindowAttribute(HWND hwnd, DWORD attribute, LPCVOID value, DWORD size)
{
   if (GetWindowObject(hwnd) == nullptr)
      return E_HANDLE;
   if (attribute == DWMWA_USE_IMMERSIVE_DARK_MODE && value && size >= sizeof(BOOL))
   {
      // GTK themes are per application: the main window's choice is everyone's.
      host::Get().SetDarkTheme(*(const BOOL *) value != FALSE);
      return S_OK;
   }
   return E_INVALIDARG;
}
