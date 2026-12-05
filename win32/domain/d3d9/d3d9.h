/*
 * d3d9.h:  What the rest of the layer calls in Direct3D 9 (domain/d3d9/).
 */

#ifndef W32_DOMAIN_D3D9_D3D9_H
#define W32_DOMAIN_D3D9_D3D9_H

#include "domain/host/graphics.h"

namespace w32::d3d9 {

// The top-level window is being destroyed, and the host's surface with it:
// devices on it or on its children are lost.
void WindowSurfaceGone(HWND top);

}  // namespace w32::d3d9

#endif
