/*
 * text.cpp:  The layer's character sets: conversions between Windows-1252 (the
 *   ANSI code page), UTF-16 and UTF-8, case mapping of what code page 1252
 *   reaches, string arguments that may be atoms, and the user's language.
 */

#include "domain/text.h"

#include <cstdlib>
#include <cstring>
#include <cwctype>

namespace w32 {

namespace {

// Windows-1252 0x80-0x9F; the rest of 0x00-0xFF is Latin-1.
const char16_t kHigh[32] = {0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
                            0x2039, 0x0152, 0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
                            0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};

size_t WideLength(const WCHAR *s)
{
   size_t n = 0;
   while (s[n])
      n++;
   return n;
}

}  // namespace

char32_t AnsiToCodepoint(unsigned char c)
{
   return (c >= 0x80 && c < 0xA0) ? kHigh[c - 0x80] : c;
}

int CodepointToAnsi(char32_t cp)
{
   if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF))
      return (int) cp;
   for (int i = 0; i < 32; i++)
      if ((char32_t) kHigh[i] == cp)
         return 0x80 + i;
   return -1;
}

void AppendUtf8(std::string &out, char32_t cp)
{
   if (cp < 0x80)
      out += (char) cp;
   else if (cp < 0x800)
   {
      out += (char) (0xC0 | (cp >> 6));
      out += (char) (0x80 | (cp & 0x3F));
   }
   else if (cp < 0x10000)
   {
      out += (char) (0xE0 | (cp >> 12));
      out += (char) (0x80 | ((cp >> 6) & 0x3F));
      out += (char) (0x80 | (cp & 0x3F));
   }
   else
   {
      out += (char) (0xF0 | (cp >> 18));
      out += (char) (0x80 | ((cp >> 12) & 0x3F));
      out += (char) (0x80 | ((cp >> 6) & 0x3F));
      out += (char) (0x80 | (cp & 0x3F));
   }
}

// Next code point of utf8 from i (advanced); U+FFFD for malformed input.
char32_t NextCodepoint(const std::string &s, size_t &i)
{
   unsigned char c = (unsigned char) s[i++];
   int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
   char32_t cp = extra == 3 ? c & 0x07 : extra == 2 ? c & 0x0F : extra == 1 ? c & 0x1F : c;
   if (c >= 0x80 && extra == 0)
      return 0xFFFD;
   for (int k = 0; k < extra; k++)
   {
      if (i >= s.size() || ((unsigned char) s[i] & 0xC0) != 0x80)
         return 0xFFFD;
      cp = (cp << 6) | ((unsigned char) s[i++] & 0x3F);
   }
   return cp;
}

std::string AnsiToUtf8(const char *text, int length)
{
   std::string out;
   if (text == nullptr)
      return out;
   if (length < 0)
      length = (int) strlen(text);
   for (int i = 0; i < length; i++)
      AppendUtf8(out, AnsiToCodepoint((unsigned char) text[i]));
   return out;
}

std::string Utf8ToAnsi(const std::string &utf8)
{
   std::string out;
   for (size_t i = 0; i < utf8.size();)
   {
      int c = CodepointToAnsi(NextCodepoint(utf8, i));
      out += c < 0 ? '?' : (char) c;
   }
   return out;
}

std::string WideToAnsi(const WCHAR *s, int length)
{
   if (s == nullptr)
      return {};
   if (length < 0)
      length = (int) WideLength(s);
   std::string out(length, '\0');
   int n = WideCharToMultiByte(CP_ACP, 0, s, length, out.data(), length, nullptr, nullptr);
   out.resize(n > 0 ? n : 0);
   return out;
}

std::basic_string<WCHAR> AnsiToWide(const char *s, int length)
{
   if (s == nullptr)
      return {};
   if (length < 0)
      length = (int) strlen(s);
   std::basic_string<WCHAR> out(length, 0);
   int n = MultiByteToWideChar(CP_ACP, 0, s, length, out.data(), length);
   out.resize(n > 0 ? n : 0);
   return out;
}

AnsiArg::AnsiArg(LPCWSTR s)
{
   if (IS_INTRESOURCE(s))
      atom_ = (ULONG_PTR) s;
   else
      text_ = WideToAnsi(s);
}

WCHAR WideUpper(WCHAR c)
{
   if (c < 0x80)
      return (c >= 'a' && c <= 'z') ? (WCHAR) (c - 32) : c;
   if (c == 0xB5)
      return 0x39C;
   if (c == 0xFF)
      return 0x178;
   if (c >= 0xE0 && c <= 0xFE && c != 0xF7)
      return (WCHAR) (c - 32);
   if (c < 0x100)
      return c;
   if (c == 0x131)
      return 'I';
   if (c == 0x17F)
      return 'S';
   // Latin Extended-A: pairs, upper case first, shifted by one in 0x139-0x148 and
   // 0x179-0x17E.
   if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
      return (c & 1) ? (WCHAR) (c - 1) : c;
   if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
      return (c & 1) ? c : (WCHAR) (c - 1);
   return (WCHAR) towupper(c);
}

WCHAR WideLower(WCHAR c)
{
   if (c < 0x80)
      return (c >= 'A' && c <= 'Z') ? (WCHAR) (c + 32) : c;
   if (c >= 0xC0 && c <= 0xDE && c != 0xD7)
      return (WCHAR) (c + 32);
   if (c < 0x100)
      return c;
   if (c == 0x130)
      return 'i';
   if (c == 0x178)
      return 0xFF;
   if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
      return (c & 1) ? c : (WCHAR) (c + 1);
   if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
      return (c & 1) ? (WCHAR) (c + 1) : c;
   return (WCHAR) towlower(c);
}

WORD UserLanguage()
{
   static WORD lang = [] {
      const char *env = getenv("LC_ALL");
      if (env == nullptr || *env == 0)
         env = getenv("LC_MESSAGES");
      if (env == nullptr || *env == 0)
         env = getenv("LANG");
      std::string l = env ? env : "";
      if (l.rfind("de", 0) == 0)
         return (WORD) MAKELANGID(LANG_GERMAN, SUBLANG_GERMAN);
      if (l.rfind("pt", 0) == 0)
         return (WORD) MAKELANGID(LANG_PORTUGUESE, SUBLANG_PORTUGUESE_BRAZILIAN);
      return (WORD) MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
   }();
   return lang;
}

}  // namespace w32
