/*
 * top.cpp:  Top-level windows without a desktop: each a pixel buffer GDI draws
 *   on, with a position and what a window manager would know of it (shown,
 *   active, minimized, maximized).  One window is active at a time, as on a
 *   desktop: the last one activated that is still shown.  Also the pointer, the
 *   keyboard and the one screen.
 */

#include "infra/headless/headless_host.h"

#include "domain/host/events.h"

#include <algorithm>
#include <cstring>
#include <list>
#include <map>

namespace w32::headless {

namespace {

const RECT kScreen = {0, 0, 1280, 1024};

std::map<HWND, HeadlessTop *> &Tops()
{
   static std::map<HWND, HeadlessTop *> tops;
   return tops;
}

// Shown windows that can be active, the most recently active first.
std::list<HeadlessTop *> &Order()
{
   static std::list<HeadlessTop *> order;
   return order;
}

HeadlessTop *active = nullptr;
POINT cursor_pos = {0, 0};

void Resize(HeadlessTop *top, int width, int height)
{
   width = std::max(width, 1);
   height = std::max(height, 1);
   if (width == top->width && height == top->height)
      return;
   // Keep what was drawn, as the client may only repaint what's new.
   std::vector<uint8_t> next((size_t) width * height * 4, 0);
   for (int y = 0; y < std::min(height, top->height); y++)
      memcpy(&next[(size_t) y * width * 4], &top->pixels[(size_t) y * top->width * 4],
             (size_t) std::min(width, top->width) * 4);
   for (size_t i = 3; i < next.size(); i += 4)
      next[i] = 0xFF;
   top->pixels.swap(next);
   top->width = width;
   top->height = height;
}

// Makes top (or no window) the active one and reports it, the loss first.
void SetActive(HeadlessTop *top)
{
   if (top == active)
      return;
   if (active)
   {
      HWND hwnd = active->hwnd;
      Later([hwnd] {
         events::Activated(hwnd, false);
         events::Focus(hwnd, false);
      });
   }
   active = top;
   if (top)
   {
      Order().remove(top);
      Order().push_front(top);
      HWND hwnd = top->hwnd;
      Later([hwnd] {
         // Still the active one: it may have been hidden since.
         if (active && active->hwnd == hwnd)
         {
            events::Activated(hwnd, true);
            events::Focus(hwnd, true);
         }
      });
   }
}

// top can't be active any more (hidden, minimized or destroyed): its owner
// takes over, or the window that was active before it.
void Deactivate(HeadlessTop *top)
{
   Order().remove(top);
   if (active != top)
      return;
   HeadlessTop *next = nullptr;
   for (HeadlessTop *o = top->owner; o && next == nullptr; o = o->owner)
      if (o->shown && !o->minimized)
         next = o;
   if (next == nullptr && !Order().empty())
      next = Order().front();
   SetActive(next);
}

// Moves and sizes top as a window manager does, and reports it.
void Place(HeadlessTop *top, int x, int y, int width, int height)
{
   bool moved = x != top->x || y != top->y;
   bool sized = width != top->width || height != top->height;
   top->x = x;
   top->y = y;
   Resize(top, width, height);
   HWND hwnd = top->hwnd;
   if (moved)
      Later([hwnd, x, y] { events::Moved(hwnd, x, y); });
   if (sized)
      Later([hwnd] {
         if (HeadlessTop *t = TopOf(hwnd))
            events::Resized(hwnd, t->width, t->height);
      });
}

}  // namespace

HeadlessTop *TopOf(HWND hwnd)
{
   auto it = Tops().find(hwnd);
   return it == Tops().end() ? nullptr : it->second;
}

void HeadlessHost::Start()
{
}

Top *HeadlessHost::CreateTop(HWND hwnd, const host::TopStyle &style, int x, int y, int width, int height, Top *owner)
{
   auto *top = new HeadlessTop;
   top->hwnd = hwnd;
   top->style = style;
   top->owner = Of(owner);
   top->x = x;
   top->y = y;
   Resize(top, width, height);
   Tops()[hwnd] = top;
   return Handle(top);
}

void HeadlessHost::DestroyTop(Top *handle)
{
   HeadlessTop *top = Of(handle);
   if (top == nullptr)
      return;
   DestroyGLSurface(top);
   Tops().erase(top->hwnd);
   // Windows it owned outlive it only until the domain destroys them.
   for (auto &entry : Tops())
      if (entry.second->owner == top)
         entry.second->owner = top->owner;
   Deactivate(top);
   delete top;
}

void HeadlessHost::SetTitle(Top *handle, const std::string &utf8)
{
   HeadlessTop *top = Of(handle);
   top->title = utf8;
}

void HeadlessHost::SetGeometry(Top *handle, int x, int y, int width, int height)
{
   HeadlessTop *top = Of(handle);
   // The program's own doing: nothing to report.
   top->x = x;
   top->y = y;
   Resize(top, width, height);
}

void HeadlessHost::Show(Top *handle, bool show)
{
   HeadlessTop *top = Of(handle);
   if (top->shown == show)
      return;
   top->shown = show;
   if (!show)
      Deactivate(top);
   else if (!top->style.owned_popup && !top->minimized)
      Order().push_back(top);
}

void HeadlessHost::SetMinimized(Top *handle, bool minimized)
{
   HeadlessTop *top = Of(handle);
   if (top->style.owned_popup || top->minimized == minimized)
      return;
   top->minimized = minimized;
   HWND hwnd = top->hwnd;
   Later([hwnd, minimized] { events::Minimized(hwnd, minimized); });
   if (minimized)
      Deactivate(top);
   else if (top->shown)
      Order().push_back(top);
}

void HeadlessHost::SetMaximized(Top *handle, bool maximized)
{
   HeadlessTop *top = Of(handle);
   if (top->style.owned_popup || top->maximized == maximized)
      return;
   top->maximized = maximized;
   if (maximized)
   {
      top->restored = {top->x, top->y, top->x + top->width, top->y + top->height};
      RECT work = WorkArea();
      Place(top, work.left, work.top, work.right - work.left, work.bottom - work.top);
   }
   else
      Place(top, top->restored.left, top->restored.top, top->restored.right - top->restored.left,
            top->restored.bottom - top->restored.top);
}

void HeadlessHost::SetModal(Top *handle, bool modal)
{
   HeadlessTop *top = Of(handle);
   top->modal = modal;
}

void HeadlessHost::Activate(Top *handle)
{
   HeadlessTop *top = Of(handle);
   // A popup is never active itself; its owner is.
   if (top->style.owned_popup)
   {
      if (top->owner)
         Activate(Handle(top->owner));
      return;
   }
   if (top->shown && !top->minimized)
      SetActive(top);
}

bool HeadlessHost::IsActive(Top *handle)
{
   HeadlessTop *top = Of(handle);
   if (top && top->style.owned_popup)
      return IsActive(Handle(top->owner));
   return top != nullptr && top == active;
}

void HeadlessHost::SetIcon(Top *handle, const std::vector<host::Image> &sizes)
{
   HeadlessTop *top = Of(handle);
   top->icon_sizes = sizes.size();
}

host::Surface HeadlessHost::GetSurface(Top *handle)
{
   HeadlessTop *top = Of(handle);
   host::Surface s;
   s.pixels = top->pixels.data();
   s.width = top->width;
   s.height = top->height;
   s.stride = top->width * 4;
   return s;
}

void HeadlessHost::Present(Top *, const RECT &)
{
   // The surface is all there is to see.
}

POINT HeadlessHost::GetCursorPos()
{
   return cursor_pos;
}

bool HeadlessHost::SetCursorPos(int x, int y)
{
   // The pointer goes where it is put, on the screen.
   cursor_pos = {std::clamp<int>(x, kScreen.left, kScreen.right - 1),
                 std::clamp<int>(y, kScreen.top, kScreen.bottom - 1)};
   return true;
}

void HeadlessHost::SetCursor(Top *handle, const host::CursorShape &cursor)
{
   HeadlessTop *top = Of(handle);
   top->cursor = cursor.standard.empty() ? "image" : cursor.standard;
}

void HeadlessHost::ShowCursor(Top *handle, bool show)
{
   HeadlessTop *top = Of(handle);
   top->cursor_hidden = !show;
}

void HeadlessHost::CaptureMouse(Top *, bool)
{
}

// No keyboard: nothing is held down or toggled.  Keys a program synthesizes
// (keybd_event) are the domain's messages and its own key state.
bool HeadlessHost::KeyDown(int)
{
   return false;
}

bool HeadlessHost::KeyToggled(int)
{
   return false;
}

RECT HeadlessHost::ScreenRect()
{
   return kScreen;
}

RECT HeadlessHost::WorkArea()
{
   return kScreen;
}

int HeadlessHost::ScreenDpi()
{
   return 96;
}

}  // namespace w32::headless
