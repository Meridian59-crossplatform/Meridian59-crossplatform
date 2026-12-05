/*
 * dlls.h:  The DLLs the layer provides attach before WinMain, as the loader
 *   attaches them on Windows: each does its setup then (registers its window
 *   classes).
 */

#ifndef W32_DOMAIN_KERNEL32_DLLS_H
#define W32_DOMAIN_KERNEL32_DLLS_H

namespace w32 {

// A built-in DLL's attach, run before WinMain: a `const DllAttach` at namespace
// scope in the DLL's source.  Attaches don't depend on each other's order.
class DllAttach
{
public:
   explicit DllAttach(void (*attach)());
};

// Runs every attach (startup, once).
void AttachDlls();

}  // namespace w32

#endif
