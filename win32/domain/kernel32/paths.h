/*
 * paths.h:  Windows file names on a POSIX file system.
 */

#ifndef W32_DOMAIN_KERNEL32_PATHS_H
#define W32_DOMAIN_KERNEL32_PATHS_H

#include "domain/win32.h"

#include <string>

namespace w32 {

// path with '/' separators, without a drive, and with each component that does
// not exist as written matched to an existing entry ignoring case.
std::string HostPath(const char *path);

}  // namespace w32

#endif
