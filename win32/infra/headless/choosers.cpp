/*
 * choosers.cpp:  Menus and the color and font choosers with nobody to use
 *   them: each closes in the event loop's next turn, cancelled; a menu with the
 *   item a test announced (script.h), if one did.
 */

#include "infra/headless/headless_host.h"

namespace w32::headless {

namespace {

UINT menu_choice = 0;

// Whether the menu, or a submenu of it, has an item with the id to choose.
bool Offered(const std::vector<host::MenuEntry> &items, UINT id)
{
   for (const host::MenuEntry &item : items)
   {
      if (item.separator || item.grayed)
         continue;
      if (item.has_sub ? Offered(item.sub, id) : id != 0 && item.id == id)
         return true;
   }
   return false;
}

}  // namespace

void HeadlessHost::TrackMenu(Top *, const std::vector<host::MenuEntry> &items, const RECT &,
                             void (*done)(UINT id, void *data), void *data)
{
   UINT id = Offered(items, menu_choice) ? menu_choice : 0;
   menu_choice = 0;
   Later([done, id, data] { done(id, data); });
}

void HeadlessHost::PickColor(Top *, COLORREF initial, void (*done)(bool ok, COLORREF color, void *data), void *data)
{
   Later([done, initial, data] { done(false, initial, data); });
}

void HeadlessHost::PickFont(Top *, const host::FontChoice &initial,
                            void (*done)(bool ok, const host::FontChoice &font, void *data), void *data)
{
   Later([done, initial, data] { done(false, initial, data); });
}

void ChooseInNextMenu(UINT id)
{
   menu_choice = id;
}

}  // namespace w32::headless
