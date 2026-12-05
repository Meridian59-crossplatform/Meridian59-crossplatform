/*
 * screens.h:  The screens windows are on.  The domain asks; the host answers.
 */

#ifndef W32_DOMAIN_HOST_SCREENS_H
#define W32_DOMAIN_HOST_SCREENS_H

#include "domain/win32.h"

namespace w32::host {

class Screens
{
public:
   virtual ~Screens() = default;

   virtual RECT ScreenRect() = 0;      // the primary screen
   virtual RECT WorkArea() = 0;        // the primary screen less panels
   virtual int ScreenDpi() = 0;
};

}  // namespace w32::host

#endif
