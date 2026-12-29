/*
 * text.h:  The layer's character sets: Windows-1252 (the ANSI code page, the
 *   client's text), UTF-16 (WCHAR, the W functions) and UTF-8 (the toolkits).
 */

#ifndef W32_DOMAIN_TEXT_H
#define W32_DOMAIN_TEXT_H

#include "domain/win32.h"

#include <string>

namespace w32 {

// A Windows-1252 character's code point; a code point's Windows-1252 character,
// or -1 if it has none.
char32_t AnsiToCodepoint(unsigned char c);
int CodepointToAnsi(char32_t cp);

// Appends cp to out as UTF-8.
void AppendUtf8(std::string &out, char32_t cp);
// Next code point of UTF-8 s from i (advanced); U+FFFD for malformed input.
char32_t NextCodepoint(const std::string &s, size_t &i);

// Windows-1252 to UTF-8, and back.
std::string AnsiToUtf8(const char *text, int length = -1);
std::string Utf8ToAnsi(const std::string &utf8);

std::string WideToAnsi(const WCHAR *s, int length = -1);
std::basic_string<WCHAR> AnsiToWide(const char *s, int length = -1);

// Case mapping of Latin-1 and Latin Extended-A, whatever the C locale.
WCHAR WideLower(WCHAR c);
WCHAR WideUpper(WCHAR c);

// A string argument that may be an atom or resource id (IS_INTRESOURCE): its ANSI
// form, kept alive for the call.
class AnsiArg
{
public:
   explicit AnsiArg(LPCWSTR s);
   LPCSTR get() const { return atom_ ? (LPCSTR) atom_ : text_.c_str(); }

private:
   ULONG_PTR atom_ = 0;
   std::string text_;
};

// The user's language (LANGID, from LANG): the locale's, and resources' unless the
// thread has its own (SetThreadUILanguage).
WORD UserLanguage();

}  // namespace w32

#endif
