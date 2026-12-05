/*
 * strings.cpp:  kernel32's string functions: conversion between code pages
 *   (CP_ACP is Windows-1252, CP_UTF8 is UTF-8) and lstr*.
 */

#include "domain/text.h"

#include <cstring>
#include <string>
#include <strings.h>
#include <algorithm>

using namespace w32;

/************************************************************************/
// Code pages: CP_ACP is Windows-1252; CP_UTF8 is UTF-8.

INT WINAPI MultiByteToWideChar(UINT codepage, DWORD, LPCSTR src, INT src_len, LPWSTR dst, INT dst_len)
{
   if (src == nullptr)
      return 0;
   if (src_len < 0)
      src_len = (INT) strlen(src) + 1;
   std::u16string out;
   if (codepage == CP_UTF8)
   {
      std::string s(src, src_len);
      for (size_t i = 0; i < s.size();)
      {
         char32_t cp = NextCodepoint(s, i);
         if (cp >= 0x10000)
         {
            cp -= 0x10000;
            out += (char16_t) (0xD800 + (cp >> 10));
            out += (char16_t) (0xDC00 + (cp & 0x3FF));
         }
         else
            out += (char16_t) cp;
      }
   }
   else
      for (INT i = 0; i < src_len; i++)
         out += (char16_t) AnsiToCodepoint((unsigned char) src[i]);
   if (dst_len == 0)
      return (INT) out.size();
   if ((INT) out.size() > dst_len)
   {
      SetLastError(ERROR_INSUFFICIENT_BUFFER);
      return 0;
   }
   std::copy(out.begin(), out.end(), dst);   // not terminated, as the lengths say
   return (INT) out.size();
}

INT WINAPI WideCharToMultiByte(UINT codepage, DWORD, LPCWSTR src, INT src_len, LPSTR dst, INT dst_len,
                               LPCSTR default_char, BOOL *used_default)
{
   if (src == nullptr)
      return 0;
   if (src_len < 0)
   {
      src_len = 0;
      while (src[src_len])
         src_len++;
      src_len++;
   }
   std::string out;
   bool defaulted = false;
   for (INT i = 0; i < src_len; i++)
   {
      char32_t cp = src[i];
      if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < src_len)
         cp = 0x10000 + ((cp - 0xD800) << 10) + (src[++i] - 0xDC00);
      if (codepage == CP_UTF8)
         AppendUtf8(out, cp);
      else
      {
         int c = CodepointToAnsi(cp);
         if (c < 0)
         {
            out += default_char ? *default_char : '?';
            defaulted = true;
         }
         else
            out += (char) c;
      }
   }
   if (used_default)
      *used_default = defaulted;
   if (dst_len == 0)
      return (INT) out.size();
   if ((INT) out.size() > dst_len)
   {
      SetLastError(ERROR_INSUFFICIENT_BUFFER);
      return 0;
   }
   std::copy(out.begin(), out.end(), dst);   // not terminated, as the lengths say
   return (INT) out.size();
}

UINT WINAPI GetACP(void)
{
   return 1252;
}

/************************************************************************/
// lstr*

INT WINAPI lstrlenA(LPCSTR s)
{
   return s ? (INT) strlen(s) : 0;
}

INT WINAPI lstrlenW(LPCWSTR s)
{
   if (s == nullptr)
      return 0;
   INT n = 0;
   while (s[n])
      n++;
   return n;
}

LPSTR WINAPI lstrcpyA(LPSTR dst, LPCSTR src)
{
   return strcpy(dst, src ? src : "");
}

LPWSTR WINAPI lstrcpyW(LPWSTR dst, LPCWSTR src)
{
   if (dst == nullptr || src == nullptr)
      return nullptr;
   LPWSTR d = dst;
   while ((*d++ = *src++))
      ;
   return dst;
}

LPSTR WINAPI lstrcpynA(LPSTR dst, LPCSTR src, INT n)
{
   if (dst == nullptr || n <= 0)
      return dst;
   INT i = 0;
   if (src)
      for (; i < n - 1 && src[i]; i++)
         dst[i] = src[i];
   dst[i] = 0;
   return dst;
}

LPWSTR WINAPI lstrcpynW(LPWSTR dst, LPCWSTR src, INT n)
{
   // Copies at most n - 1 characters and always terminates (n > 0).
   if (dst == nullptr || n <= 0)
      return dst;
   INT i = 0;
   if (src)
      for (; i < n - 1 && src[i]; i++)
         dst[i] = src[i];
   dst[i] = 0;
   return dst;
}

LPSTR WINAPI lstrcatA(LPSTR dst, LPCSTR src)
{
   return strcat(dst, src ? src : "");
}

LPWSTR WINAPI lstrcatW(LPWSTR dst, LPCWSTR src)
{
   if (dst == nullptr || src == nullptr)
      return nullptr;
   lstrcpyW(dst + lstrlenW(dst), src);
   return dst;
}

INT WINAPI lstrcmpA(LPCSTR a, LPCSTR b)
{
   return strcmp(a ? a : "", b ? b : "");
}

INT WINAPI lstrcmpW(LPCWSTR a, LPCWSTR b)
{
   return CompareStringW(LOCALE_USER_DEFAULT, 0, a ? a : u"", -1, b ? b : u"", -1) - CSTR_EQUAL;
}

INT WINAPI lstrcmpiA(LPCSTR a, LPCSTR b)
{
   return strcasecmp(a ? a : "", b ? b : "");
}

INT WINAPI lstrcmpiW(LPCWSTR a, LPCWSTR b)
{
   return CompareStringW(LOCALE_USER_DEFAULT, NORM_IGNORECASE, a ? a : u"", -1, b ? b : u"", -1) - CSTR_EQUAL;
}
