/*
 * backend.cpp:  The AppKit adapter's C++ half: the host (domain/host/host.h) on
 *   what the Objective-C++ half provides (bridge.h), with Windows' types turned
 *   into the bridge's, and AppKit's events into the domain's.  And the macOS
 *   desktop: open opens files and links, the program's fonts are next to the
 *   layer's library or in its app bundle's Resources, the kernel tells the
 *   memory.
 */

#include "domain/host/events.h"
#include "domain/host/host.h"

#include "infra/appkit/bridge.h"
#include "infra/host.h"

#include <algorithm>
#include <cstdint>
#include <dlfcn.h>
#include <iterator>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <map>
#include <sys/sysctl.h>

namespace w32::host {

namespace {

mac::Rect ToMac(const RECT &r)
{
   return {(int) r.left, (int) r.top, (int) r.right, (int) r.bottom};
}

RECT FromMac(const mac::Rect &r)
{
   return {r.left, r.top, r.right, r.bottom};
}

mac::CursorSpec SpecOf(const Image &image)
{
   mac::CursorSpec s;
   s.width = image.width;
   s.height = image.height;
   s.hot_x = image.hot_x;
   s.hot_y = image.hot_y;
   s.pixels = image.pixels;
   return s;
}

mac::FontSpec SpecOf(const FontChoice &font)
{
   mac::FontSpec s;
   s.face = font.face;
   s.height = font.height;
   s.weight = font.weight;
   s.italic = font.italic;
   return s;
}

// "&File" -> "File" (macOS menus show no mnemonics); "&&" -> "&".
std::string Title(const std::string &text)
{
   std::string out;
   for (size_t i = 0; i < text.size(); i++)
   {
      if (text[i] == '&')
      {
         if (i + 1 < text.size() && text[i + 1] == '&')
            out += '&', i++;
         continue;
      }
      out += text[i];
   }
   return out;
}

std::vector<mac::MenuItem> Items(const std::vector<MenuEntry> &entries)
{
   std::vector<mac::MenuItem> out;
   for (const MenuEntry &e : entries)
   {
      mac::MenuItem m;
      m.title = Title(e.text);
      m.id = e.id;
      m.separator = e.separator;
      m.checked = e.checked;
      m.grayed = e.grayed;
      m.has_sub = e.has_sub;
      m.sub = Items(e.sub);
      out.push_back(std::move(m));
   }
   return out;
}

// A window's OpenGL view (infra/appkit/glsurface.mm), as Direct3D's surface.
class ViewSurface : public GLSurface
{
public:
   explicit ViewSurface(Top *top) : top_(top) {}

   bool MakeCurrent() override { return mac::GLMakeCurrent(top_); }

   void Present(unsigned texture, int, int, const RECT &dest) override { mac::GLPresent(top_, texture, ToMac(dest)); }

   void *GetProcAddress(const char *name) override { return mac::GLProcAddress(name); }

private:
   Top *top_;
};

std::map<Top *, ViewSurface *> &Surfaces()
{
   static std::map<Top *, ViewSurface *> surfaces;
   return surfaces;
}

class AppKitHost final : public Host
{
public:
   void Start() override { mac::Init(); }

   // --- Windows ----------------------------------------------------------------

   Top *CreateTop(HWND hwnd, const TopStyle &style, int x, int y, int width, int height, Top *owner) override
   {
      mac::TopStyle s;
      s.caption = style.caption;
      s.resizable = style.resizable;
      s.minimize_box = style.minimize_box;
      s.maximize_box = style.maximize_box;
      s.tool = style.tool;
      s.popup_menu_like = style.popup_menu_like;
      return mac::CreateTop(hwnd, s, x, y, width, height, owner);
   }

   void DestroyTop(Top *top) override
   {
      if (top == nullptr)
         return;
      auto &surfaces = Surfaces();
      if (auto it = surfaces.find(top); it != surfaces.end())
      {
         delete it->second;
         surfaces.erase(it);
      }
      mac::DestroyTop(top);
   }

   void SetTitle(Top *top, const std::string &utf8) override { mac::SetTitle(top, utf8); }

   void SetGeometry(Top *top, int x, int y, int width, int height) override
   {
      mac::SetGeometry(top, x, y, width, height);
   }

   void Show(Top *top, bool show) override { mac::Show(top, show); }

   void SetMinimized(Top *top, bool minimized) override { mac::SetMinimized(top, minimized); }

   void SetMaximized(Top *top, bool maximized) override { mac::SetMaximized(top, maximized); }

   void SetModal(Top *, bool) override
   {
      // The domain disables the owner, which is what makes a dialog modal on Windows.
   }

   void Activate(Top *top) override { mac::Activate(top); }

   bool IsActive(Top *top) override { return top && mac::IsActive(top); }

   void SetIcon(Top *, const std::vector<Image> &sizes) override
   {
      // macOS shows the application's icon, not windows': the first window's is it,
      // as the main window's is the program's on Windows.
      static bool set = false;
      if (set)
         return;
      set = true;
      std::vector<mac::CursorSpec> images;
      images.reserve(sizes.size());
      for (const Image &image : sizes)
         images.push_back(SpecOf(image));
      mac::SetAppIcon(images);
   }

