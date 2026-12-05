/*
 * class.cpp:  Window classes: registering and finding them, and their
 *   information, longs and names.
 */

#include "domain/user32/window.h"

#include "domain/user32/winproc.h"

#include <algorithm>
#include <cstring>

namespace w32 {

namespace {

struct ClassKey
{
   std::string name;   // lower case
   HINSTANCE instance;
   bool operator<(const ClassKey &o) const { return name != o.name ? name < o.name : instance < o.instance; }
};

std::map<ClassKey, std::unique_ptr<WindowClass>> &Classes()
{
   static std::map<ClassKey, std::unique_ptr<WindowClass>> classes;
   return classes;
}

}  // namespace

std::string Lower(const char *s)
{
   std::string out(s ? s : "");
   for (char &c : out)
      c = (char) tolower((unsigned char) c);
   return out;
}

// Class names may be atoms (MAKEINTATOM): the low word, as "#<n>".
std::string ClassName(LPCSTR name)
{
   if (IS_INTRESOURCE(name))
      return "#" + std::to_string((unsigned) (UINT_PTR) name);
   return name;
}

WindowClass *FindClass(const char *name, HINSTANCE instance)
{
   std::string key = Lower(ClassName(name).c_str());
   auto &classes = Classes();
   auto it = classes.find({key, instance});
   if (it != classes.end())
      return it->second.get();
   // Any instance's class, then the system classes.
   for (auto &entry : classes)
      if (entry.first.name == key && !entry.second->system)
         return entry.second.get();
   it = classes.find({key, nullptr});
   return it != classes.end() ? it->second.get() : nullptr;
}

void RegisterSystemClass(const char *name, WNDPROC proc, UINT style, int window_extra, HCURSOR cursor,
                         HBRUSH background, bool unicode)
{
   auto cls = std::make_unique<WindowClass>();
   cls->name = name;
   cls->proc = proc;
   cls->style = style;
   cls->window_extra = window_extra;
   cls->cursor = cursor;
   cls->background = background;
   cls->unicode = unicode;
   cls->system = true;
   Classes()[{Lower(name), nullptr}] = std::move(cls);
}

}  // namespace w32

using namespace w32;

/************************************************************************/
// Registering

static ATOM RegisterClassCommon(const WNDCLASSEXA *wc, bool unicode)
{
   if (wc == nullptr || wc->lpszClassName == nullptr)
   {
      SetLastError(ERROR_INVALID_PARAMETER);
      return 0;
   }
   std::string key = Lower(ClassName(wc->lpszClassName).c_str());
   auto &classes = Classes();
   if (classes.count({key, wc->hInstance}))
   {
      SetLastError(ERROR_CLASS_ALREADY_EXISTS);
      return 0;
   }
   auto cls = std::make_unique<WindowClass>();
   cls->name = ClassName(wc->lpszClassName);
   cls->proc = wc->lpfnWndProc;
   cls->unicode = unicode;
   cls->style = wc->style;
   cls->class_extra = wc->cbClsExtra;
   cls->window_extra = wc->cbWndExtra;
   cls->instance = wc->hInstance;
   cls->icon = wc->hIcon;
   cls->icon_small = wc->hIconSm;
   cls->cursor = wc->hCursor;
   cls->background = wc->hbrBackground;
   if (wc->lpszMenuName)
      cls->menu_name = IS_INTRESOURCE(wc->lpszMenuName) ? "#" + std::to_string((UINT_PTR) wc->lpszMenuName)
                                                        : std::string(wc->lpszMenuName);
   cls->extra.assign(wc->cbClsExtra, 0);
   classes[{key, wc->hInstance}] = std::move(cls);
   // Atoms: any non-zero value; the client only tests for failure.
   static ATOM next_atom = 0xC000;
   return next_atom++;
}

