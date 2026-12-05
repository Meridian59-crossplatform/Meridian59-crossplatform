/*
 * clipboard.h:  The system's clipboard, as text.  The domain's clipboard
 *   (domain/user32/clipboard.cpp) keeps the program's own data and calls the
 *   host to share its text with other programs, both ways.
 */

#ifndef W32_DOMAIN_HOST_CLIPBOARD_H
#define W32_DOMAIN_HOST_CLIPBOARD_H

#include <string>

namespace w32::host {

class Clipboard
{
public:
   virtual ~Clipboard() = default;

   // Makes utf8 the system clipboard's contents, this program's from then on;
   // empty text clears it.
   virtual void SetClipboardText(const std::string &utf8) = 0;
   // The text another program put there since SetClipboardText; false while the
   // contents are still this program's, or aren't text.
   virtual bool GetClipboardText(std::string *utf8) = 0;
};

}  // namespace w32::host

#endif
