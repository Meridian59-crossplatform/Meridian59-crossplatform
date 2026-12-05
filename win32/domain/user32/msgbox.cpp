/*
 * msgbox.cpp:  MessageBox: a dialog made from a template built in memory, its
 *   buttons in Windows' order, laid out in pixels as it initializes.
 */

#include "domain/user32/dialog.h"

#include "domain/host/host.h"
#include "domain/user32/message.h"
#include "domain/user32/window.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace w32 {

namespace {

constexpr WORD kIconId = 0x0014, kTextId = 0xFFFF;

struct MessageBoxParams
{
   std::string text;
   UINT type;
   HWND owner;
   bool has_cancel;
};

// An in-memory DLGTEMPLATE, WORD by WORD.
class TemplateBuilder
{
public:
   void Dword(DWORD v) { Word(LOWORD(v)), Word(HIWORD(v)); }
   void Word(WORD v) { words_.push_back(v); }
   void String(const std::string &s)
   {
      int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int) s.size(), nullptr, 0);
      std::u16string w(n, u'\0');
      MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int) s.size(), (LPWSTR) w.data(), n);
      for (char16_t c : w)
         Word((WORD) c);
      Word(0);
   }
   void Align()
   {
      if (words_.size() & 1)
         Word(0);
   }
   // The vector's storage is new[]'d: DWORD-aligned, as templates must be.
   const std::vector<WORD> &Words() const { return words_; }

   void Header(DWORD style, DWORD exstyle, WORD count, const std::string &title, WORD points, const std::string &face)
   {
      Dword(style);
      Dword(exstyle);
      Word(count);
      Word(0), Word(0), Word(0), Word(0);
      Word(0);   // menu
      Word(0);   // class: the dialog class
      String(title);
      Word(points);
      String(face);
   }
   void Item(DWORD style, WORD id, WORD atom, const std::string &title)
   {
      Align();
      Dword(style);
      Dword(0);
      Word(0), Word(0), Word(0), Word(0);
      Word(id);
      Word(0xFFFF), Word(atom);
      String(title);
      Word(0);   // no creation data
   }

private:
   std::vector<WORD> words_;
};

