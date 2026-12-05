/*
 * memory.cpp:  The heap, global and local memory, and pointer checks.  Memory is
 *   fixed: a handle is its block's address.
 */

#include "domain/kernel32/kernel.h"

#include <cstdlib>
#include <cstring>

#ifdef __APPLE__
#include <malloc/malloc.h>
#define BlockSize(p) malloc_size(p)
#else
#include <malloc.h>
#define BlockSize(p) malloc_usable_size(p)
#endif

using namespace w32;

namespace {

void *Allocate(SIZE_T size, bool zero)
{
   void *p = zero ? calloc(1, size ? size : 1) : malloc(size ? size : 1);
   if (p == nullptr)
      SetLastError(ERROR_NOT_ENOUGH_MEMORY);
   return p;
}

void *Reallocate(void *p, SIZE_T size, bool zero)
{
   size_t old = p ? BlockSize(p) : 0;
   void *n = realloc(p, size ? size : 1);
   if (n == nullptr)
   {
      SetLastError(ERROR_NOT_ENOUGH_MEMORY);
      return nullptr;
   }
   if (zero && size > old)
      memset((char *) n + old, 0, size - old);
   return n;
}

}  // namespace

HANDLE WINAPI GetProcessHeap(void)
{
   return (HANDLE) (UINT_PTR) 0x1000;
}

LPVOID WINAPI HeapAlloc(HANDLE, DWORD flags, SIZE_T size)
{
   return Allocate(size, (flags & HEAP_ZERO_MEMORY) != 0);
}

LPVOID WINAPI HeapReAlloc(HANDLE, DWORD flags, LPVOID p, SIZE_T size)
{
   if (flags & HEAP_REALLOC_IN_PLACE_ONLY)
      return BlockSize(p) >= size ? p : nullptr;
   return Reallocate(p, size, (flags & HEAP_ZERO_MEMORY) != 0);
}

BOOL WINAPI HeapFree(HANDLE, DWORD, LPVOID p)
{
   free(p);
   return TRUE;
}

SIZE_T WINAPI HeapSize(HANDLE, DWORD, LPCVOID p)
{
   return p ? BlockSize((void *) p) : (SIZE_T) -1;
}

HLOCAL WINAPI LocalAlloc(UINT flags, SIZE_T size)
{
   // Fixed memory only: LMEM_MOVEABLE blocks are fixed too (their handle is the
   // pointer, which LocalLock would return).
   void *p = (flags & LMEM_ZEROINIT) ? calloc(1, size ? size : 1) : malloc(size ? size : 1);
   if (p == nullptr)
      SetLastError(ERROR_NOT_ENOUGH_MEMORY);
   return p;
}

HLOCAL WINAPI LocalFree(HLOCAL mem)
{
   free(mem);
   return nullptr;
}

HLOCAL WINAPI LocalReAlloc(HLOCAL mem, SIZE_T size, UINT flags)
{
   if (flags & LMEM_MODIFY)
      return mem;
   return Reallocate(mem, size, (flags & LMEM_ZEROINIT) != 0);
}

SIZE_T WINAPI LocalSize(HLOCAL mem)
{
   return mem ? BlockSize(mem) : 0;
}

LPVOID WINAPI LocalLock(HLOCAL mem)
{
   return mem;
}

BOOL WINAPI LocalUnlock(HLOCAL)
{
   return FALSE;
}

HLOCAL WINAPI LocalHandle(LPCVOID p)
{
   return (HLOCAL) p;
}

HGLOBAL WINAPI GlobalAlloc(UINT flags, SIZE_T size)
{
   return Allocate(size, (flags & GMEM_ZEROINIT) != 0);
}

HGLOBAL WINAPI GlobalReAlloc(HGLOBAL mem, SIZE_T size, UINT flags)
{
   if (flags & GMEM_MODIFY)
      return mem;
   return Reallocate(mem, size, (flags & GMEM_ZEROINIT) != 0);
}

HGLOBAL WINAPI GlobalFree(HGLOBAL mem)
{
   free(mem);
   return nullptr;
}

LPVOID WINAPI GlobalLock(HGLOBAL mem)
{
   return mem;
}

BOOL WINAPI GlobalUnlock(HGLOBAL)
{
   return FALSE;
}

SIZE_T WINAPI GlobalSize(HGLOBAL mem)
{
   return mem ? BlockSize(mem) : 0;
}

HGLOBAL WINAPI GlobalHandle(LPCVOID p)
{
   return (HGLOBAL) p;
}

// Pointers aren't probed: only null ones are bad.
BOOL WINAPI IsBadReadPtr(LPCVOID p, UINT_PTR size)
{
   return size && p == nullptr;
}

BOOL WINAPI IsBadWritePtr(LPVOID p, UINT_PTR size)
{
   return size && p == nullptr;
}

BOOL WINAPI IsBadCodePtr(FARPROC p)
{
   return p == nullptr;
}

BOOL WINAPI IsBadStringPtrA(LPCSTR s, UINT_PTR size)
{
   return size && s == nullptr;
}

BOOL WINAPI IsBadStringPtrW(LPCWSTR s, UINT_PTR size)
{
   return size && s == nullptr;
}