   Surface GetSurface(Top *top) override
   {
      mac::Surface m = mac::GetSurface(top);
      Surface s;
      s.pixels = m.pixels;
      s.width = m.width;
      s.height = m.height;
      s.stride = m.stride;
      return s;
   }

   void Present(Top *top, const RECT &rect) override { mac::Present(top, ToMac(rect)); }

   // --- Input ------------------------------------------------------------------

   POINT GetCursorPos() override
   {
      mac::Point p = mac::GetCursorPos();
      return {p.x, p.y};
   }

   bool SetCursorPos(int x, int y) override { return mac::SetCursorPos(x, y); }

   void SetCursor(Top *top, const CursorShape &cursor) override
   {
      mac::CursorSpec s = SpecOf(cursor.image);
      s.standard = cursor.standard;
      mac::SetCursor(top, s);
   }

   void ShowCursor(Top *top, bool show) override { mac::ShowCursor(top, show); }

   void CaptureMouse(Top *, bool) override
   {
      // AppKit sends drags and the release to the view that got the press.
   }

   bool KeyDown(int vk) override { return mac::KeyDown(vk); }

   bool KeyToggled(int vk) override { return mac::KeyToggled(vk); }

   // --- Screens ----------------------------------------------------------------

   RECT ScreenRect() override { return FromMac(mac::ScreenRect()); }

   RECT WorkArea() override { return FromMac(mac::WorkArea()); }

   int ScreenDpi() override { return 96; }

   // --- Fonts ------------------------------------------------------------------

   bool FaceInstalled(const std::string &face) override { return mac::FaceInstalled(face); }

   Font *MakeFont(const FontRequest &request, FontFacts *facts) override
   {
      mac::FontSpec spec;
      spec.face = request.face;
      spec.height = request.height;
      spec.weight = request.weight;
      spec.italic = request.italic;
      spec.fixed_pitch = request.fixed_pitch;
      mac::FontFacts t;
      Font *font = mac::MakeFont(spec, &t);
      facts->em = t.em;
      facts->tables = t.tables;
      facts->units_per_em = t.units_per_em;
      facts->win_ascent = t.win_ascent;
      facts->win_descent = t.win_descent;
      facts->average_width = t.average_width;
      facts->ascender = t.ascender;
      facts->descender = t.descender;
      facts->line_gap = t.line_gap;
      facts->max_advance = t.max_advance;
      facts->letters = t.letters;
      std::copy(std::begin(t.advances), std::end(t.advances), facts->advances);
      facts->fallback_ascent = t.fallback_ascent;
      facts->fallback_descent = t.fallback_descent;
      facts->fallback_average_width = t.fallback_average_width;
      return font;
   }

   void DestroyFont(Font *font) override { mac::DestroyFont(font); }

   int TextWidth(Font *font, const std::string &utf8) override { return mac::TextWidth(font, utf8); }

   std::vector<int> CharEdges(Font *font, const std::string &utf8) override { return mac::CharEdges(font, utf8); }

   void CharWidths(Font *font, uint32_t codepoint, int *a, int *b, int *c) override
   {
      mac::CharWidths(font, codepoint, a, b, c);
   }

   std::vector<uint8_t> RenderText(Font *font, const std::string &utf8, int ascent, int cell_height, int *width,
                                   int *height) override
   {
      return mac::RenderText(font, utf8, ascent, cell_height, width, height);
   }

   // --- Dialogs ----------------------------------------------------------------

   void PickColor(Top *owner, COLORREF initial, void (*done)(bool, COLORREF, void *), void *data) override
   {
      uint32_t chosen = initial;
      bool ok = mac::PickColor(owner, initial, &chosen);
      done(ok, ok ? (COLORREF) chosen : initial, data);
   }

   void PickFont(Top *owner, const FontChoice &initial, void (*done)(bool, const FontChoice &, void *),
                 void *data) override
   {
      mac::FontSpec chosen;
      bool ok = mac::PickFont(owner, SpecOf(initial), &chosen);
      FontChoice font = initial;
      if (ok)
      {
         font.face = chosen.face;
         font.height = chosen.height;
         font.weight = chosen.weight;
         font.italic = chosen.italic;
      }
      done(ok, font, data);
   }

   // --- Menus ------------------------------------------------------------------

   void TrackMenu(Top *top, const std::vector<MenuEntry> &items, const RECT &anchor, void (*done)(UINT, void *),
                  void *data) override
   {
      done(mac::TrackMenu(top, Items(items), ToMac(anchor)), data);
   }

   // --- Clipboard --------------------------------------------------------------

   void SetClipboardText(const std::string &utf8) override { mac::SetClipboardText(utf8); }

   bool GetClipboardText(std::string *utf8) override { return mac::GetClipboardText(utf8); }

   // --- Loop -------------------------------------------------------------------

   void RunLoop(bool wait) override { mac::RunLoop(wait); }

   void WakeLoop() override { mac::WakeLoop(); }

   int WatchFd(int fd, bool read, bool write, std::function<void(bool, bool)> ready) override
   {
      return mac::WatchFd(fd, read, write, std::move(ready));
   }