ATOM WINAPI RegisterClassA(const WNDCLASSA *wc)
{
   if (wc == nullptr)
      return 0;
   WNDCLASSEXA ex = {sizeof(ex), wc->style,   wc->lpfnWndProc,   wc->cbClsExtra,   wc->cbWndExtra,    wc->hInstance,
                     wc->hIcon,  wc->hCursor, wc->hbrBackground, wc->lpszMenuName, wc->lpszClassName, nullptr};
   return RegisterClassCommon(&ex, false);
}

ATOM WINAPI RegisterClassW(const WNDCLASSW *wc)
{
   if (wc == nullptr)
      return 0;
   WNDCLASSEXW ex = {sizeof(ex), wc->style,   wc->lpfnWndProc,   wc->cbClsExtra,   wc->cbWndExtra,    wc->hInstance,
                     wc->hIcon,  wc->hCursor, wc->hbrBackground, wc->lpszMenuName, wc->lpszClassName, nullptr};
   return RegisterClassExW(&ex);
}

ATOM WINAPI RegisterClassExA(const WNDCLASSEXA *wc)
{
   return RegisterClassCommon(wc, false);
}

ATOM WINAPI RegisterClassExW(const WNDCLASSEXW *wc)
{
   if (wc == nullptr)
      return 0;
   AnsiArg name(wc->lpszClassName), menu(wc->lpszMenuName);
   WNDCLASSEXA ex = {
      sizeof(ex),    wc->style,  wc->lpfnWndProc, wc->cbClsExtra,    wc->cbWndExtra,
      wc->hInstance, wc->hIcon,  wc->hCursor,     wc->hbrBackground, wc->lpszMenuName ? menu.get() : nullptr,
      name.get(),    wc->hIconSm};
   return RegisterClassCommon(&ex, true);
}

BOOL WINAPI UnregisterClassA(LPCSTR name, HINSTANCE instance)
{
   std::string key = Lower(ClassName(name).c_str());
   auto &classes = Classes();
   auto it = classes.find({key, instance});
   if (it == classes.end() || it->second->system)
   {
      SetLastError(ERROR_CLASS_DOES_NOT_EXIST);
      return FALSE;
   }
   bool used = false;
   Windows().ForEach([&](HWND, Window *w) { used = used || w->cls == it->second.get(); });
   if (used)
   {
      SetLastError(ERROR_CLASS_HAS_WINDOWS);
      return FALSE;
   }
   classes.erase(it);
   return TRUE;
}

BOOL WINAPI UnregisterClassW(LPCWSTR name, HINSTANCE instance)
{
   return UnregisterClassA(AnsiArg(name).get(), instance);
}

/************************************************************************/
// Class information

namespace {

template <class WC> BOOL FillClassInfo(HINSTANCE instance, const char *name, WC *out, bool unicode)
{
   WindowClass *cls = FindClass(name, instance);
   if (cls == nullptr || out == nullptr)
   {
      SetLastError(ERROR_CLASS_DOES_NOT_EXIST);
      return FALSE;
   }
   out->style = cls->style;
   out->lpfnWndProc = ProcValue({cls->proc, cls->unicode}, unicode);
   out->cbClsExtra = cls->class_extra;
   out->cbWndExtra = cls->window_extra;
   out->hInstance = cls->system ? nullptr : cls->instance;
   out->hIcon = cls->icon;
   out->hCursor = cls->cursor;
   out->hbrBackground = cls->background;
   out->lpszMenuName = nullptr;
   return TRUE;
}

}  // namespace

BOOL WINAPI GetClassInfoA(HINSTANCE instance, LPCSTR name, WNDCLASSA *wc)
{
   if (!FillClassInfo(instance, name, wc, false))
      return FALSE;
   wc->lpszClassName = name;
   return TRUE;
}

BOOL WINAPI GetClassInfoW(HINSTANCE instance, LPCWSTR name, WNDCLASSW *wc)
{
   AnsiArg a(name);
   if (!FillClassInfo(instance, a.get(), wc, true))
      return FALSE;
   wc->lpszClassName = name;
   return TRUE;
}

