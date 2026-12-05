/*
 * shlwapi.cpp:  shlwapi's string comparisons, by the thread's locale.
 */

#include "domain/win32.h"

#include <shlwapi.h>

int WINAPI StrCmpIW(LPCWSTR a, LPCWSTR b)
{
   return CompareStringW(GetThreadLocale(), NORM_IGNORECASE, a, -1, b, -1) - CSTR_EQUAL;
}

int WINAPI StrCmpNIW(LPCWSTR a, LPCWSTR b, int n)
{
   return CompareStringW(GetThreadLocale(), NORM_IGNORECASE, a, n, b, n) - CSTR_EQUAL;
}

int WINAPI StrCmpNW(LPCWSTR a, LPCWSTR b, int n)
{
   return CompareStringW(GetThreadLocale(), 0, a, n, b, n) - CSTR_EQUAL;
}
