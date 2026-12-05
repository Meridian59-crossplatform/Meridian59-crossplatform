/*
 * imm32.cpp:  The input method manager, without an input method editor, as with
 *   a keyboard layout that has none.
 */

#include "domain/win32.h"

#include <imm.h>

W32_EXPORT HIMC WINAPI ImmGetContext(HWND)
{
   return nullptr;
}

W32_EXPORT BOOL WINAPI ImmReleaseContext(HWND, HIMC)
{
   return TRUE;
}

W32_EXPORT HIMC WINAPI ImmAssociateContext(HWND, HIMC)
{
   return nullptr;
}

W32_EXPORT BOOL WINAPI ImmSetCompositionWindow(HIMC, COMPOSITIONFORM *)
{
   return FALSE;
}

W32_EXPORT BOOL WINAPI ImmSetCompositionFontW(HIMC, LOGFONTW *)
{
   return FALSE;
}

W32_EXPORT BOOL WINAPI ImmSetCompositionFontA(HIMC, LOGFONTA *)
{
   return FALSE;
}

W32_EXPORT LONG WINAPI ImmGetCompositionStringW(HIMC, DWORD, LPVOID, DWORD)
{
   return IMM_ERROR_GENERAL;
}

W32_EXPORT LONG WINAPI ImmGetCompositionStringA(HIMC, DWORD, LPVOID, DWORD)
{
   return IMM_ERROR_GENERAL;
}

W32_EXPORT BOOL WINAPI ImmIsIME(HKL)
{
   return FALSE;
}

W32_EXPORT BOOL WINAPI ImmGetOpenStatus(HIMC)
{
   return FALSE;
}

W32_EXPORT BOOL WINAPI ImmSetOpenStatus(HIMC, BOOL)
{
   return FALSE;
}

W32_EXPORT BOOL WINAPI ImmNotifyIME(HIMC, DWORD, DWORD, DWORD)
{
   return FALSE;
}

W32_EXPORT HWND WINAPI ImmGetDefaultIMEWnd(HWND)
{
   return nullptr;
}
