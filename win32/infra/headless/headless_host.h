/*
 * headless_host.h:  The headless host: the port (domain/host/host.h) with no
 *   desktop under it, for programs that run where there is none (the tests).
 *   Its windows are pixel buffers with a position and a state, its event loop a
 *   real one on poll(), its clipboard a string, its only font boxes; menus and
 *   choosers close by themselves.  A test tells it the rest (script.h).
 */

#ifndef W32_INFRA_HEADLESS_HEADLESS_HOST_H
#define W32_INFRA_HEADLESS_HEADLESS_HOST_H

#include "domain/host/host.h"

#include "infra/headless/script.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace w32::headless {

using host::Font;
using host::Top;

// A top-level window.  The port's Top is only a name here, as its Font is: the
// adapter built into the same library defines them, so the headless host's own
// objects go under those names by a cast (Of, Handle).
class HeadlessTop
{
public:
   HWND hwnd = nullptr;
   host::TopStyle style;
   HeadlessTop *owner = nullptr;
   std::string title;
   std::vector<uint8_t> pixels;    // the surface: BGRA, opaque
   int width = 0, height = 0;
   int x = 0, y = 0;               // client area position, screen coordinates
   bool shown = false, minimized = false, maximized = false, modal = false;
   RECT restored = {0, 0, 0, 0};   // the client area before it was maximized
   size_t icon_sizes = 0;
   std::string cursor = "default";
   bool cursor_hidden = false;
   host::GLSurface *gl = nullptr;  // what Direct3D renders with (glsurface.cpp)
   Frame frame = {};               // the last one presented to gl, its pixels in frame_pixels
   std::vector<uint32_t> frame_pixels;
};

inline HeadlessTop *Of(Top *top)
{
   return reinterpret_cast<HeadlessTop *>(top);
}

inline Top *Handle(HeadlessTop *top)
{
   return reinterpret_cast<Top *>(top);
}

class HeadlessHost final : public host::Host
{
public:
   void Start() override;

   // Windows (top.cpp)
   Top *CreateTop(HWND hwnd, const host::TopStyle &style, int x, int y, int width, int height, Top *owner) override;
   void DestroyTop(Top *top) override;
   void SetTitle(Top *top, const std::string &utf8) override;
   void SetGeometry(Top *top, int x, int y, int width, int height) override;
   void Show(Top *top, bool show) override;
   void SetMinimized(Top *top, bool minimized) override;
   void SetMaximized(Top *top, bool maximized) override;
   void SetModal(Top *top, bool modal) override;
   void Activate(Top *top) override;
   bool IsActive(Top *top) override;
   void SetIcon(Top *top, const std::vector<host::Image> &sizes) override;
   host::Surface GetSurface(Top *top) override;
   void Present(Top *top, const RECT &rect) override;

   // Input (top.cpp)
   POINT GetCursorPos() override;
   bool SetCursorPos(int x, int y) override;
   void SetCursor(Top *top, const host::CursorShape &cursor) override;
   void ShowCursor(Top *top, bool show) override;
   void CaptureMouse(Top *top, bool capture) override;
   bool KeyDown(int vk) override;
   bool KeyToggled(int vk) override;

   // Screens (top.cpp)
   RECT ScreenRect() override;
   RECT WorkArea() override;
   int ScreenDpi() override;

   // Fonts (fonts.cpp)
   bool FaceInstalled(const std::string &face) override;
   Font *MakeFont(const host::FontRequest &request, host::FontFacts *facts) override;
   void DestroyFont(Font *font) override;
   int TextWidth(Font *font, const std::string &utf8) override;
   std::vector<int> CharEdges(Font *font, const std::string &utf8) override;
   void CharWidths(Font *font, uint32_t codepoint, int *a, int *b, int *c) override;
   std::vector<uint8_t> RenderText(Font *font, const std::string &utf8, int ascent, int cell_height, int *width,
                                   int *height) override;

   // Dialogs (choosers.cpp)
   void PickColor(Top *owner, COLORREF initial, void (*done)(bool ok, COLORREF color, void *data), void *data) override;
   void PickFont(Top *owner, const host::FontChoice &initial,
                 void (*done)(bool ok, const host::FontChoice &font, void *data), void *data) override;

   // Menus (choosers.cpp)
   void TrackMenu(Top *top, const std::vector<host::MenuEntry> &items, const RECT &anchor,
                  void (*done)(UINT id, void *data), void *data) override;

   // Clipboard (clipboard.cpp)
   void SetClipboardText(const std::string &utf8) override;
   bool GetClipboardText(std::string *utf8) override;

   // Loop (loop.cpp)
   void RunLoop(bool wait) override;
   void WakeLoop() override;
   int WatchFd(int fd, bool read, bool write, std::function<void(bool readable, bool writable)> ready) override;
   void UnwatchFd(int id) override;
   int AddTimeout(unsigned ms, std::function<void()> fired) override;
   void RemoveTimeout(int id) override;
   bool IsGuiThread() override;

   // Graphics (glsurface.cpp)
   host::GLSurface *GLSurfaceOf(Top *top) override;

   // Desktop (desktop.cpp)
   std::vector<std::string> OpenerCommand(const std::string &target) override;
   std::string ProgramPath() override;
   std::vector<std::string> FontDirs() override;
   host::MemoryStatus Memory() override;
   void Beep() override;
   void SetDarkTheme(bool dark) override;
};

// Runs call in the event loop's next turn, on the GUI thread: what the host
// reports (domain/host/events.h) comes from the loop, as a desktop's does, not
// from inside the call that caused it.  GUI thread only (loop.cpp).
void Later(std::function<void()> call);

// The window made for hwnd, or nullptr (top.cpp).
HeadlessTop *TopOf(HWND hwnd);

// Frees top's GL surface (glsurface.cpp).
void DestroyGLSurface(HeadlessTop *top);

}  // namespace w32::headless

#endif
