/*
 * advapi32.cpp:  advapi32's registry functions, over a registry without keys.
 */

#include "domain/win32.h"

// The registry: empty and read-only.
LSTATUS WINAPI RegOpenKeyExA(HKEY, LPCSTR, DWORD, REGSAM, PHKEY key)
{
   if (key)
      *key = nullptr;
   return ERROR_FILE_NOT_FOUND;
}

LSTATUS WINAPI RegOpenKeyExW(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY key)
{
   if (key)
      *key = nullptr;
   return ERROR_FILE_NOT_FOUND;
}

LSTATUS WINAPI RegOpenKeyA(HKEY key, LPCSTR subkey, PHKEY result)
{
   return RegOpenKeyExA(key, subkey, 0, KEY_ALL_ACCESS, result);
}

LSTATUS WINAPI RegOpenKeyW(HKEY key, LPCWSTR subkey, PHKEY result)
{
   return RegOpenKeyExW(key, subkey, 0, KEY_ALL_ACCESS, result);
}

LSTATUS WINAPI RegCreateKeyExA(HKEY, LPCSTR, DWORD, LPSTR, DWORD, REGSAM, SECURITY_ATTRIBUTES *, PHKEY key, DWORD *)
{
   if (key)
      *key = nullptr;
   return ERROR_ACCESS_DENIED;
}

LSTATUS WINAPI RegCreateKeyExW(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM, SECURITY_ATTRIBUTES *, PHKEY key, DWORD *)
{
   if (key)
      *key = nullptr;
   return ERROR_ACCESS_DENIED;
}

LSTATUS WINAPI RegQueryValueExA(HKEY, LPCSTR, DWORD *, DWORD *, BYTE *, DWORD *)
{
   return ERROR_FILE_NOT_FOUND;
}

LSTATUS WINAPI RegQueryValueExW(HKEY, LPCWSTR, DWORD *, DWORD *, BYTE *, DWORD *)
{
   return ERROR_FILE_NOT_FOUND;
}

LSTATUS WINAPI RegSetValueExA(HKEY, LPCSTR, DWORD, DWORD, const BYTE *, DWORD)
{
   return ERROR_ACCESS_DENIED;
}

LSTATUS WINAPI RegSetValueExW(HKEY, LPCWSTR, DWORD, DWORD, const BYTE *, DWORD)
{
   return ERROR_ACCESS_DENIED;
}

LSTATUS WINAPI RegCloseKey(HKEY)
{
   return ERROR_SUCCESS;
}
