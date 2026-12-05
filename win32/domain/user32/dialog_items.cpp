/*
 * dialog_items.cpp:  A dialog's items by ID: their text, numbers and check
 *   marks.
 */

#include "domain/win32.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <string>
#include <vector>

UINT WINAPI GetDlgItemTextA(HWND dialog, INT id, LPSTR text, INT size)
{
   if (text && size > 0)
      text[0] = 0;
   return (UINT) SendDlgItemMessageA(dialog, id, WM_GETTEXT, size, (LPARAM) text);
}

UINT WINAPI GetDlgItemTextW(HWND dialog, INT id, LPWSTR text, INT size)
{
   if (text == nullptr || size <= 0)
      return 0;
   text[0] = 0;
   HWND item = GetDlgItem(dialog, id);
   if (item == nullptr)
      return 0;
   int length = (int) SendMessageA(item, WM_GETTEXTLENGTH, 0, 0);
   std::string a(std::max(length, 0) + 1, '\0');
   int got = (int) SendMessageA(item, WM_GETTEXT, a.size(), (LPARAM) a.data());
   int n = MultiByteToWideChar(CP_ACP, 0, a.c_str(), std::max(got, 0), text, size - 1);
   text[n] = 0;
   return (UINT) n;
}

// The wchar_t (UTF-32 here) form the client's sources call (include/native/winuser.h).
W32_EXPORT UINT WINAPI GetDlgItemTextW(HWND dialog, INT id, wchar_t *text, INT size)
{
   if (text == nullptr || size <= 0)
      return 0;
   std::vector<WCHAR> w(size);
   UINT n = GetDlgItemTextW(dialog, id, w.data(), size);
   for (UINT i = 0; i < n; i++)
      text[i] = (wchar_t) w[i];
   text[n] = 0;
   return n;
}

BOOL WINAPI SetDlgItemTextA(HWND dialog, INT id, LPCSTR text)
{
   return (BOOL) SendDlgItemMessageA(dialog, id, WM_SETTEXT, 0, (LPARAM) text);
}

UINT WINAPI GetDlgItemInt(HWND dialog, INT id, BOOL *translated, BOOL is_signed)
{
   if (translated)
      *translated = FALSE;
   char text[64];
   if (!SendDlgItemMessageA(dialog, id, WM_GETTEXT, sizeof(text), (LPARAM) text))
      return 0;
   // Optional blanks, a sign (signed only), digits, optional blanks.
   const char *p = text;
   while (*p == ' ' || *p == '\t')
      p++;
   bool negative = false;
   if (is_signed && (*p == '-' || *p == '+'))
      negative = *p++ == '-';
   if (*p < '0' || *p > '9')
      return 0;
   unsigned long long v = 0;
   for (; *p >= '0' && *p <= '9'; p++)
   {
      v = v * 10 + (unsigned) (*p - '0');
      if (v > 0xFFFFFFFFull)
         return 0;
   }
   while (*p == ' ' || *p == '\t')
      p++;
   if (*p)
      return 0;
   long long value = negative ? -(long long) v : (long long) v;
   if (is_signed ? (value < INT_MIN || value > INT_MAX) : v > UINT_MAX)
      return 0;
   if (translated)
      *translated = TRUE;
   return (UINT) value;
}

BOOL WINAPI SetDlgItemInt(HWND dialog, INT id, UINT value, BOOL is_signed)
{
   char text[16];
   if (is_signed)
      snprintf(text, sizeof(text), "%d", (INT) value);
   else
      snprintf(text, sizeof(text), "%u", value);
   return SetDlgItemTextA(dialog, id, text);
}

BOOL WINAPI CheckDlgButton(HWND dialog, INT id, UINT check)
{
   SendDlgItemMessageA(dialog, id, BM_SETCHECK, check, 0);
   return TRUE;
}

UINT WINAPI IsDlgButtonChecked(HWND dialog, int id)
{
   return (UINT) SendDlgItemMessageA(dialog, id, BM_GETCHECK, 0, 0);
}

namespace {

struct RadioGroup
{
   int first, last, check;
};

BOOL CALLBACK CheckRadio(HWND hwnd, LPARAM lparam)
{
   auto *g = (RadioGroup *) lparam;
   int id = (int) GetWindowLongPtrA(hwnd, GWLP_ID);
   if (id >= g->first && id <= g->last)
      SendMessageA(hwnd, BM_SETCHECK, id == g->check ? BST_CHECKED : BST_UNCHECKED, 0);
   return TRUE;
}

}  // namespace

BOOL WINAPI CheckRadioButton(HWND dialog, int first, int last, int check)
{
   RadioGroup group = {first, last, check};
   EnumChildWindows(dialog, CheckRadio, (LPARAM) &group);
   return TRUE;
}
