/*
 * winproc.h:  Window procedures in two character sets.  An ANSI procedure gets
 *   messages with char text, a Unicode one (registered or installed through a W
 *   function) WCHAR text; calls across sets go through the translations Windows
 *   makes (Wine's winproc.c: text, CREATESTRUCT, characters).  Asking for a
 *   procedure in the other set gives a handle that CallWindowProc translates
 *   through, as on Windows.
 */

#ifndef W32_DOMAIN_USER32_WINPROC_H
#define W32_DOMAIN_USER32_WINPROC_H

#include "domain/text.h"
#include "domain/win32.h"

namespace w32 {

struct ProcRef
{
   WNDPROC fn = nullptr;
   bool unicode = false;
};

// What GetWindowLongPtrA (unicode false) or W returns for p.
WNDPROC ProcValue(ProcRef p, bool unicode);
// What SetWindowLongPtrA/W(value) or CallWindowProcA/W(value) means.
ProcRef ProcFromValue(WNDPROC value, bool unicode);

// Calls p with a message in ANSI (unicode false) or Unicode form.
LRESULT CallProcRef(ProcRef p, HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, bool unicode);

// Converts a message character (WM_CHAR's wParam ...) between the sets.
WPARAM CharAtoW(WPARAM wparam);
WPARAM CharWtoA(WPARAM wparam);

}  // namespace w32

#endif
