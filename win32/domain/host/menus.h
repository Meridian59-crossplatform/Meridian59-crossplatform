/*
 * menus.h:  Drop-down and popup menus, shown by the host from the items the
 *   domain (domain/user32/menu.cpp) read from an HMENU when the menu opened.
 */

#ifndef W32_DOMAIN_HOST_MENUS_H
#define W32_DOMAIN_HOST_MENUS_H

#include "domain/win32.h"

#include <string>
#include <vector>

namespace w32::host {

class Top;

struct MenuEntry
{
   std::string text;                   // UTF-8, '&' marks the mnemonic
   std::string accel;                  // the text after a tab ("Ctrl+X"), shown right
   UINT id = 0;
   bool separator = false;
   bool checked = false, radio = false;
   bool grayed = false;
   std::vector<MenuEntry> sub;         // a submenu's items
   bool has_sub = false;
};

class Menus
{
public:
   virtual ~Menus() = default;

   // Opens a menu below anchor (surface coordinates of top); calls done(id) once
   // it closed: the chosen item's id, or 0.
   virtual void TrackMenu(Top *top, const std::vector<MenuEntry> &items, const RECT &anchor,
                          void (*done)(UINT id, void *data), void *data) = 0;
};

}  // namespace w32::host

#endif
