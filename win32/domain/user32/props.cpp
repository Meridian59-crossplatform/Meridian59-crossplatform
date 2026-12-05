/*
 * props.cpp:  Window properties (SetProp, GetProp, RemoveProp): handles a window
 *   keeps under names or atoms.
 */

#include "domain/user32/window.h"

#include "domain/text.h"

using namespace w32;

BOOL WINAPI SetPropA(HWND hwnd, LPCSTR name, HANDLE value)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr)
      return FALSE;
   w->props[Lower(ClassName(name).c_str())] = value;
   return TRUE;
}

BOOL WINAPI SetPropW(HWND hwnd, LPCWSTR name, HANDLE value)
{
   return SetPropA(hwnd, AnsiArg(name).get(), value);
}

HANDLE WINAPI GetPropA(HWND hwnd, LPCSTR name)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr)
      return nullptr;
   auto it = w->props.find(Lower(ClassName(name).c_str()));
   return it == w->props.end() ? nullptr : it->second;
}

HANDLE WINAPI GetPropW(HWND hwnd, LPCWSTR name)
{
   return GetPropA(hwnd, AnsiArg(name).get());
}

HANDLE WINAPI RemovePropA(HWND hwnd, LPCSTR name)
{
   Window *w = GetWindowObject(hwnd);
   if (w == nullptr)
      return nullptr;
   auto it = w->props.find(Lower(ClassName(name).c_str()));
   if (it == w->props.end())
      return nullptr;
   HANDLE value = it->second;
   w->props.erase(it);
   return value;
}

HANDLE WINAPI RemovePropW(HWND hwnd, LPCWSTR name)
{
   return RemovePropA(hwnd, AnsiArg(name).get());
}
