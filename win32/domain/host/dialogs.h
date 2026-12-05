/*
 * dialogs.h:  The system's color and font choosers, which stand for Windows'
 *   common dialogs.  The domain (domain/comdlg32.cpp) opens them; the host
 *   implements them.
 */

#ifndef W32_DOMAIN_HOST_DIALOGS_H
#define W32_DOMAIN_HOST_DIALOGS_H

#include "domain/win32.h"

#include <string>

namespace w32::host {

class Top;

struct FontChoice
{
   std::string face;                   // UTF-8
   int height = 0;                     // pixels, as a LOGFONT's: negative, of the characters
   int weight = 400;                   // FW_*
   bool italic = false;
};

class Dialogs
{
public:
   virtual ~Dialogs() = default;

   // Modal over owner (or none); done runs once the chooser closes, ok false if
   // it was cancelled.
   virtual void PickColor(Top *owner, COLORREF initial, void (*done)(bool ok, COLORREF color, void *data),
                          void *data) = 0;
   virtual void PickFont(Top *owner, const FontChoice &initial,
                         void (*done)(bool ok, const FontChoice &font, void *data), void *data) = 0;
};

}  // namespace w32::host

#endif
