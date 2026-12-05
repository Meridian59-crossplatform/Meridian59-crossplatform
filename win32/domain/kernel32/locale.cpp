/*
 * locale.cpp:  The locale: the user's (their language, from the environment)
 *   and its formats, and string comparison, by code point, with the case
 *   mapping of what code page 1252 reaches.
 */

#include "domain/text.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

using namespace w32;

namespace {

int Compare(DWORD flags, const std::basic_string<WCHAR> &a, const std::basic_string<WCHAR> &b)
{
   size_t n = std::min(a.size(), b.size());
   for (size_t i = 0; i < n; i++)
   {
      WCHAR x = a[i], y = b[i];
      if (flags & (NORM_IGNORECASE | LINGUISTIC_IGNORECASE))
         x = WideLower(x), y = WideLower(y);
      if (x != y)
         return x < y ? CSTR_LESS_THAN : CSTR_GREATER_THAN;
   }
   if (a.size() != b.size())
      return a.size() < b.size() ? CSTR_LESS_THAN : CSTR_GREATER_THAN;
   return CSTR_EQUAL;
}

std::basic_string<WCHAR> Counted(LPCWSTR s, INT length)
{
   if (length < 0)
   {
      length = 0;
      while (s[length])
         length++;
   }
   return std::basic_string<WCHAR>(s, length);
}

}  // namespace

INT WINAPI CompareStringW(LCID, DWORD flags, LPCWSTR a, INT alen, LPCWSTR b, INT blen)
{
   if (a == nullptr || b == nullptr)
   {
      SetLastError(ERROR_INVALID_PARAMETER);
      return 0;
   }
   return Compare(flags, Counted(a, alen), Counted(b, blen));
}

INT WINAPI CompareStringA(LCID, DWORD flags, LPCSTR a, INT alen, LPCSTR b, INT blen)
{
   if (a == nullptr || b == nullptr)
   {
      SetLastError(ERROR_INVALID_PARAMETER);
      return 0;
   }
   return Compare(flags, AnsiToWide(a, alen), AnsiToWide(b, blen));
}

LCID WINAPI GetUserDefaultLCID(void)
{
   return MAKELCID(UserLanguage(), SORT_DEFAULT);
}

LANGID WINAPI GetUserDefaultLangID(void)
{
   return UserLanguage();
}

LCID WINAPI GetThreadLocale(void)
{
   return GetUserDefaultLCID();
}

BOOL WINAPI IsValidLocale(LCID lcid, DWORD)
{
   return PRIMARYLANGID(LANGIDFROMLCID(lcid)) != LANG_NEUTRAL || lcid == LOCALE_SYSTEM_DEFAULT ||
          lcid == LOCALE_USER_DEFAULT;
}

INT WINAPI GetLocaleInfoW(LCID lcid, LCTYPE type, LPWSTR buffer, INT size)
{
   (void) lcid;
   // The user's locale (resources' language): English, German or Portuguese.
   WORD lang = PRIMARYLANGID(UserLanguage());
   bool comma_decimal = lang == LANG_GERMAN || lang == LANG_PORTUGUESE;
   const char *value = nullptr;
   char number[16];
   switch (type & ~(LOCALE_NOUSEROVERRIDE | LOCALE_USE_CP_ACP | LOCALE_RETURN_NUMBER))
   {
   case LOCALE_SDECIMAL:      value = comma_decimal ? "," : "."; break;
   case LOCALE_STHOUSAND:     value = comma_decimal ? "." : ","; break;
   case LOCALE_SGROUPING:     value = "3;0"; break;
   case LOCALE_IDIGITS:       value = "2"; break;
   case LOCALE_ILZERO:        value = "1"; break;
   case LOCALE_INEGNUMBER:    value = "1"; break;
   case LOCALE_SNEGATIVESIGN: value = "-"; break;
   case LOCALE_SPOSITIVESIGN: value = ""; break;
   case LOCALE_SLIST:         value = comma_decimal ? ";" : ","; break;
   case LOCALE_IMEASURE:      value = lang == LANG_ENGLISH ? "1" : "0"; break;
   case LOCALE_SDATE:         value = lang == LANG_GERMAN ? "." : "/"; break;
   case LOCALE_STIME:         value = ":"; break;
   case LOCALE_SSHORTDATE:
      value = lang == LANG_GERMAN ? "dd.MM.yyyy" : lang == LANG_PORTUGUESE ? "dd/MM/yyyy" : "M/d/yyyy";
      break;
   case LOCALE_SLONGDATE:       value = lang == LANG_ENGLISH ? "dddd, MMMM d, yyyy" : "dddd, d. MMMM yyyy"; break;
   case LOCALE_STIMEFORMAT:     value = lang == LANG_ENGLISH ? "h:mm:ss tt" : "HH:mm:ss"; break;
   case LOCALE_S1159:           value = lang == LANG_ENGLISH ? "AM" : ""; break;
   case LOCALE_S2359:           value = lang == LANG_ENGLISH ? "PM" : ""; break;
   case LOCALE_IFIRSTDAYOFWEEK: value = lang == LANG_ENGLISH ? "6" : "0"; break;
   case LOCALE_ILANGUAGE:
      snprintf(number, sizeof(number), "%04x", UserLanguage());
      value = number;
      break;
   default: SetLastError(ERROR_INVALID_FLAGS); return 0;
   }
   std::basic_string<WCHAR> w = AnsiToWide(value);
   INT need = (INT) w.size() + 1;
   if (size == 0)
      return need;
   if (buffer == nullptr || size < need)
   {
      SetLastError(ERROR_INSUFFICIENT_BUFFER);
      return 0;
   }
   memcpy(buffer, w.c_str(), need * sizeof(WCHAR));
   return need;
}

INT WINAPI GetLocaleInfoA(LCID lcid, LCTYPE type, LPSTR buffer, INT size)
{
   WCHAR w[128];
   INT n = GetLocaleInfoW(lcid, type, w, 128);
   if (n == 0)
      return 0;
   std::string a = WideToAnsi(w);
   if (size == 0)
      return (INT) a.size() + 1;
   if (buffer == nullptr || size < (INT) a.size() + 1)
   {
      SetLastError(ERROR_INSUFFICIENT_BUFFER);
      return 0;
   }
   memcpy(buffer, a.c_str(), a.size() + 1);
   return (INT) a.size() + 1;
}
