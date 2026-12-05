/*
 * bridge.h:  Between the AppKit adapter's two halves.  Its Objective-C++ files
 *   see no Windows headers, so none of the port's either (Apple's declare C
 *   functions and types under Windows' names: GetCurrentProcess, LoadResource,
 *   Polygon, sockaddr ...), only this; backend.cpp implements the host
 *   (domain/host/host.h) with what they provide here, and turns their events
 *   into the domain's.
 */

#ifndef W32_INFRA_APPKIT_BRIDGE_H
#define W32_INFRA_APPKIT_BRIDGE_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace w32::host {
class Top;
class Font;
}  // namespace w32::host

// Names here avoid Windows' A/W macros (CreateFont ...), which rename them in
// backend.cpp only.
namespace w32::mac {

using host::Font;
using host::Top;

struct Rect
{
   int left = 0, top = 0, right = 0, bottom = 0;
};

struct Point
{
   int x = 0, y = 0;
};

// --- Provided by the Objective-C++ half ----------------------------------------

void Init();

struct TopStyle
{
   bool caption = true, resizable = false, minimize_box = false, maximize_box = false;
   bool tool = false, popup_menu_like = false;
};

// hwnd is the domain's HWND, handed back in events.
Top *CreateTop(void *hwnd, const TopStyle &style, int x, int y, int width, int height, Top *owner);
void DestroyTop(Top *top);
void SetTitle(Top *top, const std::string &utf8);
void SetGeometry(Top *top, int x, int y, int width, int height);
void Show(Top *top, bool show);
void SetMinimized(Top *top, bool minimized);
void SetMaximized(Top *top, bool maximized);
void Activate(Top *top);
bool IsActive(Top *top);

struct Surface
{
   uint8_t *pixels = nullptr;          // BGRA, row 0 at the top
   int width = 0, height = 0, stride = 0;
};
Surface GetSurface(Top *top);
void Present(Top *top, const Rect &rect);

Point GetCursorPos();
bool SetCursorPos(int x, int y);
struct CursorSpec
{
   std::string standard;               // a CSS cursor name, or empty for the image
   int width = 0, height = 0, hot_x = 0, hot_y = 0;
   const uint32_t *pixels = nullptr;   // straight-alpha ARGB (0xAARRGGBB), rows top first
};
void SetCursor(Top *top, const CursorSpec &cursor);
// The application's (Dock) icon, from every size it has; an app bundle keeps
// its own.
void SetAppIcon(const std::vector<CursorSpec> &images);
void ShowCursor(Top *top, bool show);
bool KeyDown(int vk);
bool KeyToggled(int vk);

Rect ScreenRect();
Rect WorkArea();
void Beep();
void SetDarkTheme(bool dark);

// The system's fonts.  Sizes in pixels: height < 0 is the em, > 0 the cell.
// What was read of the font made: the port's FontFacts (domain/host/fonts.h),
// field for field.
struct FontFacts
{
   double em = 0;
   bool tables = false;
   double units_per_em = 2048;
   int win_ascent = 0, win_descent = 0, average_width = 0;
   int ascender = 0, descender = 0, line_gap = 0, max_advance = 0;
   bool letters = false;
   int advances[27] = {};
   int fallback_ascent = 0, fallback_descent = 0, fallback_average_width = -1;
};
struct FontSpec
{
   std::string face;                   // UTF-8
   int height = 0, weight = 400;
   bool italic = false;
   bool fixed_pitch = false;
};
bool FaceInstalled(const std::string &face);
Font *MakeFont(const FontSpec &spec, FontFacts *facts);
void DestroyFont(Font *font);
int TextWidth(Font *font, const std::string &utf8);
// Each code point's trailing edge in the run, as TextWidth measures it.
std::vector<int> CharEdges(Font *font, const std::string &utf8);
void CharWidths(Font *font, uint32_t codepoint, int *a, int *b, int *c);
// The baseline ascent rows down; at least cell_height rows.
std::vector<uint8_t> RenderText(Font *font, const std::string &utf8, int ascent, int cell_height, int *width,
                                int *height);

// Menus: tracks modally; the chosen item's id, or 0.
struct MenuItem
{
   std::string title;                  // UTF-8, mnemonics already gone
   unsigned id = 0;
   bool separator = false, checked = false, grayed = false, has_sub = false;
   std::vector<MenuItem> sub;
};
unsigned TrackMenu(Top *top, const std::vector<MenuItem> &items, const Rect &anchor);

// Common dialogs, modal.  Colors are 0x00BBGGRR (COLORREF).
bool PickColor(Top *owner, uint32_t initial, uint32_t *chosen);
bool PickFont(Top *owner, const FontSpec &initial, FontSpec *chosen);

// OpenGL over the surface: rect in surface coordinates.
bool GLMakeCurrent(Top *top);
void GLPresent(Top *top, unsigned texture, const Rect &rect);
void *GLProcAddress(const char *name);

// The general pasteboard's text (clipboard.mm).  GetClipboardText: what another
// program put there since SetClipboardText, or false.
void SetClipboardText(const std::string &utf8);
bool GetClipboardText(std::string *utf8);

// The event loop (eventloop.mm), as domain/host/loop.h describes it.
void RunLoop(bool wait);
void WakeLoop();
int WatchFd(int fd, bool read, bool write, std::function<void(bool readable, bool writable)> ready);
void UnwatchFd(int id);
int AddTimeout(unsigned ms, std::function<void()> fired);
void RemoveTimeout(int id);
bool IsGuiThread();

// --- Provided by backend.cpp: the events, to the domain ----------------------------

// keys: the MK_* bits (vk.h).
enum class Button { Left, Right, Middle };
void OnMouseMove(void *hwnd, int x, int y, unsigned keys);
void OnButton(void *hwnd, Button button, bool down, int x, int y, unsigned keys);
void OnWheel(void *hwnd, int x, int y, unsigned keys, int delta);
void OnMouseLeave(void *hwnd);
void OnKey(void *hwnd, bool down, int vk, int scan, bool repeat, bool alt, const char *text);
void OnResized(void *hwnd, int width, int height);
void OnMoved(void *hwnd, int x, int y);
void OnActivated(void *hwnd, bool active);
void OnCloseRequested(void *hwnd);
// Whether the focus is in a text field (an edit, a rich edit).
bool TextFieldFocused();
// Cmd+A, C, V, X or Z (vk): as Ctrl+ to a focused text field, or nothing.
void OnTextShortcut(void *hwnd, int vk, int scan);
// The application menu's Quit (Cmd+Q).
void OnQuit();
void OnMinimized(void *hwnd, bool minimized);
// The window's GL state changed under the Direct3D device.
void OnGLStateChanged();

}  // namespace w32::mac

#endif
