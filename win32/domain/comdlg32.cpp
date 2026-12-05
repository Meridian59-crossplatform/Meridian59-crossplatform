/*
 * comdlg32.cpp:  Common dialogs: ChooseColor and ChooseFont as the host's
 *   choosers, run modally as Windows runs its dialogs (the owner disabled,
 *   messages dispatched until they close); PrintDlg reports no printer.
 */

#include "domain/host/host.h"
#include "domain/text.h"
#include "domain/user32/window.h"

#include <commdlg.h>

#include <cstring>

using namespace w32;

namespace {

DWORD last_error = 0;

struct Pending
{
   bool done = false;
   bool ok = false;
   COLORREF color = 0;
   host::FontChoice font;
};

host::Top *OwnerTop(HWND owner)
{
   Window *w = GetWindowObject(TopLevelOf(owner));
   return w ? w->top : nullptr;
}

// Dispatches messages until p is done, with owner disabled meanwhile.
void RunModal(HWND owner, Pending *p)
{
   bool was_enabled = owner && IsWindowEnabled(owner);
   if (was_enabled)
      EnableWindow(owner, FALSE);
   MSG msg;
   while (!p->done)
   {
      if (!GetMessageA(&msg, nullptr, 0, 0))
      {
         // WM_QUIT: leave it for the caller's loop, as Windows' dialogs do.
         PostQuitMessage((int) msg.wParam);
         break;
      }
      TranslateMessage(&msg);
      DispatchMessageA(&msg);
   }
   if (was_enabled)
      EnableWindow(owner, TRUE);
}

}  // namespace

BOOL WINAPI ChooseColorA(CHOOSECOLORA *cc)
{
   if (cc == nullptr || cc->lStructSize < sizeof(CHOOSECOLORA))
   {
      last_error = CDERR_STRUCTSIZE;
      return FALSE;
   }
   last_error = 0;
   Pending p;
   host::Get().PickColor(OwnerTop(cc->hwndOwner), (cc->Flags & CC_RGBINIT) ? cc->rgbResult : RGB(0, 0, 0),
                         [](bool ok, COLORREF color, void *data) {
      auto *p = (Pending *) data;
      p->ok = ok;
      p->color = color;
      p->done = true;
      host::Get().WakeLoop();
   }, &p);
   RunModal(cc->hwndOwner, &p);
   if (!p.ok)
      return FALSE;
   cc->rgbResult = p.color;
   return TRUE;
}

BOOL WINAPI ChooseFontA(CHOOSEFONTA *cf)
{
   if (cf == nullptr || cf->lStructSize < sizeof(CHOOSEFONTA) || cf->lpLogFont == nullptr)
   {
      last_error = cf ? CDERR_INITIALIZATION : CDERR_STRUCTSIZE;
      return FALSE;
   }
   last_error = 0;
   // The hook (CF_ENABLEHOOK) customizes Windows' own dialog; the host's has no
   // dialog window for it.
   Pending p;
   LOGFONTA initial = {};
   if (cf->Flags & CF_INITTOLOGFONTSTRUCT)
      initial = *cf->lpLogFont;
   else
   {
      initial.lfHeight = -16;
      strcpy(initial.lfFaceName, "Arial");
   }
   host::FontChoice start;
   start.face = AnsiToUtf8(initial.lfFaceName);
   start.height = initial.lfHeight;
   start.weight = initial.lfWeight ? initial.lfWeight : FW_NORMAL;
   start.italic = initial.lfItalic != 0;
   host::Get().PickFont(OwnerTop(cf->hwndOwner), start, [](bool ok, const host::FontChoice &font, void *data) {
      auto *p = (Pending *) data;
      p->ok = ok;
      p->font = font;
      p->done = true;
      host::Get().WakeLoop();
   }, &p);
   RunModal(cf->hwndOwner, &p);
   if (!p.ok)
      return FALSE;
   LOGFONTA chosen = initial;
   std::string face = Utf8ToAnsi(p.font.face);
   memset(chosen.lfFaceName, 0, sizeof(chosen.lfFaceName));
   strncpy(chosen.lfFaceName, face.c_str(), LF_FACESIZE - 1);
   chosen.lfHeight = p.font.height;
   chosen.lfWidth = 0;
   chosen.lfWeight = p.font.weight;
   chosen.lfItalic = p.font.italic;
   // Effects the host's chooser doesn't offer stay as they were.
   chosen.lfUnderline = initial.lfUnderline;
   chosen.lfStrikeOut = initial.lfStrikeOut;
   chosen.lfCharSet = initial.lfCharSet;
   chosen.lfQuality = initial.lfQuality;
   *cf->lpLogFont = chosen;
   cf->iPointSize = MulDiv(abs(chosen.lfHeight), 720, 96);   // tenths of a point at 96 DPI
   cf->nFontType = SCREEN_FONTTYPE | ((chosen.lfWeight >= FW_BOLD) ? BOLD_FONTTYPE : REGULAR_FONTTYPE) |
                   (chosen.lfItalic ? ITALIC_FONTTYPE : 0);
   return TRUE;
}

// No printing yet: the print dialog closes as if cancelled.
BOOL WINAPI PrintDlgA(PRINTDLGA *pd)
{
   if (pd == nullptr || pd->lStructSize < sizeof(PRINTDLGA))
   {
      last_error = CDERR_STRUCTSIZE;
      return FALSE;
   }
   last_error = 0;
   return FALSE;
}

DWORD WINAPI CommDlgExtendedError(void)
{
   return last_error;
}
