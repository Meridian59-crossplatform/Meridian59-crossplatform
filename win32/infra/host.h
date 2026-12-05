/*
 * host.h:  How the composition root (win32/main.cpp) gets the hosts built into
 *   the layer: the adapter for this system (infra/gtk on Linux, infra/appkit on
 *   macOS; the build picks which one is compiled in), and the headless host
 *   (infra/headless), which needs no desktop.
 */

#ifndef W32_INFRA_HOST_H
#define W32_INFRA_HOST_H

#include "domain/host/host.h"

#include <memory>

namespace w32::infra {

std::unique_ptr<host::Host> CreateHost();
std::unique_ptr<host::Host> CreateHeadlessHost();

}  // namespace w32::infra

#endif
