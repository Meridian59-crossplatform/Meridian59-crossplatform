/*
 * strings.cpp:  user32's string functions: wsprintf, Char* and IsChar*.  Case
 *   mapping and classification are Windows' for Latin-1 and Latin Extended-A
 *   (what code page 1252 reaches), whatever the C locale.
 */

#include "domain/text.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cwctype>

extern "C" int m59_vswprintf(unsigned short *buffer, size_t count, const unsigned short *format, va_list args);

namespace w32 {

namespace {

bool InLatin1Letters(WCHAR c)
{
   return c >= 0xC0 && c <= 0xFF && c != 0xD7 && c != 0xF7;
}

}  // namespace

static bool WideIsAlpha(WCHAR c)
{
   if (c < 0x80)
      return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
   if (c == 0xAA || c == 0xB5 || c == 0xBA || InLatin1Letters(c))
      return true;
   if (c < 0x100)
      return false;
   if (c <= 0x24F)
      return true;
   return iswalpha(c) != 0;
}

}  // namespace w32

using namespace w32;

/************************************************************************/
// wsprintf

INT WINAPIV wsprintfA(LPSTR buffer, LPCSTR format, ...)
{
   va_list ap;
   va_start(ap, format);
   INT n = wvsprintfA(buffer, format, ap);
   va_end(ap);
   return n;
}

INT WINAPIV wsprintfW(LPWSTR buffer, LPCWSTR format, ...)
{
   va_list args;
   va_start(args, format);
   INT r = wvsprintfW(buffer, format, args);
   va_end(args);
   return r;
}

INT WINAPI wvsprintfA(LPSTR buffer, LPCSTR format, va_list ap)
{
   // wsprintf writes at most 1024 characters.
   return vsnprintf(buffer, 1025, format, ap);
}

INT WINAPI wvsprintfW(LPWSTR buffer, LPCWSTR format, va_list args)
{
   // wsprintf's buffer is 1024 characters at most.
   return m59_vswprintf((unsigned short *) buffer, 1024, (const unsigned short *) format, args);
}

/************************************************************************/
// Char*

// A pointer argument whose high word is zero is one character (CharUpper's "single
// character" form).
static bool IsSingleChar(const void *p)
{
   return ((UINT_PTR) p >> 16) == 0;
}

LPSTR WINAPI CharUpperA(LPSTR s)
{
   if (IS_INTRESOURCE(s))
      return (LPSTR) (UINT_PTR) toupper((int) (UINT_PTR) s);
   for (char *p = s; *p; p++)
      *p = (char) toupper((unsigned char) *p);
   return s;
}

LPWSTR WINAPI CharUpperW(LPWSTR s)
{
   if (IsSingleChar(s))
      return (LPWSTR) (UINT_PTR) WideUpper((WCHAR) (UINT_PTR) s);
   for (LPWSTR p = s; *p; p++)
      *p = WideUpper(*p);
   return s;
}

LPSTR WINAPI CharLowerA(LPSTR s)
{
   if (IS_INTRESOURCE(s))
      return (LPSTR) (UINT_PTR) tolower((int) (UINT_PTR) s);
   for (char *p = s; *p; p++)
      *p = (char) tolower((unsigned char) *p);
   return s;
}

LPWSTR WINAPI CharLowerW(LPWSTR s)
{
   if (IsSingleChar(s))
      return (LPWSTR) (UINT_PTR) WideLower((WCHAR) (UINT_PTR) s);
   for (LPWSTR p = s; *p; p++)
      *p = WideLower(*p);
   return s;
}

DWORD WINAPI CharUpperBuffA(LPSTR s, DWORD length)
{
   if (s == nullptr)
      return 0;
   for (DWORD i = 0; i < length; i++)
   {
      WCHAR w;
      MultiByteToWideChar(CP_ACP, 0, &s[i], 1, &w, 1);
      w = WideUpper(w);
      WideCharToMultiByte(CP_ACP, 0, &w, 1, &s[i], 1, nullptr, nullptr);
   }
   return length;
}

DWORD WINAPI CharUpperBuffW(LPWSTR s, DWORD length)
{
   if (s == nullptr)
      return 0;
   for (DWORD i = 0; i < length; i++)
      s[i] = WideUpper(s[i]);
   return length;
}

DWORD WINAPI CharLowerBuffA(LPSTR s, DWORD length)
{
   if (s == nullptr)
      return 0;
   for (DWORD i = 0; i < length; i++)
   {
      WCHAR w;
      MultiByteToWideChar(CP_ACP, 0, &s[i], 1, &w, 1);
      w = WideLower(w);
      WideCharToMultiByte(CP_ACP, 0, &w, 1, &s[i], 1, nullptr, nullptr);
   }
   return length;
}

DWORD WINAPI CharLowerBuffW(LPWSTR s, DWORD length)
{
   if (s == nullptr)
      return 0;
   for (DWORD i = 0; i < length; i++)
      s[i] = WideLower(s[i]);
   return length;
}

LPSTR WINAPI CharNextA(LPCSTR s)
{
   return (LPSTR) (*s ? s + 1 : s);
}

LPWSTR WINAPI CharNextW(LPCWSTR s)
{
   return (LPWSTR) (*s ? s + 1 : s);
}

LPSTR WINAPI CharPrevA(LPCSTR start, LPCSTR s)
{
   // Code page 1252 has one byte per character.
   return (LPSTR) (s > start ? s - 1 : start);
}

LPWSTR WINAPI CharPrevW(LPCWSTR start, LPCWSTR s)
{
   return (LPWSTR) (s > start ? s - 1 : start);
}

/************************************************************************/
// IsChar*

static WCHAR ToWide(CHAR c)
{
   WCHAR w = 0;
   MultiByteToWideChar(CP_ACP, 0, &c, 1, &w, 1);
   return w;
}

BOOL WINAPI IsCharAlphaA(CHAR c)
{
   return isalpha((unsigned char) c) || (unsigned char) c >= 0xC0;
}

BOOL WINAPI IsCharAlphaW(WCHAR c)
{
   return WideIsAlpha(c);
}

BOOL WINAPI IsCharAlphaNumericA(CHAR c)
{
   return IsCharAlphaA(c) || isdigit((unsigned char) c);
}

BOOL WINAPI IsCharAlphaNumericW(WCHAR c)
{
   return WideIsAlpha(c) || (c >= '0' && c <= '9') || (c >= 0x100 && iswdigit(c));
}

BOOL WINAPI IsCharUpperA(CHAR c)
{
   return IsCharUpperW(ToWide(c));
}

BOOL WINAPI IsCharUpperW(WCHAR c)
{
   return WideIsAlpha(c) && WideLower(c) != c;
}

BOOL WINAPI IsCharLowerA(CHAR c)
{
   return IsCharLowerW(ToWide(c));
}

BOOL WINAPI IsCharLowerW(WCHAR c)
{
   return WideIsAlpha(c) && WideUpper(c) != c;
}
