/*
 * dialog.cpp:  The dialog manager: creating dialogs and their controls from
 *   templates, modal loops, DefDlgProc, keyboard navigation (IsDialogMessage)
 *   and dialog units.
 *
 *   Controls are used only through their class names and messages (WM_GETDLGCODE,
 *   BM_*, WM_SETFONT ...), whatever implements them.  Behaviour follows Windows
 *   as Wine's user32 reproduces it.
 */

#include "domain/user32/dialog.h"

#include "domain/host/host.h"
#include "domain/user32/message.h"
#include "domain/kernel32/module.h"
#include "domain/user32/window.h"
#include "domain/user32/winproc.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <strings.h>
#include <string>

namespace w32 {

namespace {

/************************************************************************/
// Dialog state

// Handle values aren't reused, so the map can't confuse a new window with a
// dead one.
std::map<HWND, DialogInfo *> &Infos()
{
   static std::map<HWND, DialogInfo *> infos;
   return infos;
}

LONG BaseUnitsOfSystemFont();

void FreeInfo(HWND hwnd)
{
   auto &infos = Infos();
   auto it = infos.find(hwnd);
   if (it == infos.end())
      return;
   DialogInfo *info = it->second;
   infos.erase(it);
   if (info->font)
      DeleteObject(info->font);
   // The menu is the window's; DestroyWindow destroys it.
   if (info->disabled_owner && !info->ended)
      EnableWindow(info->disabled_owner, TRUE);
   delete info;
}

// Base units of a font, as Windows computes them (GdiGetCharDimensions): the
// alphabet's average width, rounded, and the font's height.
bool CharDimensions(HFONT font, int *cx, int *cy)
{
   HDC dc = CreateCompatibleDC(nullptr);
   if (dc == nullptr)
      return false;
   HGDIOBJ old = SelectObject(dc, font);
   static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
   TEXTMETRICA tm;
   SIZE size;
   bool ok = GetTextMetricsA(dc, &tm) && GetTextExtentPoint32A(dc, alphabet, 52, &size);
   if (ok)
   {
      *cx = (size.cx / 26 + 1) / 2;
      *cy = tm.tmHeight;
   }
   SelectObject(dc, old);
   DeleteDC(dc);
   return ok && *cx > 0;
}

LONG BaseUnitsOfSystemFont()
{
   static LONG units = 0;
   if (units == 0)
   {
      int cx = 8, cy = 16;
      CharDimensions((HFONT) GetStockObject(SYSTEM_FONT), &cx, &cy);
      units = MAKELONG(cx, cy);
   }
   return units;
}

bool IsDialog(HWND hwnd)
{
   return Infos().count(hwnd) != 0;
}

DWORD Style(HWND hwnd)
{
   return (DWORD) GetWindowLongA(hwnd, GWL_STYLE);
}

LRESULT DlgCode(HWND hwnd, const MSG *msg = nullptr)
{
   return SendMessageA(hwnd, WM_GETDLGCODE, msg ? msg->wParam : 0, (LPARAM) msg);
}

void EnsureDialogClass()
{
   static bool registered = false;
   if (registered)
      return;
   registered = true;
   RegisterSystemClass("#32770", DefDlgProcA, CS_SAVEBITS | CS_DBLCLKS, DLGWINDOWEXTRA,
                       LoadCursorA(nullptr, (LPCSTR) IDC_ARROW), nullptr);
}

HWND FindDefButton(HWND dialog)
{
   for (HWND c = GetWindow(dialog, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
   {
      if (DlgCode(c) & DLGC_DEFPUSHBUTTON)
         return c;
      if (GetWindowLongA(c, GWL_EXSTYLE) & WS_EX_CONTROLPARENT)
         if ((Style(c) & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE)
            if (HWND found = FindDefButton(c))
               return found;
   }
   return nullptr;
}

void SetDefId(HWND dialog, DialogInfo *info, WPARAM id)
{
   HWND now = GetDlgItem(dialog, (INT) id);
   WORD old_id = info->def_id;
   info->def_id = (WORD) id;
   LRESULT code = 0;
   if (now && !((code = DlgCode(now)) & (DLGC_UNDEFPUSHBUTTON | DLGC_BUTTON)))
      return;   // not a push button
   HWND old = GetDlgItem(dialog, old_id);
   if (old == nullptr || !(DlgCode(old) & DLGC_DEFPUSHBUTTON))
      old = FindDefButton(dialog);
   if (old && old != now)
      SendMessageA(old, BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
   if (now && (code & DLGC_UNDEFPUSHBUTTON))
      SendMessageA(now, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
}

// Focus moved to now: a push button there becomes the default; elsewhere the
// default ID's button is.
void SetDefButton(HWND dialog, DialogInfo *info, HWND now)
{
   HWND old = FindDefButton(dialog);
   LRESULT code = now ? DlgCode(now) : 0;
   if (now == nullptr || !(code & (DLGC_UNDEFPUSHBUTTON | DLGC_DEFPUSHBUTTON)))
   {
      now = GetDlgItem(dialog, info->def_id);
      if (now && !(DlgCode(now) & (DLGC_UNDEFPUSHBUTTON | DLGC_DEFPUSHBUTTON)))
         now = nullptr;
      if (now == nullptr)
         now = old;
      code = now ? DlgCode(now) : 0;
   }
   if (old && old != now)
      SendMessageA(old, BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
   if (now && (code & DLGC_UNDEFPUSHBUTTON))
      SendMessageA(now, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
}

void SetDialogFocus(HWND control)
{
   if (DlgCode(control) & DLGC_HASSETSEL)
      SendMessageA(control, EM_SETSEL, 0, -1);
   SetFocus(control);
}

void SaveFocus(HWND dialog)
{
   HWND f = GetFocus();
   if (f == nullptr || !IsChild(dialog, f))
      return;
   if (DialogInfo *info = GetInfo(dialog, false))
      info->focus = f;
}

void RestoreFocus(HWND dialog, bool just_activated)
{
   DialogInfo *info = GetInfo(dialog, false);
   if (info == nullptr || IsIconic(dialog) || info->ended)
      return;
   if (!IsWindow(info->focus) || info->focus == dialog)
   {
      if (just_activated)
         return;
      info->focus = GetNextDlgTabItem(dialog, nullptr, FALSE);
      if (info->focus == nullptr)
         info->focus = GetNextDlgGroupItem(dialog, nullptr, FALSE);
      if (!IsWindow(info->focus))
         return;
   }
   if (just_activated)
      SetFocus(info->focus);
   else
      SetDialogFocus(info->focus);
   info->focus = nullptr;
}

// A nested DS_CONTROL dialog's keys are its parent dialog's.
HWND MessageDestination(HWND dialog)
{
   while (Style(dialog) & DS_CONTROL)
   {
      HWND parent = GetParent(dialog);
      if (parent == nullptr || !IsDialog(parent))
         break;
      dialog = parent;
   }
   return dialog;
}

void FitToWorkArea(POINT *pos, SIZE size)
{
   MONITORINFO mi = {sizeof(mi)};
   GetMonitorInfoA(MonitorFromPoint(*pos, MONITOR_DEFAULTTOPRIMARY), &mi);
   int dx = pos->x + size.cx + GetSystemMetrics(SM_CXDLGFRAME) - mi.rcWork.right;
   int dy = pos->y + size.cy + GetSystemMetrics(SM_CYDLGFRAME) - mi.rcWork.bottom;
   if (dx > 0)
      pos->x -= dx;
   if (dy > 0)
      pos->y -= dy;
   pos->x = std::max(pos->x, mi.rcWork.left);
   pos->y = std::max(pos->y, mi.rcWork.top);
}

bool CreateControls(HWND dialog, const DialogTemplate &t, HINSTANCE instance, DialogInfo *info)
{
   HWND def_button = nullptr;
   for (const ItemTemplate &it : t.items)
   {
      DWORD style = (it.style | WS_CHILD) & ~WS_POPUP;
      DWORD exstyle = it.exstyle | WS_EX_NOPARENTNOTIFY;
      if (style & WS_BORDER)
      {
         // Dialogs have the 3D look: borders are sunken edges.
         style &= ~WS_BORDER;
         exstyle |= WS_EX_CLIENTEDGE;
      }
      // An ordinal title (an icon's or bitmap's resource ID), as Windows passes
      // it to an ANSI window: 0xFF and the ID's two bytes.
      char ordinal[4] = {(char) 0xFF, (char) LOBYTE(it.title_ordinal), (char) HIBYTE(it.title_ordinal), 0};
      LPCSTR title = it.title_is_ordinal ? ordinal : it.title.c_str();
      LPCSTR cls = it.cls.empty() ? (LPCSTR) MAKEINTATOM(it.cls_atom) : it.cls.c_str();
      HWND c = CreateWindowExA(exstyle, cls, title, style, MulDiv(it.x, info->xbase, 4), MulDiv(it.y, info->ybase, 8),
                               MulDiv(it.cx, info->xbase, 4), MulDiv(it.cy, info->ybase, 8), dialog,
                               (HMENU) (UINT_PTR) it.id, instance, (LPVOID) it.data);
      if (c == nullptr)
      {
         fprintf(stderr, "win32: dialog control %u of class %s not created%s\n", (unsigned) it.id,
                 it.cls.empty() ? ("#" + std::to_string(it.cls_atom)).c_str() : it.cls.c_str(),
                 (t.style & DS_NOFAILCREATE) ? "" : "; dialog fails");
         if (t.style & DS_NOFAILCREATE)
            continue;
         return false;
      }
      if (info->font)
         SendMessageA(c, WM_SETFONT, (WPARAM) info->font, 0);
      if (DlgCode(c) & DLGC_DEFPUSHBUTTON)
      {
         // One default button: the last one in the template.
         if (def_button)
            SendMessageA(def_button, BM_SETSTYLE, BS_PUSHBUTTON, FALSE);
         def_button = c;
         info->def_id = (WORD) GetWindowLongPtrA(c, GWLP_ID);
      }
   }
   return true;
}

// Creates a dialog from a template.  modal: owner is disabled, and *modal_owner
// is the top-level window that was.
HWND CreateFromTemplate(HINSTANCE instance, const void *data, const BYTE *end, HWND owner, DLGPROC proc, LPARAM param,
                        bool modal)
{
   if (!host::Get().IsGuiThread())
      return (HWND) OnGuiThread(
         [&] { return (LRESULT) CreateFromTemplate(instance, data, end, owner, proc, param, modal); });
   DialogTemplate t;
   if (!ParseTemplate(data, end, &t))
   {
      SetLastError(ERROR_INVALID_PARAMETER);
      return nullptr;
   }
   EnsureDialogClass();

   HMENU menu = nullptr;
   if (!t.menu.empty() || t.menu_ordinal)
      menu = LoadMenuA(instance, t.menu.empty() ? MAKEINTRESOURCEA(t.menu_ordinal) : t.menu.c_str());

   // The font and the base units.
   LONG units = BaseUnitsOfSystemFont();
   int xbase = LOWORD(units), ybase = HIWORD(units);
   HFONT font = nullptr;
   if (t.style & DS_SETFONT)
   {
      LOGFONTA lf = {};
      if (t.point_size == 0x7FFF)
      {
         NONCLIENTMETRICSA ncm = {sizeof(ncm)};
         SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
         lf = ncm.lfMessageFont;
      }
      else
      {
         HDC dc = CreateCompatibleDC(nullptr);
         lf.lfHeight = -MulDiv(t.point_size, GetDeviceCaps(dc, LOGPIXELSY), 72);
         DeleteDC(dc);
         lf.lfWeight = t.weight;
         lf.lfItalic = t.italic;
         lf.lfCharSet = t.charset;
         lf.lfQuality = PROOF_QUALITY;
         std::string face = t.face;
         // DS_SHELLFONT asks for the shell's dialog font, "MS Shell Dlg 2".
         if (t.ex && (t.style & DS_SHELLFONT) == DS_SHELLFONT && strcasecmp(face.c_str(), "MS Shell Dlg") == 0)
            face = "MS Shell Dlg 2";
         lstrcpynA(lf.lfFaceName, face.c_str(), LF_FACESIZE);
      }
      font = CreateFontIndirectA(&lf);
      int cx, cy;
      if (font && CharDimensions(font, &cx, &cy))
         xbase = cx, ybase = cy;
   }

   DWORD style = t.style, exstyle = t.exstyle;
   if (style & DS_CONTROL)
      style &= ~(WS_CAPTION | WS_SYSMENU);
   style |= DS_3DLOOK;
   if (style & DS_MODALFRAME)
      exstyle |= WS_EX_DLGMODALFRAME;
   if ((style & DS_CONTROL) || !(style & WS_CHILD))
      exstyle |= WS_EX_CONTROLPARENT;
   if (style & DS_SYSMODAL)
      exstyle |= WS_EX_TOPMOST;

   RECT rect = {0, 0, MulDiv(t.cx, xbase, 4), MulDiv(t.cy, ybase, 8)};
   AdjustWindowRectEx(&rect, style, menu != nullptr, exstyle);
   POINT pos = {rect.left, rect.top};
   SIZE size = {rect.right - rect.left, rect.bottom - rect.top};

   if (t.x == (short) 0x8000)   // CW_USEDEFAULT16
      pos.x = pos.y = CW_USEDEFAULT;
   else
   {
      bool fit = !(style & WS_CHILD);
      if (style & DS_CENTER)
      {
         MONITORINFO mi = {sizeof(mi)};
         GetMonitorInfoA(MonitorFromWindow(owner ? owner : GetActiveWindow(), MONITOR_DEFAULTTOPRIMARY), &mi);
         pos.x = (mi.rcWork.left + mi.rcWork.right - size.cx) / 2;
         pos.y = (mi.rcWork.top + mi.rcWork.bottom - size.cy) / 2;
      }
      else if (style & DS_CENTERMOUSE)
      {
         GetCursorPos(&pos);
         pos.x -= size.cx / 2;
         pos.y -= size.cy / 2;
      }
      else
      {
         pos.x += MulDiv(t.x, xbase, 4);
         pos.y += MulDiv(t.y, ybase, 8);
         if (!(style & (WS_CHILD | DS_ABSALIGN)) && owner)
            ClientToScreen(owner, &pos);
      }
      if (fit)
         FitToWorkArea(&pos, size);
   }

   // A modal dialog's owner is a top-level window; it is disabled before the
   // dialog exists.
   HWND disabled_owner = nullptr;
   if (modal && owner)
   {
      while ((Style(owner) & (WS_POPUP | WS_CHILD)) == WS_CHILD)
      {
         HWND parent = GetParent(owner);
         if (parent == nullptr || parent == GetDesktopWindow())
            break;
         owner = parent;
      }
      if (IsWindowEnabled(owner))
      {
         disabled_owner = owner;
         EnableWindow(owner, FALSE);
      }
   }

   LPCSTR cls = !t.cls.empty() ? t.cls.c_str() : t.cls_atom ? (LPCSTR) MAKEINTATOM(t.cls_atom) : (LPCSTR) WC_DIALOG;
   HWND hwnd = CreateWindowExA(exstyle, cls, t.title.c_str(), style & ~WS_VISIBLE, pos.x, pos.y, size.cx, size.cy,
                               owner, menu, instance, nullptr);
   if (hwnd == nullptr)
   {
      if (font)
         DeleteObject(font);
      if (menu)
         DestroyMenu(menu);
      if (disabled_owner)
         EnableWindow(disabled_owner, TRUE);
      return nullptr;
   }

   DialogInfo *info = GetInfo(hwnd, true);
   info->focus = nullptr;
   info->font = font;
   info->menu = menu;
   info->xbase = xbase;
   info->ybase = ybase;
   info->modal = modal;
   info->disabled_owner = disabled_owner;
   info->modal_owner = modal ? owner : nullptr;
   if (modal && owner)
      if (Window *w = GetWindowObject(hwnd); w && w->top)
         host::Get().SetModal(w->top, true);

   SetWindowLongPtrA(hwnd, DWLP_DLGPROC, (LONG_PTR) proc);
   if (proc && font)
      SendMessageA(hwnd, WM_SETFONT, (WPARAM) font, 0);

   if (!CreateControls(hwnd, t, instance, info))
   {
      if (IsWindow(hwnd))
         DestroyWindow(hwnd);   // re-enables the owner (FreeInfo)
      return nullptr;
   }

   if (proc && IsWindow(hwnd))
   {
      HWND focus = GetNextDlgTabItem(hwnd, nullptr, FALSE);
      if (focus == nullptr)
         focus = GetNextDlgGroupItem(hwnd, nullptr, FALSE);
      if (SendMessageA(hwnd, WM_INITDIALOG, (WPARAM) focus, param) && IsWindow(hwnd) &&
          (!(t.style & DS_CONTROL) || (t.style & WS_VISIBLE)))
      {
         // TRUE: the default focus.  WM_INITDIALOG may have changed the tab order.
         focus = GetNextDlgTabItem(hwnd, nullptr, FALSE);
         if (focus == nullptr)
            focus = GetNextDlgGroupItem(hwnd, nullptr, FALSE);
         if (focus)
            SetDialogFocus(focus);
         else if (!(t.style & WS_CHILD))
            SetFocus(hwnd);
      }
   }
   if (!IsWindow(hwnd))
      return nullptr;

   if ((t.style & WS_VISIBLE) && !(Style(hwnd) & WS_VISIBLE))
   {
      ShowWindow(hwnd, SW_SHOWNORMAL);
      UpdateWindow(hwnd);
      if (t.style & DS_SETFOREGROUND)
         SetForegroundWindow(hwnd);
   }
   return hwnd;
}

// The modal loop: until EndDialog, showing the dialog once the queue first runs
// dry, the owner told of idle times (WM_ENTERIDLE).
INT_PTR RunModal(HWND hwnd, HWND owner)
{
   DialogInfo *info = GetInfo(hwnd, false);
   if (info == nullptr)
      return -1;
   bool shown = (Style(hwnd) & WS_VISIBLE) != 0;
   DWORD template_style = Style(hwnd);
   auto show = [&] {
      ShowWindow(hwnd, SW_SHOWNORMAL);
      if (template_style & DS_SETFOREGROUND)
         SetForegroundWindow(hwnd);
      shown = true;
   };
   while (!info->ended)
   {
      MSG msg;
      if (!PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE))
      {
         if (!shown)
            show();
         if (owner && !(Style(hwnd) & DS_NOIDLEMSG))
            SendMessageA(owner, WM_ENTERIDLE, MSGF_DIALOGBOX, (LPARAM) hwnd);
         if (!IsWindow(hwnd))
            return 0;
         if (info->ended)
            break;
         GetMessageA(&msg, nullptr, 0, 0);
      }
      if (msg.message == WM_QUIT)
      {
         PostQuitMessage((INT) msg.wParam);
         if (!IsWindow(hwnd))
            return 0;
         break;
      }
      if (!IsWindow(hwnd))
         return 0;
      if (!IsDialogMessageA(hwnd, &msg))
      {
         TranslateMessage(&msg);
         DispatchMessageA(&msg);
      }
      if (!IsWindow(hwnd))
         return 0;
      if (!shown && msg.message == WM_TIMER)
         show();
   }
   INT_PTR result = info->result;
   DestroyWindow(hwnd);
   return result;
}

INT_PTR DialogBoxCommon(HINSTANCE instance, const void *data, const BYTE *end, HWND owner, DLGPROC proc, LPARAM param)
{
   // Another thread's dialog runs its modal loop on the GUI thread (OnGuiThread).
   if (!host::Get().IsGuiThread())
      return OnGuiThread([&] { return (LRESULT) DialogBoxCommon(instance, data, end, owner, proc, param); });
   if (owner && !IsWindow(owner))
      return 0;
   HWND hwnd = CreateFromTemplate(instance, data, end, owner, proc, param, true);
   if (hwnd == nullptr)
      return -1;
   DialogInfo *info = GetInfo(hwnd, false);
   HWND modal_owner = info ? info->modal_owner : nullptr;
   return RunModal(hwnd, modal_owner);
}

bool FindDialogResource(HINSTANCE instance, LPCSTR name, const BYTE **data, const BYTE **end)
{
   DWORD size;
   if (!FindResourceData(instance, name, (LPCSTR) RT_DIALOG, data, &size))
   {
      SetLastError(ERROR_RESOURCE_NAME_NOT_FOUND);
      return false;
   }
   *end = *data + size;
   return true;
}

/************************************************************************/
// Keyboard navigation

HWND NextTabItem(HWND main, HWND dialog, HWND control, bool previous)
{
   UINT search = previous ? GW_HWNDPREV : GW_HWNDNEXT;
   HWND first = nullptr;
   if (control == nullptr)
   {
      first = GetWindow(dialog, GW_CHILD);
      if (previous)
         first = GetWindow(first, GW_HWNDLAST);
   }
   else if (IsChild(main, control))
   {
      first = GetWindow(control, search);
      if (first == nullptr)
      {
         if (GetParent(control) != main)
            first = GetWindow(GetParent(control), search);
         else
            first = GetWindow(control, previous ? GW_HWNDLAST : GW_HWNDFIRST);
      }
   }

   for (; first; first = GetWindow(first, search))
   {
      DWORD style = Style(first);
      DWORD exstyle = (DWORD) GetWindowLongA(first, GWL_EXSTYLE);
      if ((exstyle & WS_EX_CONTROLPARENT) && (style & WS_VISIBLE) && !(style & WS_DISABLED))
      {
         if (HWND found = NextTabItem(main, first, nullptr, previous))
            return found;
      }
      else if ((style & WS_TABSTOP) && (style & WS_VISIBLE) && !(style & WS_DISABLED))
         return first;
   }
   HWND found = nullptr;
   if (control)
   {
      for (HWND parent = GetParent(control); parent && parent != main; parent = GetParent(parent))
         if ((found = NextTabItem(main, GetParent(parent), parent, previous)) != nullptr)
            break;
      if (found == nullptr)
         found = NextTabItem(main, main, nullptr, previous);
   }
   return found ? found : control;
}

// Mnemonics: a visible, enabled button or static whose text's &-prefixed
// character is ch.  A button is clicked; a static or group box moves the focus
// to the control after it.
bool IsAccelerator(HWND hwnd, HWND dialog, WPARAM ch)
{
   HWND control = hwnd;
   do
   {
      HWND next = nullptr;
      DWORD style = Style(control);
      if ((style & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE)
      {
         LRESULT code = DlgCode(control);
         char text[256];
         if ((code & (DLGC_BUTTON | DLGC_STATIC)) && GetWindowTextA(control, text, sizeof(text)))
         {
            const char *p = text;
            while ((p = strchr(p, '&')) != nullptr && p[1] == '&')
               p += 2;
            if (p && p[1] && toupper((unsigned char) p[1]) == toupper((int) (unsigned char) ch))
            {
               if ((code & DLGC_STATIC) || (style & BS_TYPEMASK) == BS_GROUPBOX)
               {
                  SendMessageA(dialog, WM_NEXTDLGCTL, (WPARAM) control, 1);
                  SendMessageA(dialog, WM_NEXTDLGCTL, 0, 0);
               }
               else if (code & DLGC_BUTTON)
                  SendMessageA(control, BM_CLICK, 0, 0);
               return true;
            }
         }
         next = GetWindow(control, GW_CHILD);
      }
      if (next == nullptr)
         next = GetWindow(control, GW_HWNDNEXT);
      while (next == nullptr && control)
      {
         control = GetParent(control);
         if (control == dialog)
         {
            if (hwnd == dialog)
            {
               next = hwnd;
               break;
            }
            next = GetWindow(dialog, GW_CHILD);
         }
         else
            next = GetWindow(control, GW_HWNDNEXT);
      }
      control = next;
   } while (control && control != hwnd);
   return false;
}

}  // namespace

DialogInfo *GetInfo(HWND hwnd, bool create)
{
   auto &infos = Infos();
   auto it = infos.find(hwnd);
   if (it != infos.end())
      return it->second;
   if (!create || !IsWindow(hwnd))
      return nullptr;
   // A window of a class whose procedure is DefDlgProc, made by CreateWindow.
   auto *info = new DialogInfo;
   LONG units = BaseUnitsOfSystemFont();
   info->xbase = LOWORD(units);
   info->ybase = HIWORD(units);
   infos[hwnd] = info;
   return info;
}

std::string NameFromWide(LPCWSTR name)
{
   if (name == nullptr)
      return std::string();
   int n = WideCharToMultiByte(CP_ACP, 0, name, -1, nullptr, 0, nullptr, nullptr);
   std::string out(n > 0 ? n - 1 : 0, '\0');
   if (n > 1)
      WideCharToMultiByte(CP_ACP, 0, name, -1, out.data(), n, nullptr, nullptr);
   return out;
}

}  // namespace w32

using namespace w32;

/************************************************************************/
// Creating dialogs

HWND WINAPI CreateDialogIndirectParamA(HINSTANCE instance, LPCDLGTEMPLATEA tmpl, HWND owner, DLGPROC proc, LPARAM param)
{
   return CreateFromTemplate(instance, tmpl, nullptr, owner, proc, param, false);
}

HWND WINAPI CreateDialogIndirectParamW(HINSTANCE instance, LPCDLGTEMPLATEW tmpl, HWND owner, DLGPROC proc, LPARAM param)
{
   return CreateFromTemplate(instance, tmpl, nullptr, owner, proc, param, false);
}

HWND WINAPI CreateDialogParamA(HINSTANCE instance, LPCSTR name, HWND owner, DLGPROC proc, LPARAM param)
{
   const BYTE *data, *end;
   if (!FindDialogResource(instance, name, &data, &end))
      return nullptr;
   return CreateFromTemplate(instance, data, end, owner, proc, param, false);
}

HWND WINAPI CreateDialogParamW(HINSTANCE instance, LPCWSTR name, HWND owner, DLGPROC proc, LPARAM param)
{
   if (IS_INTRESOURCE(name))
      return CreateDialogParamA(instance, (LPCSTR) name, owner, proc, param);
   return CreateDialogParamA(instance, NameFromWide(name).c_str(), owner, proc, param);
}

INT_PTR WINAPI DialogBoxIndirectParamA(HINSTANCE instance, LPCDLGTEMPLATEA tmpl, HWND owner, DLGPROC proc, LPARAM param)
{
   return DialogBoxCommon(instance, tmpl, nullptr, owner, proc, param);
}

INT_PTR WINAPI DialogBoxIndirectParamW(HINSTANCE instance, LPCDLGTEMPLATEW tmpl, HWND owner, DLGPROC proc, LPARAM param)
{
   return DialogBoxCommon(instance, tmpl, nullptr, owner, proc, param);
}

INT_PTR WINAPI DialogBoxParamA(HINSTANCE instance, LPCSTR name, HWND owner, DLGPROC proc, LPARAM param)
{
   if (owner && !IsWindow(owner))
      return 0;
   const BYTE *data, *end;
   if (!FindDialogResource(instance, name, &data, &end))
      return -1;
   return DialogBoxCommon(instance, data, end, owner, proc, param);
}

INT_PTR WINAPI DialogBoxParamW(HINSTANCE instance, LPCWSTR name, HWND owner, DLGPROC proc, LPARAM param)
{
   if (IS_INTRESOURCE(name))
      return DialogBoxParamA(instance, (LPCSTR) name, owner, proc, param);
   return DialogBoxParamA(instance, NameFromWide(name).c_str(), owner, proc, param);
}

BOOL WINAPI EndDialog(HWND hwnd, INT_PTR result)
{
   DialogInfo *info = GetInfo(hwnd, false);
   if (info == nullptr)
      return FALSE;
   bool was_active = hwnd == GetActiveWindow();
   info->result = result;
   info->ended = true;

   HWND owner = GetWindow(hwnd, GW_OWNER);
   if (info->disabled_owner)
      EnableWindow(info->disabled_owner, TRUE);
   if (info->modal)
      if (Window *w = GetWindowObject(hwnd); w && w->top)
         host::Get().SetModal(w->top, false);
   if (was_active && IsChild(hwnd, GetFocus()))
      SetFocus(hwnd);
   SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW);
   if (was_active && owner)
      SetActiveWindow(owner);
   // Wakes the modal loop.
   PostMessageA(hwnd, WM_NULL, 0, 0);
   return TRUE;
}

/************************************************************************/
// DefDlgProc

static LRESULT DefDlgDefault(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, DialogInfo *info)
{
   switch (msg)
   {
   case WM_ERASEBKGND:
   {
      HBRUSH brush = (HBRUSH) SendMessageA(hwnd, WM_CTLCOLORDLG, wparam, (LPARAM) hwnd);
      if (brush == nullptr)
         brush = (HBRUSH) DefWindowProcA(hwnd, WM_CTLCOLORDLG, wparam, (LPARAM) hwnd);
      if (brush)
      {
         RECT r;
         GetClientRect(hwnd, &r);
         FillRect((HDC) wparam, &r, brush);
      }
      return 1;
   }
   case WM_SHOWWINDOW:
      if (!wparam)
         SaveFocus(hwnd);
      return DefWindowProcA(hwnd, msg, wparam, lparam);
   case WM_ACTIVATE:
      if (LOWORD(wparam) != WA_INACTIVE)
         RestoreFocus(hwnd, true);
      else
         SaveFocus(hwnd);
      return 0;
   case WM_SETFOCUS: RestoreFocus(hwnd, false); return 0;
   case DM_SETDEFID:
      if (!info->ended)
         SetDefId(hwnd, info, wparam);
      return 1;
   case DM_GETDEFID:
      if (!info->ended)
      {
         if (info->def_id)
            return MAKELONG(info->def_id, DC_HASDEFID);
         if (HWND def = FindDefButton(hwnd))
            return MAKELONG(GetDlgCtrlID(def), DC_HASDEFID);
      }
      return 0;
   case DM_REPOSITION:
      if (!(Style(hwnd) & WS_CHILD))
      {
         RECT r;
         GetWindowRect(hwnd, &r);
         POINT pos = {r.left, r.top};
         FitToWorkArea(&pos, {r.right - r.left, r.bottom - r.top});
         SetWindowPos(hwnd, nullptr, pos.x, pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      }
      return 0;
   case WM_NEXTDLGCTL:
   {
      HWND dest = (HWND) wparam;
      if (!lparam)
         dest = GetNextDlgTabItem(hwnd, GetFocus(), (BOOL) wparam);
      if (dest)
         SetDialogFocus(dest);
      SetDefButton(hwnd, info, dest);
      return 0;
   }
   case WM_ENTERMENULOOP:
   case WM_LBUTTONDOWN:
   case WM_NCLBUTTONDOWN:
      // A combo box's drop-down closes.
      if (HWND f = GetFocus())
         if (!SendMessageA(f, CB_SHOWDROPDOWN, FALSE, 0))
            SendMessageA(GetParent(f), CB_SHOWDROPDOWN, FALSE, 0);
      return DefWindowProcA(hwnd, msg, wparam, lparam);
   case WM_GETFONT: return (LRESULT) info->font;
   case WM_CLOSE:
      PostMessageA(hwnd, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM) GetDlgItem(hwnd, IDCANCEL));
      return 0;
   default: break;
   }
   return 0;
}

LRESULT WINAPI DefDlgProcA(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   DialogInfo *info = GetInfo(hwnd, true);
   if (info == nullptr)
      return 0;
   SetWindowLongPtrA(hwnd, DWLP_MSGRESULT, 0);
   INT_PTR result = 0;
   if (DLGPROC proc = (DLGPROC) GetWindowLongPtrA(hwnd, DWLP_DLGPROC))
      result = proc(hwnd, msg, wparam, lparam);

   if (msg == WM_NCDESTROY)
   {
      FreeInfo(hwnd);
      return result ? (LRESULT) result : DefWindowProcA(hwnd, msg, wparam, lparam);
   }

   if (!result && IsWindow(hwnd) && (info = GetInfo(hwnd, false)) != nullptr)
   {
      switch (msg)
      {
      case WM_ERASEBKGND:
      case WM_SHOWWINDOW:
      case WM_ACTIVATE:
      case WM_SETFOCUS:
      case DM_SETDEFID:
      case DM_GETDEFID:
      case DM_REPOSITION:
      case WM_NEXTDLGCTL:
      case WM_GETFONT:
      case WM_CLOSE:
      case WM_ENTERMENULOOP:
      case WM_LBUTTONDOWN:
      case WM_NCLBUTTONDOWN: return DefDlgDefault(hwnd, msg, wparam, lparam, info);
      case WM_INITDIALOG:
      case WM_VKEYTOITEM:
      case WM_COMPAREITEM:
      case WM_CHARTOITEM:    break;
      default:               return DefWindowProcA(hwnd, msg, wparam, lparam);
      }
   }
   // These return the procedure's value; the rest DWLP_MSGRESULT.
   if ((msg >= WM_CTLCOLORMSGBOX && msg <= WM_CTLCOLORSTATIC) || msg == WM_COMPAREITEM || msg == WM_VKEYTOITEM ||
       msg == WM_CHARTOITEM || msg == WM_QUERYDRAGICON || msg == WM_INITDIALOG)
      return (LRESULT) result;
   return IsWindow(hwnd) ? GetWindowLongPtrA(hwnd, DWLP_MSGRESULT) : 0;
}

LRESULT WINAPI DefDlgProcW(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
   return CallProcRef({DefDlgProcA, false}, hwnd, msg, wparam, lparam, true);
}

/************************************************************************/
// Keyboard navigation

HWND WINAPI GetNextDlgTabItem(HWND dialog, HWND control, BOOL previous)
{
   if (dialog == control)
      control = nullptr;
   if (dialog == nullptr)
      return nullptr;
   return NextTabItem(dialog, dialog, control, previous != FALSE);
}

HWND WINAPI GetNextDlgGroupItem(HWND dialog, HWND control, BOOL previous)
{
   if (dialog == control)
      control = nullptr;
   if (control == nullptr && previous)
      return nullptr;
   if (control)
   {
      if (!IsChild(dialog, control))
         return nullptr;
   }
   else
   {
      // No control: the first one, if it is visible and enabled.
      if ((control = GetWindow(dialog, GW_CHILD)) == nullptr)
         return nullptr;
      if ((Style(control) & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE)
         return control;
   }

   // Around the list (once), noting the group's start; the previous item is the
   // last eligible one before control, the next the first after it.
   HWND result = control, hwnd = control, last_group = nullptr;
   bool looped = false, skipping = false;
   for (;;)
   {
      HWND next = GetWindow(hwnd, GW_HWNDNEXT);
      while (next == nullptr)
      {
         if (dialog == GetParent(hwnd))
         {
            if (looped)
               return result;
            looped = true;
            next = GetWindow(dialog, GW_CHILD);
         }
         else
         {
            hwnd = GetParent(hwnd);
            next = GetWindow(hwnd, GW_HWNDNEXT);
         }
      }
      hwnd = next;
      while ((GetWindowLongA(hwnd, GWL_EXSTYLE) & WS_EX_CONTROLPARENT) &&
             (Style(hwnd) & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE && (next = GetWindow(hwnd, GW_CHILD)) != nullptr)
         hwnd = next;

      if (Style(hwnd) & WS_GROUP)
      {
         last_group = hwnd;
         skipping = true;
      }
      if (hwnd == control)
      {
         if (!skipping || last_group == hwnd)
            break;
         hwnd = last_group;
         skipping = false;
         looped = false;
      }
      if (!skipping && (Style(hwnd) & (WS_VISIBLE | WS_DISABLED)) == WS_VISIBLE)
      {
         result = hwnd;
         if (!previous)
            break;
      }
   }
   return result;
}

BOOL WINAPI IsDialogMessageA(HWND dialog, MSG *msg)
{
   if (msg == nullptr || !IsWindow(dialog) || dialog == GetDesktopWindow())
      return FALSE;
   if (dialog != msg->hwnd && !IsChild(dialog, msg->hwnd))
      return FALSE;
   dialog = MessageDestination(dialog);

   switch (msg->message)
   {
   case WM_KEYDOWN:
   {
      LRESULT code = DlgCode(msg->hwnd, msg);
      if (code & DLGC_WANTMESSAGE)
         break;
      switch (msg->wParam)
      {
      case VK_TAB:
         if (!(code & DLGC_WANTTAB))
         {
            bool previous = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (IsDialog(dialog))
               SendMessageA(dialog, WM_NEXTDLGCTL, previous, 0);
            else
            {
               HWND f = GetFocus();
               HWND next = GetNextDlgTabItem(dialog, f == dialog ? nullptr : f, previous);
               if (next == nullptr)
                  return FALSE;
               SetDialogFocus(next);
            }
            return TRUE;
         }
         break;

      case VK_RIGHT:
      case VK_DOWN:
      case VK_LEFT:
      case VK_UP:
         if (!(code & DLGC_WANTARROWS))
         {
            bool previous = msg->wParam == VK_LEFT || msg->wParam == VK_UP;
            HWND next = GetNextDlgGroupItem(dialog, msg->hwnd, previous);
            if (next && DlgCode(next, msg) == (DLGC_BUTTON | DLGC_RADIOBUTTON))
            {
               SetFocus(next);
               if ((Style(next) & BS_TYPEMASK) == BS_AUTORADIOBUTTON &&
                   SendMessageA(next, BM_GETCHECK, 0, 0) != BST_CHECKED)
                  SendMessageA(next, BM_CLICK, 1, 0);
            }
            else
               SendMessageA(dialog, WM_NEXTDLGCTL, (WPARAM) next, 1);
            return TRUE;
         }
         break;

      case VK_CANCEL:
      case VK_ESCAPE: SendMessageA(dialog, WM_COMMAND, IDCANCEL, (LPARAM) GetDlgItem(dialog, IDCANCEL)); return TRUE;

      case VK_EXECUTE:
      case VK_RETURN:
      {
         HWND f = GetFocus();
         DWORD def;
         if (IsChild(dialog, f) && (DlgCode(f) & DLGC_DEFPUSHBUTTON))
            SendMessageA(dialog, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(f), BN_CLICKED), (LPARAM) f);
         else if (HIWORD(def = (DWORD) SendMessageA(dialog, DM_GETDEFID, 0, 0)) == DC_HASDEFID)
         {
            HWND button = GetDlgItem(dialog, LOWORD(def));
            if (button == nullptr || IsWindowEnabled(button))
               SendMessageA(dialog, WM_COMMAND, MAKEWPARAM(LOWORD(def), BN_CLICKED), (LPARAM) button);
         }
         else
            SendMessageA(dialog, WM_COMMAND, IDOK, (LPARAM) GetDlgItem(dialog, IDOK));
         return TRUE;
      }
      default: break;
      }
      break;
   }

   case WM_CHAR:
   {
      LRESULT code = DlgCode(msg->hwnd, msg);
      if (code & (DLGC_WANTCHARS | DLGC_WANTMESSAGE))
         break;
      if (msg->wParam == '\t' && (code & DLGC_WANTTAB))
         break;
      if (IsAccelerator(msg->hwnd, dialog, msg->wParam))
         return TRUE;
      break;
   }

   case WM_SYSCHAR:
      if (IsAccelerator(msg->hwnd, dialog, msg->wParam))
         return TRUE;
      break;
   default: break;
   }

   TranslateMessage(msg);
   DispatchMessageA(msg);
   return TRUE;
}

BOOL WINAPI IsDialogMessageW(HWND dialog, MSG *msg)
{
   if (msg == nullptr)
      return FALSE;
   MSG a = *msg;
   if (a.message == WM_CHAR || a.message == WM_SYSCHAR || a.message == WM_DEADCHAR || a.message == WM_SYSDEADCHAR)
      a.wParam = CharWtoA(a.wParam);
   return IsDialogMessageA(dialog, &a);
}

/************************************************************************/
// Units

BOOL WINAPI MapDialogRect(HWND hwnd, RECT *rect)
{
   DialogInfo *info = GetInfo(hwnd, false);
   if (info == nullptr || rect == nullptr)
      return FALSE;
   rect->left = MulDiv(rect->left, info->xbase, 4);
   rect->right = MulDiv(rect->right, info->xbase, 4);
   rect->top = MulDiv(rect->top, info->ybase, 8);
   rect->bottom = MulDiv(rect->bottom, info->ybase, 8);
   return TRUE;
}

DWORD WINAPI GetDialogBaseUnits(void)
{
   return (DWORD) BaseUnitsOfSystemFont();
}
