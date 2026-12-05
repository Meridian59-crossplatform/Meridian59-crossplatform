/*
 * atoms.cpp:  The atom table (GlobalAddAtom, AddAtom ...).  There is one: local
 *   atoms are global ones.
 */

#include "domain/text.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

using namespace w32;

namespace {

// Atoms: strings (case-insensitive) numbered from 0xC000; "#n" and integers
// below 0xC000 are themselves.
std::mutex atoms_mutex;
std::map<std::string, ATOM> &AtomsByName()
{
   static std::map<std::string, ATOM> atoms;
   return atoms;
}
std::map<ATOM, std::pair<std::string, int>> &Atoms()
{
   static std::map<ATOM, std::pair<std::string, int>> atoms;   // name, references
   return atoms;
}

std::string Lowered(const char *s)
{
   std::string out = s;
   for (char &c : out)
      c = (char) tolower((unsigned char) c);
   return out;
}

// The atom of a name that is a string, added if it's new.
ATOM MakeNamedAtom(const char *name)
{
   if (name[0] == '#')
      return (ATOM) strtol(name + 1, nullptr, 10);
   std::lock_guard<std::mutex> lock(atoms_mutex);
   std::string key = Lowered(name);
   auto it = AtomsByName().find(key);
   if (it != AtomsByName().end())
   {
      Atoms()[it->second].second++;
      return it->second;
   }
   static ATOM next = 0xC000;
   if (next == 0xFFFF)
      return 0;
   ATOM a = next++;
   AtomsByName()[key] = a;
   Atoms()[a] = {name, 1};
   return a;
}

ATOM MakeAtom(LPCSTR name)
{
   return IS_INTRESOURCE(name) ? (ATOM) (UINT_PTR) name : MakeNamedAtom(name);
}

// The atom of a name that is a string, or 0.
ATOM LookupNamedAtom(const char *name)
{
   if (name[0] == '#')
      return (ATOM) strtol(name + 1, nullptr, 10);
   std::lock_guard<std::mutex> lock(atoms_mutex);
   auto it = AtomsByName().find(Lowered(name));
   return it == AtomsByName().end() ? 0 : it->second;
}

ATOM LookupAtom(LPCSTR name)
{
   return IS_INTRESOURCE(name) ? (ATOM) (UINT_PTR) name : LookupNamedAtom(name);
}

}  // namespace

ATOM WINAPI GlobalAddAtomA(LPCSTR name)
{
   return name ? MakeAtom(name) : 0;
}

ATOM WINAPI GlobalAddAtomW(LPCWSTR name)
{
   if (IS_INTRESOURCE(name))
      return (ATOM) (UINT_PTR) name;   // null is 0
   return MakeNamedAtom(WideToAnsi(name).c_str());
}

ATOM WINAPI AddAtomA(LPCSTR name)
{
   return GlobalAddAtomA(name);
}

ATOM WINAPI AddAtomW(LPCWSTR name)
{
   return GlobalAddAtomW(name);
}

ATOM WINAPI GlobalFindAtomA(LPCSTR name)
{
   return name ? LookupAtom(name) : 0;
}

ATOM WINAPI GlobalFindAtomW(LPCWSTR name)
{
   if (IS_INTRESOURCE(name))
      return (ATOM) (UINT_PTR) name;   // null is 0
   return LookupNamedAtom(WideToAnsi(name).c_str());
}

ATOM WINAPI GlobalDeleteAtom(ATOM atom)
{
   std::lock_guard<std::mutex> lock(atoms_mutex);
   auto it = Atoms().find(atom);
   if (it != Atoms().end() && --it->second.second == 0)
   {
      AtomsByName().erase(Lowered(it->second.first.c_str()));
      Atoms().erase(it);
   }
   return 0;
}

ATOM WINAPI DeleteAtom(ATOM atom)
{
   return GlobalDeleteAtom(atom);
}

UINT WINAPI GlobalGetAtomNameA(ATOM atom, LPSTR buffer, INT size)
{
   if (buffer == nullptr || size <= 0)
      return 0;
   std::string name;
   if (atom < 0xC000)
      name = "#" + std::to_string(atom);
   else
   {
      std::lock_guard<std::mutex> lock(atoms_mutex);
      auto it = Atoms().find(atom);
      if (it == Atoms().end())
      {
         SetLastError(ERROR_INVALID_HANDLE);
         return 0;
      }
      name = it->second.first;
   }
   lstrcpynA(buffer, name.c_str(), size);
   return (UINT) strlen(buffer);
}

UINT WINAPI GlobalGetAtomNameW(ATOM atom, LPWSTR buffer, INT size)
{
   char a[256];
   UINT n = GlobalGetAtomNameA(atom, a, sizeof(a));
   if (buffer == nullptr || size <= 0)
      return 0;
   std::basic_string<WCHAR> w = AnsiToWide(a, (int) n);
   size_t copy = std::min(w.size(), (size_t) size - 1);
   memcpy(buffer, w.data(), copy * sizeof(WCHAR));
   buffer[copy] = 0;
   return (UINT) copy;
}