BOOL WINAPI GetClassInfoExA(HINSTANCE instance, LPCSTR name, WNDCLASSEXA *wc)
{
   if (!FillClassInfo(instance, name, wc, false))
      return FALSE;
   wc->lpszClassName = name;
   wc->hIconSm = FindClass(name, instance)->icon_small;
   return TRUE;
}

BOOL WINAPI GetClassInfoExW(HINSTANCE instance, LPCWSTR name, WNDCLASSEXW *wc)
{
   AnsiArg a(name);
   if (!FillClassInfo(instance, a.get(), wc, true))
      return FALSE;
   wc->lpszClassName = name;
   wc->hIconSm = FindClass(a.get(), instance)->icon_small;
   return TRUE;
}

/************************************************************************/
// Class longs and names

DWORD WINAPI GetClassLongA(HWND hwnd, INT index)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr)
      return 0;
   switch (index)
   {
   case GCL_STYLE:      return w->cls->style;
   case GCL_CBWNDEXTRA: return w->cls->window_extra;
   case GCL_CBCLSEXTRA: return w->cls->class_extra;
   default:             break;
   }
   return 0;
}

DWORD WINAPI GetClassLongW(HWND hwnd, INT index)
{
   return GetClassLongA(hwnd, index);
}

ULONG_PTR WINAPI GetClassLongPtrA(HWND hwnd, INT index)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr)
      return 0;
   switch (index)
   {
   case GCLP_HCURSOR:       return (ULONG_PTR) w->cls->cursor;
   case GCLP_HICON:         return (ULONG_PTR) w->cls->icon;
   case GCLP_HICONSM:       return (ULONG_PTR) w->cls->icon_small;
   case GCLP_HBRBACKGROUND: return (ULONG_PTR) w->cls->background;
   case GCLP_WNDPROC:       return (ULONG_PTR) ProcValue({w->cls->proc, w->cls->unicode}, false);
   case GCLP_HMODULE:       return (ULONG_PTR) w->cls->instance;
   default:                 break;
   }
   return GetClassLongA(hwnd, index);
}

ULONG_PTR WINAPI GetClassLongPtrW(HWND hwnd, INT index)
{
   Window *w = GetWindowObject(hwnd);
   if (w && index == GCLP_WNDPROC)
      return (ULONG_PTR) ProcValue({w->cls->proc, w->cls->unicode}, true);
   return GetClassLongPtrA(hwnd, index);
}

ULONG_PTR WINAPI SetClassLongPtrA(HWND hwnd, INT index, LONG_PTR value)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr)
      return 0;
   ULONG_PTR old = GetClassLongPtrA(hwnd, index);
   switch (index)
   {
   case GCLP_HCURSOR:       w->cls->cursor = (HCURSOR) value; break;
   case GCLP_HICON:         w->cls->icon = (HICON) value; break;
   case GCLP_HICONSM:       w->cls->icon_small = (HICON) value; break;
   case GCLP_HBRBACKGROUND: w->cls->background = (HBRUSH) value; break;
   default:                 break;
   }
   return old;
}

INT WINAPI GetClassNameA(HWND hwnd, LPSTR buffer, INT size)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr || buffer == nullptr || size <= 0)
      return 0;
   lstrcpynA(buffer, w->cls->name.c_str(), size);
   return (INT) strlen(buffer);
}

INT WINAPI GetClassNameW(HWND hwnd, LPWSTR buffer, INT size)
{
   if (buffer == nullptr || size <= 0)
      return 0;
   char name[256];
   int n = GetClassNameA(hwnd, name, sizeof(name));
   std::basic_string<WCHAR> w = AnsiToWide(name, n);
   int copy = std::min((int) w.size(), size - 1);
   memcpy(buffer, w.data(), copy * sizeof(WCHAR));
   buffer[copy] = 0;
   return copy;
}