INT_PTR CALLBACK MessageBoxProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   switch (msg)
   {
   case WM_INITDIALOG:
   {
      auto *mb = (MessageBoxParams *) lparam;
      SetWindowLongPtrA(hwnd, DWLP_USER, (LONG_PTR) mb);
      UINT icon_type = mb->type & MB_ICONMASK;
      HWND icon = GetDlgItem(hwnd, kIconId);
      if (icon)
      {
         LPCSTR id = icon_type == MB_ICONHAND          ? IDI_HAND
                     : icon_type == MB_ICONQUESTION    ? IDI_QUESTION
                     : icon_type == MB_ICONEXCLAMATION ? IDI_EXCLAMATION
                                                       : IDI_ASTERISK;
         SendMessageA(icon, STM_SETICON, (WPARAM) LoadIconA(nullptr, id), 0);
      }

      // Layout, in pixels (as Windows does it, after the template is made).
      HFONT font = (HFONT) SendMessageA(hwnd, WM_GETFONT, 0, 0);
      DialogInfo *info = GetInfo(hwnd, false);
      int xbase = info ? info->xbase : 6;
      RECT wr, cr;
      GetWindowRect(hwnd, &wr);
      GetClientRect(hwnd, &cr);
      int border_w = (wr.right - wr.left) - cr.right, border_h = (wr.bottom - wr.top) - cr.bottom;
      int ileft = MulDiv(8, xbase, 4);
      int iwidth = icon ? GetSystemMetrics(SM_CXICON) : 0, iheight = icon ? GetSystemMetrics(SM_CYICON) : 0;

      HDC dc = CreateCompatibleDC(nullptr);
      HGDIOBJ old_font = font ? SelectObject(dc, font) : nullptr;
      std::vector<HWND> buttons;
      int bw = 1, bh = 1;
      for (HWND c = GetWindow(hwnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
      {
         int id = GetDlgCtrlID(c);
         if (id == kIconId || id == kTextId)
            continue;
         buttons.push_back(c);
         char text[64];
         if (GetWindowTextA(c, text, sizeof(text)))
         {
            RECT r = {0, 0, 0, 0};
            DrawTextA(dc, text, -1, &r, DT_LEFT | DT_EXPANDTABS | DT_CALCRECT);
            bw = std::max(bw, (int) (r.right - r.left));
            bh = std::max(bh, (int) (r.bottom - r.top));
         }
      }
      bw = std::max(bw, bh * 2);
      bh *= 2;
      bw *= 2;
      int bspace = bw / 3;
      int n = (int) buttons.size();

      RECT tr = {0, 0, MulDiv(176, xbase, 4), 0};
      DrawTextA(dc, mb->text.c_str(), -1, &tr, DT_LEFT | DT_EXPANDTABS | DT_WORDBREAK | DT_CALCRECT);
      if (old_font)
         SelectObject(dc, old_font);
      DeleteDC(dc);
      int tleft = ileft + (iwidth ? ileft + iwidth : 0);
      int twidth = std::max((bw + bspace) * n + bspace - tleft, (int) tr.right);
      int theight = tr.bottom;

      int tiheight = 16 + std::max(iheight, theight);
      int wwidth = tleft + twidth + ileft + border_w;
      int wheight = 8 + tiheight + bh + border_h;
      MONITORINFO mi = {sizeof(mi)};
      GetMonitorInfoA(MonitorFromWindow(mb->owner ? mb->owner : GetActiveWindow(), MONITOR_DEFAULTTOPRIMARY), &mi);
      SetWindowPos(hwnd, nullptr, (mi.rcWork.left + mi.rcWork.right - wwidth) / 2,
                   (mi.rcWork.top + mi.rcWork.bottom - wheight) / 2, wwidth, wheight,
                   SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
      if (icon)
         SetWindowPos(icon, nullptr, ileft, (tiheight - iheight) / 2, iwidth, iheight,
                      SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
      SetWindowPos(GetDlgItem(hwnd, kTextId), nullptr, tleft, (tiheight - theight) / 2, twidth, theight,
                   SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
      int bx = (wwidth - border_w - (bw + bspace) * n + bspace) / 2;
      int def = (int) ((mb->type & MB_DEFMASK) >> 8);
      if (def >= n)
         def = 0;
      for (int i = 0; i < n; i++)
      {
         SetWindowPos(buttons[i], nullptr, bx, tiheight, bw, bh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW);
         bx += bw + bspace;
      }
      if (n)
      {
         SendMessageA(hwnd, DM_SETDEFID, GetDlgCtrlID(buttons[def]), 0);
         SetFocus(buttons[def]);
      }
      if (icon_type)
         MessageBeep(icon_type);
      return FALSE;   // the focus is set
   }

   case WM_COMMAND:
   {
      auto *mb = (MessageBoxParams *) GetWindowLongPtrA(hwnd, DWLP_USER);
      int id = LOWORD(wparam);
      if (id == IDCANCEL && mb && !mb->has_cancel)
      {
         // Esc and the close box answer OK in a box with only OK; nothing otherwise.
         if ((mb->type & MB_TYPEMASK) == MB_OK)
            EndDialog(hwnd, IDOK);
         return TRUE;
      }
      if ((id >= IDOK && id <= IDNO) || id == IDTRYAGAIN || id == IDCONTINUE)
         EndDialog(hwnd, id);
      return TRUE;
   }
   default: break;
   }
   return FALSE;
}

}  // namespace

}  // namespace w32

using namespace w32;

INT WINAPI MessageBoxA(HWND owner, LPCSTR text, LPCSTR caption, UINT type)
{
   if (!host::Get().IsGuiThread())
      return (INT) OnGuiThread([&] { return (LRESULT) MessageBoxA(owner, text, caption, type); });
   if (owner && !IsWindow(owner))
      owner = nullptr;
   MessageBoxParams mb;
   mb.text = text ? text : "";
   mb.type = type;
   mb.owner = owner;

   // The buttons, in Windows' order.
   static const struct
   {
      WORD id;
      const char *text;
   } kButtons[] = {
      {IDYES, "&Yes"},           {IDNO, "&No"},        {IDOK, "OK"},          {IDABORT, "&Abort"},
      {IDRETRY, "&Retry"},       {IDCANCEL, "Cancel"}, {IDIGNORE, "&Ignore"}, {IDTRYAGAIN, "&Try Again"},
      {IDCONTINUE, "&Continue"},
   };
   std::vector<WORD> ids;
   switch (type & MB_TYPEMASK)
   {
   case MB_OKCANCEL:          ids = {IDOK, IDCANCEL}; break;
   case MB_ABORTRETRYIGNORE:  ids = {IDABORT, IDRETRY, IDIGNORE}; break;
   case MB_YESNOCANCEL:       ids = {IDYES, IDNO, IDCANCEL}; break;
   case MB_YESNO:             ids = {IDYES, IDNO}; break;
   case MB_RETRYCANCEL:       ids = {IDRETRY, IDCANCEL}; break;
   case MB_CANCELTRYCONTINUE: ids = {IDCANCEL, IDTRYAGAIN, IDCONTINUE}; break;
   default:                   ids = {IDOK}; break;
   }
   mb.has_cancel = std::find(ids.begin(), ids.end(), (WORD) IDCANCEL) != ids.end();
   UINT def = (type & MB_DEFMASK) >> 8;

   NONCLIENTMETRICSA ncm = {sizeof(ncm)};
   SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
   WORD points = (WORD) MulDiv(abs(ncm.lfMessageFont.lfHeight), 72, 96);

   DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | DS_SETFONT | DS_CENTER;
   if (type & MB_SYSTEMMODAL)
      style |= DS_SYSMODAL;
   if (type & MB_SETFOREGROUND)
      style |= DS_SETFOREGROUND;
   DWORD exstyle = (type & MB_TOPMOST) ? WS_EX_TOPMOST : 0;
   bool icon = (type & MB_ICONMASK) != 0;

   TemplateBuilder b;
   b.Header(style, exstyle, (WORD) (ids.size() + 1 + (icon ? 1 : 0)), caption ? caption : "Error", points,
            ncm.lfMessageFont.lfFaceName);
   if (icon)
      b.Item(WS_CHILD | WS_VISIBLE | SS_ICON, kIconId, 0x0082, "");
   b.Item(WS_CHILD | WS_VISIBLE | WS_GROUP | SS_LEFT | SS_NOPREFIX, kTextId, 0x0082, mb.text);
   for (size_t i = 0; i < ids.size(); i++)
      for (const auto &button : kButtons)
         if (button.id == ids[i])
            b.Item(WS_CHILD | WS_VISIBLE | WS_TABSTOP | (i == 0 ? WS_GROUP : 0) |
                      (i == (def < ids.size() ? def : 0) ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON),
                   button.id, 0x0080, button.text);

   // Task-modal without an owner: all the thread's top-level windows are disabled.
   std::vector<HWND> disabled;
   if (owner == nullptr && (type & MB_MODEMASK) == MB_TASKMODAL)
      ForEachTopLevel([](HWND h, void *data) {
         if (IsWindowEnabled(h) && IsWindowVisible(h))
         {
            EnableWindow(h, FALSE);
            static_cast<std::vector<HWND> *>(data)->push_back(h);
         }
      }, &disabled);

   std::vector<WORD> words = b.Words();
   INT_PTR r = DialogBoxIndirectParamA(nullptr, (LPCDLGTEMPLATEA) words.data(), owner, MessageBoxProc, (LPARAM) &mb);
   for (HWND h : disabled)
      EnableWindow(h, TRUE);
   return r < 0 ? 0 : (INT) r;
}

INT WINAPI MessageBoxW(HWND owner, LPCWSTR text, LPCWSTR caption, UINT type)
{
   std::string t = NameFromWide(text), c = NameFromWide(caption);
   return MessageBoxA(owner, text ? t.c_str() : nullptr, caption ? c.c_str() : nullptr, type);
}
