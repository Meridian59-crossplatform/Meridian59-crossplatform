/*
 * gtk_backend.h:  The GTK 4 adapter: the host (domain/host/host.h) on GTK, GDK,
 *   Pango and GLib, and what its files share.
 */

#ifndef W32_INFRA_GTK_GTK_BACKEND_H
#define W32_INFRA_GTK_GTK_BACKEND_H

#include "domain/host/host.h"

#include <cstdint>
#include <gtk/gtk.h>

#include <string>
#include <vector>

namespace w32::gtk {

class GLView;

}  // namespace w32::gtk

namespace w32::host {

class Top
{
public:
   HWND hwnd = nullptr;
   GtkWidget *window = nullptr;
   GtkWidget *overlay = nullptr;   // the drawing area, with the picture and the GL view over it
   GtkWidget *area = nullptr;      // takes input, sizes the window
   GtkWidget *picture = nullptr;   // shows pixels, over the area
   GdkTexture *texture = nullptr;  // what picture shows
   cairo_region_t *damage = nullptr;   // presented since texture was made
   guint tick = 0;                 // the frame callback that makes the next texture
   std::vector<uint8_t> pixels;    // the surface: BGRA, opaque
   int width = 0, height = 0;
   int x = 0, y = 0;               // client area position, our screen coordinates
   std::string cursor_name = "default";
   bool cursor_hidden = false;
   bool resizable = false;
   gtk::GLView *gl = nullptr;      // Direct3D frames over the GDI surface (infra/gtk/glsurface.cpp)
   GLSurface *gl_surface = nullptr;   // what renders into gl
   GList *icons = nullptr;         // GdkTextures: the window's icon, every size
   Top *owner = nullptr;           // popups (infra/gtk/popup.cpp): the top-level whose surface they are placed on
   bool popup = false;             // window is a GtkPopover, not a GtkWindow
};

}  // namespace w32::host

namespace w32::gtk {

using host::Font;
using host::Top;

class GtkHost final : public host::Host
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

   // Fonts (text.cpp)
   bool FaceInstalled(const std::string &face) override;
   Font *MakeFont(const host::FontRequest &request, host::FontFacts *facts) override;
   void DestroyFont(Font *font) override;
   int TextWidth(Font *font, const std::string &utf8) override;
   std::vector<int> CharEdges(Font *font, const std::string &utf8) override;
   void CharWidths(Font *font, uint32_t codepoint, int *a, int *b, int *c) override;
   std::vector<uint8_t> RenderText(Font *font, const std::string &utf8, int ascent, int cell_height, int *width,
                                   int *height) override;

   // Dialogs (dialogs.cpp)
   void PickColor(Top *owner, COLORREF initial, void (*done)(bool ok, COLORREF color, void *data), void *data) override;
   void PickFont(Top *owner, const host::FontChoice &initial,
                 void (*done)(bool ok, const host::FontChoice &font, void *data), void *data) override;

   // Menus (menu.cpp)
   void TrackMenu(Top *top, const std::vector<host::MenuEntry> &items, const RECT &anchor,
                  void (*done)(UINT id, void *data), void *data) override;

   // Clipboard (clipboard.cpp)
   void SetClipboardText(const std::string &utf8) override;
   bool GetClipboardText(std::string *utf8) override;

   // Loop (eventloop.cpp)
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

// gtk_init, once (top.cpp).
void Init();

// Popup surfaces (TopStyle::owned_popup), infra/gtk/popup.cpp: the popover is
// window; position and size follow top->x/y/width/height.
void CreatePopup(Top *top, Top *owner);
void PlacePopup(Top *top);
void ShowPopup(Top *top, bool show);
void DestroyPopup(Top *top);

// Frees top's GL view and surface (DestroyTop).
void DestroyGLView(Top *top);
// GDI drew r (surface coordinates) over the GL view.  On Windows both draw to
// one surface and the last one wins: a program that paints its window and
// then presents its next frame shows the frame, so the view hides only if no
// frame follows shortly (a game drawing its map with GDI in place of Direct3D
// frames).
void GLViewDrawnOver(Top *top, const cairo_rectangle_int_t &r);

// A VK_* code for a GDK key value, or 0.
int KeyvalToVk(guint keyval);

}  // namespace w32::gtk

#endif
