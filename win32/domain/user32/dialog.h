/*
 * dialog.h:  What the dialog manager's sources share: dialog templates as
 *   parsed, and a dialog's state.
 */

#ifndef W32_DOMAIN_USER32_DIALOG_H
#define W32_DOMAIN_USER32_DIALOG_H

#include "domain/win32.h"

#include <string>
#include <vector>

namespace w32 {

struct ItemTemplate
{
   DWORD help = 0, style = 0, exstyle = 0;
   short x = 0, y = 0, cx = 0, cy = 0;
   DWORD id = 0;
   std::string cls;                  // name, or "" with cls_atom
   WORD cls_atom = 0;
   std::string title;
   bool title_is_ordinal = false;
   WORD title_ordinal = 0;
   const void *data = nullptr;       // creation data, at its size WORD; nullptr if none
};

struct DialogTemplate
{
   bool ex = false;
   DWORD help = 0, style = 0, exstyle = 0;
   short x = 0, y = 0, cx = 0, cy = 0;
   std::string menu;                 // name, or "" with menu_ordinal
   WORD menu_ordinal = 0;
   std::string cls;
   WORD cls_atom = 0;
   std::string title;
   WORD point_size = 0, weight = FW_DONTCARE;
   BYTE italic = FALSE, charset = DEFAULT_CHARSET;
   std::string face;
   std::vector<ItemTemplate> items;
};

// Reads a DLGTEMPLATE or DLGTEMPLATEEX into t.  end is nullptr when the
// template's size isn't known (the *Indirect functions); false for a template
// that would be read past a known end.
bool ParseTemplate(const void *data, const BYTE *end, DialogTemplate *t);

struct DialogInfo
{
   HWND focus = nullptr;             // the control with the focus when deactivated
   HFONT font = nullptr;             // the template's font (owned)
   HMENU menu = nullptr;
   int xbase = 0, ybase = 0;         // base units: pixels per 4 x 8 dialog units
   WORD def_id = IDOK;               // DM_SETDEFID
   INT_PTR result = 0;               // EndDialog
   bool ended = false;
   bool modal = false;
   HWND disabled_owner = nullptr;    // modal: the owner we disabled
   HWND modal_owner = nullptr;       // modal: the top-level owner (WM_ENTERIDLE)
};

// hwnd's dialog state, or nullptr.  create: made for a window that has none (one
// of a class whose procedure is DefDlgProc, made by CreateWindow).
DialogInfo *GetInfo(HWND hwnd, bool create);

// A W function's name or text argument in the ANSI code page ("" for nullptr).
std::string NameFromWide(LPCWSTR name);

}  // namespace w32

#endif