   void UnwatchFd(int id) override { mac::UnwatchFd(id); }

   int AddTimeout(unsigned ms, std::function<void()> fired) override { return mac::AddTimeout(ms, std::move(fired)); }

   void RemoveTimeout(int id) override { mac::RemoveTimeout(id); }

   bool IsGuiThread() override { return mac::IsGuiThread(); }

   // --- Graphics ---------------------------------------------------------------

   GLSurface *GLSurfaceOf(Top *top) override
   {
      ViewSurface *&surface = Surfaces()[top];
      if (surface == nullptr)
         surface = new ViewSurface(top);
      return surface;
   }

   // --- Desktop ----------------------------------------------------------------

   std::vector<std::string> OpenerCommand(const std::string &target) override { return {"open", target}; }

   std::string ProgramPath() override
   {
      char buf[4096];
      uint32_t size = sizeof(buf);
      if (_NSGetExecutablePath(buf, &size) == 0)
         return buf;
      return "meridian";
   }

   std::vector<std::string> FontDirs() override
   {
      std::vector<std::string> dirs;
      Dl_info info;
      if (dladdr((void *) &infra::CreateHost, &info) && info.dli_fname)
      {
         std::string lib = info.dli_fname;
         size_t slash = lib.find_last_of('/');
         std::string dir = slash == std::string::npos ? std::string(".") : lib.substr(0, slash);
         dirs.push_back(dir + "/fonts");
         // In an app bundle, next to MacOS/ or Frameworks/.
         dirs.push_back(dir + "/../Resources/fonts");
      }
      // A system-wide Wine's.
      dirs.push_back("/usr/share/wine/fonts");
      dirs.push_back("/usr/local/share/wine/fonts");
      return dirs;
   }

   MemoryStatus Memory() override
   {
      MemoryStatus m;
      uint64_t memsize = 0;
      size_t len = sizeof(memsize);
      if (sysctlbyname("hw.memsize", &memsize, &len, nullptr, 0) == 0)
         m.total_phys = memsize;
      vm_statistics64_data_t vm;
      mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
      if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t) &vm, &count) == KERN_SUCCESS)
      {
         vm_size_t vm_page = 0;
         host_page_size(mach_host_self(), &vm_page);
         m.avail_phys = ((uint64_t) vm.free_count + vm.inactive_count + vm.purgeable_count) * vm_page;
      }
      xsw_usage swap;
      len = sizeof(swap);
      if (sysctlbyname("vm.swapusage", &swap, &len, nullptr, 0) == 0)
      {
         m.total_swap = swap.xsu_total;
         m.avail_swap = swap.xsu_avail;
      }
      return m;
   }

   void Beep() override { mac::Beep(); }

   void SetDarkTheme(bool dark) override { mac::SetDarkTheme(dark); }
};

}  // namespace

}  // namespace w32::host

std::unique_ptr<w32::host::Host> w32::infra::CreateHost()
{
   return std::make_unique<w32::host::AppKitHost>();
}

// --- AppKit's events, to the domain -----------------------------------------------

namespace w32::mac {

void OnMouseMove(void *hwnd, int x, int y, unsigned keys)
{
   events::Mouse((HWND) hwnd, WM_MOUSEMOVE, x, y, keys);
}

void OnButton(void *hwnd, Button button, bool down, int x, int y, unsigned keys)
{
   static const UINT downs[] = {WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN};
   static const UINT ups[] = {WM_LBUTTONUP, WM_RBUTTONUP, WM_MBUTTONUP};
   events::Mouse((HWND) hwnd, (down ? downs : ups)[(int) button], x, y, keys);
}

void OnWheel(void *hwnd, int x, int y, unsigned keys, int delta)
{
   events::Mouse((HWND) hwnd, WM_MOUSEWHEEL, x, y, keys, delta);
}

void OnMouseLeave(void *hwnd)
{
   events::MouseLeave((HWND) hwnd);
}

void OnKey(void *hwnd, bool down, int vk, int scan, bool repeat, bool alt, const char *text)
{
   events::Key((HWND) hwnd, down, vk, scan, repeat, alt, text);
}

void OnResized(void *hwnd, int width, int height)
{
   events::Resized((HWND) hwnd, width, height);
}

void OnMoved(void *hwnd, int x, int y)
{
   events::Moved((HWND) hwnd, x, y);
}

void OnActivated(void *hwnd, bool active)
{
   events::Activated((HWND) hwnd, active);
   events::Focus((HWND) hwnd, active);
}

void OnCloseRequested(void *hwnd)
{
   events::CloseRequested((HWND) hwnd);
}

bool TextFieldFocused()
{
   return events::TextFieldFocused();
}

void OnTextShortcut(void *hwnd, int vk, int scan)
{
   events::EditShortcut((HWND) hwnd, vk, scan);
}

void OnQuit()
{
   events::QuitRequested();
}

void OnMinimized(void *hwnd, bool minimized)
{
   events::Minimized((HWND) hwnd, minimized);
}

void OnGLStateChanged()
{
   events::GLStateChanged();
}

}  // namespace w32::mac
