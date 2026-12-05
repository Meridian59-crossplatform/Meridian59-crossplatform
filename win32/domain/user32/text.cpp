/*
 * text.cpp:  DrawText: lines split at breaks and, with DT_WORDBREAK, at the
 *   rectangle's width, prefix characters underlined, each line aligned and drawn
 *   with ExtTextOut.  The Unicode version goes through the ANSI one (text in the
 *   code page).
 */

#include "domain/gdi32/gdi.h"
#include "domain/host/host.h"
#include "domain/text.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace w32;

namespace {

struct Line
{
   std::string text;      // Windows-1252, prefix ampersands removed
   int underline = -1;    // index of the prefixed character, or -1
};

std::vector<Line> SplitLines(DC *dc, const std::string &text, UINT flags, int width)
{
   bool prefix = !(flags & DT_NOPREFIX);
   std::vector<Line> lines;
   Line cur;
   auto measure = [&](const std::string &s) { return TextWidth(FontOf(dc), AnsiToUtf8(s.c_str(), (int) s.size())); };
   auto push = [&] {
      lines.push_back(cur);
      cur = Line();
   };
   for (size_t i = 0; i < text.size(); i++)
   {
      char c = text[i];
      if (prefix && c == '&')
      {
         if (i + 1 < text.size() && text[i + 1] == '&')
         {
            cur.text += '&';
            i++;
         }
         else if (!(flags & DT_HIDEPREFIX))
            cur.underline = (int) cur.text.size();
         continue;
      }
      if (!(flags & DT_SINGLELINE) && (c == '\n' || c == '\r'))
      {
         if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
            i++;
         push();
         continue;
      }
      if (c == '\t' && (flags & DT_EXPANDTABS))
      {
         cur.text += "        ";
         continue;
      }
      cur.text += c;
      if ((flags & DT_WORDBREAK) && !(flags & DT_SINGLELINE) && width > 0 && measure(cur.text) > width)
      {
         // Break at the last space; a word longer than the line stays whole.
         size_t space = cur.text.find_last_of(' ');
         if (space != std::string::npos && space > 0)
         {
            std::string rest = cur.text.substr(space + 1);
            cur.text.resize(space);
            push();
            cur.text = rest;
         }
      }
   }
   push();
   return lines;
}

int TextHeight(DC *dc)
{
   return GetFontMetrics(FontOf(dc)).height;
}

}  // namespace

INT WINAPI DrawTextA(HDC hdc, LPCSTR text, INT count, RECT *rect, UINT flags)
{
   DC *dc = GetDCObject(hdc);
   if (dc == nullptr || text == nullptr || rect == nullptr)
      return 0;
   std::string s = count < 0 ? std::string(text) : std::string(text, count);
   Font *font = FontOf(dc);
   int line_height = TextHeight(dc);
   int width = rect->right - rect->left;
   std::vector<Line> lines = SplitLines(dc, s, flags, width);

   int text_width = 0;
   for (const Line &l : lines)
      text_width = std::max(text_width, TextWidth(font, AnsiToUtf8(l.text.c_str(), (int) l.text.size())));
   int total = line_height * (int) lines.size();

   if (flags & DT_CALCRECT)
   {
      rect->right = rect->left + ((flags & DT_WORDBREAK) && !(flags & DT_SINGLELINE) && width > 0
                                     ? std::min(width, text_width)
                                     : text_width);
      rect->bottom = rect->top + total;
      return total;
   }

   int y = rect->top;
   if (flags & DT_SINGLELINE)
   {
      if (flags & DT_VCENTER)
         y = rect->top + (rect->bottom - rect->top - line_height) / 2;
      else if (flags & DT_BOTTOM)
         y = rect->bottom - line_height;
   }
   UINT saved_align = dc->text_align;
   dc->text_align = TA_TOP | TA_LEFT;
   for (const Line &l : lines)
   {
      std::string line = l.text;
      int w = TextWidth(font, AnsiToUtf8(line.c_str(), (int) line.size()));
      if ((flags & DT_END_ELLIPSIS) && w > width)
      {
         while (!line.empty() && TextWidth(font, AnsiToUtf8((line + "...").c_str())) > width)
            line.pop_back();
         line += "...";
         w = TextWidth(font, AnsiToUtf8(line.c_str()));
      }
      int x = rect->left;
      if (flags & DT_CENTER)
         x = rect->left + (width - w) / 2;
      else if (flags & DT_RIGHT)
         x = rect->right - w;
      ExtTextOutA(hdc, x, y, (flags & DT_NOCLIP) ? 0 : ETO_CLIPPED, rect, line.c_str(), (UINT) line.size(), nullptr);
      if (l.underline >= 0 && l.underline < (int) line.size())
      {
         int ux = x + TextWidth(font, AnsiToUtf8(line.c_str(), l.underline));
         int uw = TextWidth(font, AnsiToUtf8(line.c_str() + l.underline, 1));
         HPEN pen = CreatePen(PS_SOLID, 1, dc->text_color);
         HGDIOBJ old = SelectObject(hdc, pen);
         int uy = y + GetFontMetrics(font).ascent + 1;
         MoveToEx(hdc, ux, uy, nullptr);
         LineTo(hdc, ux + uw, uy);
         SelectObject(hdc, old);
         DeleteObject(pen);
      }
      y += line_height;
   }
   dc->text_align = saved_align;
   return total;
}

INT WINAPI DrawTextW(HDC hdc, LPCWSTR text, INT count, RECT *rect, UINT flags)
{
   if (text == nullptr)
      return 0;
   std::string a = WideToAnsi(text, count);
   return DrawTextA(hdc, a.c_str(), (INT) a.size(), rect, flags & ~DT_MODIFYSTRING);
}
